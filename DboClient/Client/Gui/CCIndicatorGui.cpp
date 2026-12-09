////////////////////////////////////////////////////////////////////////////////
// File: CCIndicatorGui.cpp
// Desc: Crowd Control indicator - shows the remaining stun time of the local
//       player when stunned by the test skill (Kidney Shot 10011 ~ 10014).
//
// The remaining time is read from the buff icon that the game already keeps for
// the stun buff, so no independent timer is created here. When the stun buff is
// dropped (stun expired or removed) the indicator disappears on the next update.
//
// The Kidney Shot skill icon is the whole indicator. While the stun lasts the same
// greyed overlay the buff bar paints over active buff/debuff icons sweeps over the
// icon, and the remaining seconds are written into a texture of the same size as
// the icon and blitted last in OnPaint(), so the number sits exactly on top of the
// icon, centered, and stays readable over the greyed overlay.
////////////////////////////////////////////////////////////////////////////////

#include "precomp_dboclient.h"
#include "CCIndicatorGui.h"

// core
#include "NtlDebug.h"

// presentation
#include "NtlPLGuiManager.h"
#include "gui_font.h"
#include "gui_fontmanager.h"
#include "gui_texture.h"
#include "gui_texturemanager.h"
#include "gui_effect_radar.h"
#include <stdarg.h>
#include <stdio.h>

// shared
#include "SkillTable.h"
#include "SystemEffectTable.h"
#include "TableContainer.h"

// simulation
#include "NtlSLApi.h"
#include "NtlSLGlobal.h"
#include "NtlSobAvatar.h"
#include "NtlSobBuff.h"
#include "NtlSobBuffAttr.h"
#include "NtlSobIcon.h"
#include "NtlBuffContainer.h"

// dbo
#include "DboGlobal.h"
#include "DboLogic.h"

// remaining seconds: white text with a dark outline so it stays readable on the
// icon. The outline effect draws the effect color around the glyphs and the text
// color on top of them, in a single pass.
static const COLORREF CC_INDICATOR_TEXT_COLOR		= RGB(255, 255, 255);
static const COLORREF CC_INDICATOR_TEXT_EFFECT_COLOR	= RGB(0, 0, 0);
static const INT CC_INDICATOR_TEXT_EFFECT_VALUE		= 0;	// subtle: one pixel spread

// greyed overlay of an active buff/debuff icon: the surface the buff bar uses for
// the keep time effect (GameCommon.srf). It is cropped to the icon size below.
static const char* CC_INDICATOR_GRAYED_SURFACE_FILE	= "GameCommon.srf";
static const char* CC_INDICATOR_GRAYED_SURFACE_NAME	= "srfSlotGrayedEffect";

// TEMPORARY diagnostics: every line is appended to cc_indicator_debug.log next to
// Client.exe while the indicator is tested. Remove this helper and its calls once
// the timer has been confirmed in game.
static VOID LogCCIndicator(const char* pFormat, ...)
{
	FILE* pFile = NULL;
	if(fopen_s(&pFile, "cc_indicator_debug.log", "a") != 0 || !pFile)
		return;

	va_list args;
	va_start(args, pFormat);
	vfprintf(pFile, pFormat, args);
	va_end(args);

	fprintf(pFile, "\n");
	fclose(pFile);
}

CCIndicatorGui::CCIndicatorGui(const RwChar* pName)
: CNtlPLGui(pName)
, m_pIconTexture(NULL)
, m_pTimerTexture(NULL)
, m_pTimerFont(NULL)
, m_fStunMaxTime(0.0f)
, m_nIconSize(0)
, m_nTimerWidth(0)
, m_nTimerHeight(0)
	, m_bShow(false)
	, m_nLastSecond(-1)
	, m_bLoggedPaint(false)
	, m_fScale(1.0f)
{
}

CCIndicatorGui::~CCIndicatorGui(void)
{
}

