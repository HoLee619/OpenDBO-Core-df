////////////////////////////////////////////////////////////////////////////////
// File: CCIndicatorGui.h
// Desc: Crowd Control indicator - shows the remaining stun time of the local
//       player when stunned by the test skill (Kidney Shot 10011 ~ 10014).
//
// Layout: the Kidney Shot skill icon alone is the whole indicator. While the
// stun lasts, the greyed effect the buff bar uses for active buffs/debuffs sweeps
// over the icon, and the remaining seconds are written into a texture the size of
// the icon and blitted on top of it, centered. There is no frame, no panel and no
// separate timer area.
////////////////////////////////////////////////////////////////////////////////

#ifndef __CC_INDICATOR_GUI_H__
#define __CC_INDICATOR_GUI_H__

#include "NtlPLGui.h"
#include "SurfaceGui.h"
#include "gui_effect_radar.h"

// test skill: Kidney Shot
#define CC_INDICATOR_SKILL_TBLIDX_FIRST		10011
#define CC_INDICATOR_SKILL_TBLIDX_LAST		10014

class CNtlSobBuffAttr;

// Kidney Shot skill icon (texture/gui/icon). It fills the whole indicator; the
// 32x32 size is the size of the icon on the skill sheet used before.
#define CC_INDICATOR_ICON_FILE				"hfi_skl_sp_010.png"
#define CC_INDICATOR_ICON_SIZE				32

// gui::CFontManager::CreateGuiFont() takes tenths of a point, not pixels:
// CGuiFont::Load converts the value with DPI/72 and then divides by ten
// (DEFAULT_FONT_SIZE is 90 and produces the 12 pixel default gui font).
// 180 is therefore 18 points = 24 pixels high; the former 24 was a 3 pixel font.
#define CC_INDICATOR_FONT_SIZE				180

// the layout above is authored for 1920x1080 and scaled with the screen size
#define CC_INDICATOR_BASE_WIDTH				1920
#define CC_INDICATOR_BASE_HEIGHT			1080
#define CC_INDICATOR_SCALE_MIN				0.75f
#define CC_INDICATOR_SCALE_MAX				1.40f

// distance between the icon and the bottom edge of the screen
#define CC_INDICATOR_BOTTOM_MARGIN			96

class CCIndicatorGui : public CNtlPLGui
{
public:
	CCIndicatorGui(const RwChar* pName);
	virtual ~CCIndicatorGui(void);

	RwBool	Create();
	VOID	Destroy();

	VOID	Update(RwReal fElapsed);

protected:
	VOID	OnPaint();

private:
	// remaining stun time of the local player caused by the test skill, -1 if none.
	// pfMaxTime receives the full duration of that buff, used by the greyed effect.
	RwReal	GetStunRemainingTime(RwReal* pfMaxTime = NULL);
	// the buff belongs to the test skill (Kidney Shot), matched by skill table id
	bool	IsTestSkill(CNtlSobBuffAttr* pBuffAttr);
	// the buff's skill carries the stun effect the server turns into CHARSTATE_STUNNED
	bool	IsStunSkill(CNtlSobBuffAttr* pBuffAttr);
	VOID	ShowIndicator(bool bShow);

	// screen resolution dependent scale of the whole indicator
	RwReal	GetLayoutScale();
	RwInt32	Scaled(RwInt32 iValue) const;

	// writes the remaining seconds into the texture of m_surTimer, the texture is
	// the size of the icon so the number is drawn over the icon itself
	VOID	DrawTimerText(RwInt32 iSecond);

	gui::CSlot			m_slotPaint;
	CSurfaceGui			m_surIcon;
	CSurfaceGui			m_surTimer;
	// greyed overlay of an active buff/debuff icon, same as the buff bar uses
	gui::CRadarEffect	m_GrayedEffect;
	gui::CTexture*		m_pIconTexture;
	gui::CTexture*		m_pTimerTexture;
	gui::CGuiFont*		m_pTimerFont;
	RwReal				m_fStunMaxTime;
	RwInt32				m_nIconSize;
	RwInt32				m_nTimerWidth;
	RwInt32				m_nTimerHeight;

	bool				m_bShow;
	RwInt32				m_nLastSecond;
	bool				m_bLoggedPaint;	// TEMPORARY diagnostics
	RwReal				m_fScale;
};

#endif // __CC_INDICATOR_GUI_H__