RwBool CCIndicatorGui::Create()
{
	NTL_FUNCTION("CCIndicatorGui::Create");

	m_fScale = GetLayoutScale();

	m_nIconSize	   = Scaled(CC_INDICATOR_ICON_SIZE);
	m_nTimerWidth  = m_nIconSize;
	m_nTimerHeight = m_nIconSize;

	CRectangle rect(0, 0, m_nIconSize, m_nIconSize);

	m_pThis = NTL_NEW gui::CDialog(&rect, CNtlPLGuiManager::GetInstance()->GetGuiManager(), GetNtlGuiManager()->GetSurfaceManager());
	if(!m_pThis)
		NTL_RETURN(FALSE);

	m_pThis->Show(false);

	// the Kidney Shot icon is the whole indicator
	m_pIconTexture = Logic_CreateTexture((RwChar*)CC_INDICATOR_ICON_FILE);
	if(m_pIconTexture)
	{
		m_surIcon.SetTexture(m_pIconTexture);
		m_surIcon.SetRectWH(0, 0, m_nIconSize, m_nIconSize);
		m_surIcon.SetColor(255, 255, 255, 255);
	}
	else
	{
		DBO_WARNING_MESSAGE("CCIndicatorGui: failed to load " << CC_INDICATOR_ICON_FILE);
	}
	m_surIcon.Show(false);

	// greyed overlay of an ongoing buff/debuff, as the buff bar shows it: the keep
	// time effect surface, cropped to the icon so it covers exactly the icon
	gui::CSurface surGrayed = GetNtlGuiManager()->GetSurfaceManager()->GetSurface(CC_INDICATOR_GRAYED_SURFACE_FILE, CC_INDICATOR_GRAYED_SURFACE_NAME);
	surGrayed.m_Original.rtRect.left	 = 0;
	surGrayed.m_Original.rtRect.top	 = 0;
	surGrayed.m_Original.rtRect.right	 = m_nIconSize;
	surGrayed.m_Original.rtRect.bottom = m_nIconSize;
	m_GrayedEffect.SetSurface(surGrayed);

	// the remaining seconds: a texture the size of the icon, drawn over the icon
	m_pTimerFont	= gui::g_FontMgr.CreateGuiFont(DEFAULT_FONT, Scaled(CC_INDICATOR_FONT_SIZE), DEFAULT_FONT_ATTR);
	m_pTimerTexture	= g_TextureMgr.CreateTexture(m_nTimerWidth, m_nTimerHeight);

	if(m_pTimerFont && m_pTimerTexture)
	{
		m_surTimer.SetTexture(m_pTimerTexture);
		m_surTimer.SetRectWH(0, 0, m_nTimerWidth, m_nTimerHeight);
		m_surTimer.SetColor(255, 255, 255, 255);

		// the texture manager allocates a power of two texture, only the part the
		// number is written into is drawn
		gui::CSurface* pTimerSurface = m_surTimer.GetSurface();
		if(pTimerSurface)
		{
			RwReal fU = (RwReal)m_nTimerWidth / (RwReal)m_pTimerTexture->GetWidth();
			RwReal fV = (RwReal)m_nTimerHeight / (RwReal)m_pTimerTexture->GetHeight();

			pTimerSurface->m_Original.UVs[0] = 0.0f;
			pTimerSurface->m_Original.UVs[1] = 0.0f;
			pTimerSurface->m_Original.UVs[2] = fU;
			pTimerSurface->m_Original.UVs[3] = fV;

			pTimerSurface->m_SnapShot.UVs[0] = 0.0f;
			pTimerSurface->m_SnapShot.UVs[1] = 0.0f;
			pTimerSurface->m_SnapShot.UVs[2] = fU;
			pTimerSurface->m_SnapShot.UVs[3] = fV;
		}
	}
	else
	{
		DBO_WARNING_MESSAGE("CCIndicatorGui: failed to create the timer font or texture");
	}
	m_surTimer.Show(false);

	// TEMPORARY diagnostics
	LogCCIndicator("Create: scale=%.3f font=%p fontHeight=%d texture=%p textureSize=%dx%d timerSurface=%dx%d",
		m_fScale, (void*)m_pTimerFont,
		m_pTimerFont ? m_pTimerFont->GetHeight() : 0,
		(void*)m_pTimerTexture,
		m_pTimerTexture ? m_pTimerTexture->GetWidth() : 0,
		m_pTimerTexture ? m_pTimerTexture->GetHeight() : 0,
		m_nTimerWidth, m_nTimerHeight);

	m_slotPaint = m_pThis->SigPaint().Connect(this, &CCIndicatorGui::OnPaint);

	GetNtlGuiManager()->AddUpdateFunc(this);

	NTL_RETURN(TRUE);
}

VOID CCIndicatorGui::Destroy()
{
	NTL_FUNCTION("CCIndicatorGui::Destroy");

	GetNtlGuiManager()->RemoveUpdateFuncWithoutRefCheck(this);

	if(m_pThis)
	{
		NTL_DELETE(m_pThis);
		m_pThis = NULL;
	}

	// the icon texture is owned by this gui
	if(m_pIconTexture)
	{
		Logic_DeleteTexture(m_pIconTexture);
		m_pIconTexture = NULL;
	}

	if(m_pTimerTexture)
	{
		m_surTimer.UnsetTexture();
		g_TextureMgr.DeleteTexture(m_pTimerTexture);
		m_pTimerTexture = NULL;
	}

	if(m_pTimerFont)
	{
		gui::g_FontMgr.DeleteGuiFont(m_pTimerFont);
		m_pTimerFont = NULL;
	}

	NTL_RETURNVOID();
}

VOID CCIndicatorGui::Update(RwReal fElapsed)
{
	RwReal fMaxTime = 0.0f;
	RwReal fRemaining = GetStunRemainingTime(&fMaxTime);

	if(fRemaining < 0.0f)
	{
		if(m_bShow)
			ShowIndicator(false);
		return;
	}

	if(!m_bShow)
	{
		ShowIndicator(true);

		// TEMPORARY diagnostics
		LogCCIndicator("Update: stun detected, remaining=%.3f", fRemaining);
	}

	RwInt32 nSecond = (RwInt32)fRemaining;
	if((RwReal)nSecond < fRemaining)
		++nSecond;

	if(nSecond != m_nLastSecond)
	{
		m_nLastSecond = nSecond;
		DrawTimerText(nSecond);
	}

	// horizontally centered, above the bottom edge of the screen
	RwInt32 iScreenWidth  = (RwInt32)GetDboGlobal()->GetScreenWidth();
	RwInt32 iScreenHeight = (RwInt32)GetDboGlobal()->GetScreenHeight();

	RwInt32 iPosX = (iScreenWidth - m_nIconSize) / 2;
	RwInt32 iPosY = iScreenHeight - m_nIconSize - Scaled(CC_INDICATOR_BOTTOM_MARGIN);

	if(m_pThis)
		m_pThis->SetPosition(iPosX, iPosY);

	// icon and timer share the same rectangle, the timer is painted last
	m_surIcon.SetPosition(iPosX, iPosY);
	m_surTimer.SetPosition(iPosX, iPosY);

	// the greyed overlay sweeps over the icon for the whole duration of the buff,
	// driven by the elapsed time of that same buff (no timer of its own)
	m_GrayedEffect.SetPosition(iPosX, iPosY);

	RwReal fElapsedTime = m_fStunMaxTime - fRemaining;
	if(fElapsedTime < 0.0f || m_fStunMaxTime <= 0.0f || fMaxTime != m_fStunMaxTime)
	{
		// first frame, or the buff was refreshed / replaced by a longer one
		m_fStunMaxTime = fMaxTime;
		fElapsedTime = 0.0f;
		m_GrayedEffect.StartProc(m_fStunMaxTime, TRUE, TRUE);
	}

	m_GrayedEffect.Update(fElapsedTime);
}

VOID CCIndicatorGui::DrawTimerText(RwInt32 iSecond)
{
	if(!m_pTimerFont || !m_pTimerTexture)
	{
		// TEMPORARY diagnostics
		LogCCIndicator("DrawTimerText(%d): skipped, font=%p texture=%p", iSecond, (void*)m_pTimerFont, (void*)m_pTimerTexture);
		return;
	}

	WCHAR awcText[16] = { 0 };
	swprintf_s(awcText, 16, L"%d", iSecond);

	// the texture only holds the number, everything else stays transparent
	m_pTimerTexture->FillClear();

	CRectangle rcText = m_pTimerFont->TextOutW(awcText);
	if(rcText.GetWidth() <= 0 || rcText.GetHeight() <= 0)
	{
		// TEMPORARY diagnostics
		LogCCIndicator("DrawTimerText(%d): empty text rect (%d,%d)-(%d,%d) fontHeight=%d",
			iSecond, rcText.left, rcText.top, rcText.right, rcText.bottom, m_pTimerFont->GetHeight());
		return;
	}

	// centered on the icon: the timer texture has exactly the icon's size
	RwInt32 iTextX = (m_nTimerWidth - rcText.GetWidth()) / 2;
	RwInt32 iTextY = (m_nTimerHeight - rcText.GetHeight()) / 2;

	if(iTextX < 0)
		iTextX = 0;
	if(iTextY < 0)
		iTextY = 0;

	CRectangle rcBound;
	rcBound.SetRect(iTextX, iTextY, iTextX + rcText.GetWidth(), iTextY + rcText.GetHeight());

	// white text, dark outline drawn around it by the same call
	gui::g_FontMgr.BitmapToTexture(m_pTimerTexture, rcBound, CC_INDICATOR_TEXT_COLOR,
		TE_OUTLINE, CC_INDICATOR_TEXT_EFFECT_COLOR, CC_INDICATOR_TEXT_EFFECT_VALUE);

	// TEMPORARY diagnostics
	LogCCIndicator("DrawTimerText(%d): textRect=(%d,%d)-(%d,%d) dest=(%d,%d) surface=%dx%d drawn",
		iSecond, rcText.left, rcText.top, rcText.right, rcText.bottom, iTextX, iTextY,
		m_nTimerWidth, m_nTimerHeight);
}

bool CCIndicatorGui::IsTestSkill(CNtlSobBuffAttr* pBuffAttr)
{
	if(!pBuffAttr)
		return false;

	TBLIDX tblidx = pBuffAttr->GetTblIdx();
	return (tblidx >= CC_INDICATOR_SKILL_TBLIDX_FIRST && tblidx <= CC_INDICATOR_SKILL_TBLIDX_LAST);
}

bool CCIndicatorGui::IsStunSkill(CNtlSobBuffAttr* pBuffAttr)
{
	if(!pBuffAttr)
		return false;

	sSKILL_TBLDAT* pSkillTbl = pBuffAttr->GetSkillTbl();
	if(!pSkillTbl)
		return false;

	CSystemEffectTable* pEffectTable = API_GetTableContainer()->GetSystemEffectTable();
	if(!pEffectTable)
		return false;

	for(RwInt32 i = 0; i < NTL_MAX_EFFECT_IN_SKILL; ++i)
	{
		sSYSTEM_EFFECT_TBLDAT* pEffectTbl = reinterpret_cast<sSYSTEM_EFFECT_TBLDAT*>(pEffectTable->FindData(pSkillTbl->skill_Effect[i]));
		if(!pEffectTbl)
			continue;

		if(pEffectTbl->effectCode == ACTIVE_STUN)
			return true;
	}

	return false;
}

RwReal CCIndicatorGui::GetStunRemainingTime(RwReal* pfMaxTime)
{
	if(pfMaxTime)
		*pfMaxTime = 0.0f;

	CNtlSobAvatar* pAvatar = GetNtlSLGlobal()->GetSobAvatar();
	if(!pAvatar)
		return -1.0f;

	CNtlBuffContainer* pBuffContainer = pAvatar->GetBuffContainer();
	if(!pBuffContainer)
		return -1.0f;

	RwReal fBestRemaining = -1.0f;

	CNtlBuffContainer::ListBuff::iterator it;
	for(it = pBuffContainer->GetBeginBuff(); it != pBuffContainer->GetEndBuff(); ++it)
	{
		CNtlSobBuff* pSobBuff = *it;
		if(!pSobBuff)
			continue;

		CNtlSobBuffAttr* pBuffAttr = reinterpret_cast<CNtlSobBuffAttr*>(pSobBuff->GetSobAttr());
		if(!pBuffAttr)
			continue;

		if(pBuffAttr->GetBuffType() != DBO_OBJECT_SOURCE_SKILL)
			continue;

		// The buff carries the id of the skill that registered it, which is not
		// necessarily one of the test skill ids, so the stun is recognised by the
		// effect the skill applies instead. The id range stays as a fast path.
		if(!IsTestSkill(pBuffAttr) && !IsStunSkill(pBuffAttr))
			continue;

		// no active check: the buff bar shows every buff in the container as well
		CNtlSobIcon* pIcon = pSobBuff->GetIcon();
		if(!pIcon)
			continue;

		RwReal fMaxTime = pIcon->GetMaxCoolingTime();
		if(fMaxTime <= 0.0f)
			continue;

		RwReal fRemaining = fMaxTime - pIcon->GetCoolingTime();
		if(fRemaining <= 0.0f)
			continue;

		if(fRemaining > fBestRemaining)
		{
			fBestRemaining = fRemaining;

			if(pfMaxTime)
				*pfMaxTime = fMaxTime;
		}
	}

	return fBestRemaining;
}

RwReal CCIndicatorGui::GetLayoutScale()
{
	RwReal fScaleX = (RwReal)GetDboGlobal()->GetScreenWidth() / (RwReal)CC_INDICATOR_BASE_WIDTH;
	RwReal fScaleY = (RwReal)GetDboGlobal()->GetScreenHeight() / (RwReal)CC_INDICATOR_BASE_HEIGHT;

	RwReal fScale = (fScaleX < fScaleY) ? fScaleX : fScaleY;

	if(fScale < CC_INDICATOR_SCALE_MIN)
		fScale = CC_INDICATOR_SCALE_MIN;
	else if(fScale > CC_INDICATOR_SCALE_MAX)
		fScale = CC_INDICATOR_SCALE_MAX;

	return fScale;
}

RwInt32 CCIndicatorGui::Scaled(RwInt32 iValue) const
{
	return (RwInt32)((RwReal)iValue * m_fScale + 0.5f);
}

VOID CCIndicatorGui::ShowIndicator(bool bShow)
{
	m_bShow = bShow;
	m_nLastSecond = -1;

	if(!bShow)
	{
		m_GrayedEffect.EndProc();
		m_fStunMaxTime = 0.0f;
	}

	if(m_pThis)
		m_pThis->Show(bShow);

	m_surIcon.Show(bShow);
	m_surTimer.Show(bShow);
}

VOID CCIndicatorGui::OnPaint()
{
	if(!m_bShow)
		return;

	// TEMPORARY diagnostics
	if(!m_bLoggedPaint)
	{
		m_bLoggedPaint = true;

		CRectangle rtTimer;
		m_surTimer.GetRect(rtTimer);

		gui::CTexture* pTimerTexture = m_surTimer.GetTexture();
		LogCCIndicator("OnPaint: timerSurface=(%d,%d)-(%d,%d) alpha=%d texture=%p textureSize=%dx%d",
			rtTimer.left, rtTimer.top, rtTimer.right, rtTimer.bottom, m_surTimer.GetAlpha(),
			(void*)pTimerTexture,
			pTimerTexture ? pTimerTexture->GetWidth() : 0,
			pTimerTexture ? pTimerTexture->GetHeight() : 0);
	}

	// the icon is the background layer, the greyed overlay follows it and the
	// seconds are painted last so they stay readable on top of the overlay
	m_surIcon.Render();
	m_GrayedEffect.Render();
	m_surTimer.Render();
}
