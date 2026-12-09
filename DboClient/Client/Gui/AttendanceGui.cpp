#include "precomp_dboclient.h"
#include "AttendanceGui.h"

// core
#include "NtlDebug.h"

// presentation
#include "NtlPLGuiManager.h"

// simulation
#include "NtlSLApi.h"
#include "NtlSLGlobal.h"

// dbo
#include "DboEvent.h"
#include "DboGlobal.h"
#include "DialogDefine.h"
#include "DialogManager.h"

// the window pops up once per client session, the first world enter after the login
static RwBool s_bAttendanceAutoOpened = FALSE;


CAttendanceGui::CAttendanceGui(const RwChar* pName)
: CNtlPLGui(pName)
, m_pBtnClose(NULL)
, m_pstbTitle(NULL)
, m_pstbStatus(NULL)
, m_byClaimedDays(0)
, m_byClaimableDay(0)
, m_byRewardCount(0)
{
	for (RwInt32 i = 0; i < ATTENDANCE_REWARD_MAX; i++)
	{
		m_apstbDay[i] = NULL;
		m_anSlotX[i] = 0;
		m_anSlotY[i] = 0;
		m_abRewardDay[i] = 0;
		m_abyRewardCount[i] = 0;
		m_aRewardItem[i] = INVALID_TBLIDX;
	}

	LinkMsg(g_EventEndterWorld, 0);
}

CAttendanceGui::~CAttendanceGui(void)
{
	UnLinkMsg(g_EventEndterWorld);
}

RwBool CAttendanceGui::Create()
{
	NTL_FUNCTION("CAttendanceGui::Create");

	// the gui scripts are read from the packed resource files, so the window uses the
	// Tenkaichi Budokai bracket script: it ships the frame art, the title, the info bar
	// and the close button that the inventory uses, all of them ready to be reused
	CNtlPLGui::Create("", "gui\\BudokaiTournament.srf", "gui\\BudokaiTournament.frm");

	CNtlPLGui::CreateComponents(CNtlPLGuiManager::GetInstance()->GetGuiManager());

	m_pThis = (gui::CDialog*)GetComponent("dlgMain");
	if (!m_pThis)
	{
		// a missing script would abort the world loading with the whole gui group
		DBO_WARNING_MESSAGE("CAttendanceGui::Create: gui\\BudokaiTournament.frm did not provide dlgMain");
		NTL_RETURN(FALSE);
	}

	m_pThis->SetPriority(dDIALOGPRIORITY_DEFAULT);
	m_pThis->SetSize(dATTENDANCE_WINDOW_WIDTH, dATTENDANCE_WINDOW_HEIGHT);

	// the caption of the bracket window, it carries the state of the week
	m_pstbTitle = (gui::CStaticBox*)GetComponent("stbTitle");
	if (m_pstbTitle)
	{
		m_pstbTitle->SetText(L"Login Attendance");
		m_pstbTitle->Enable(false);
	}

	// the TIP bar at the bottom of the frame
	m_pstbStatus = (gui::CStaticBox*)GetComponent("stbInfo");
	if (m_pstbStatus)
	{
		m_pstbStatus->SetText(L"Click the reward of the day to take it");
		m_pstbStatus->Enable(false);
	}

	// the standard close button of the window, at the same place as in the inventory
	m_pBtnClose = (gui::CButton*)GetComponent("btnClose");
	if (m_pBtnClose)
		m_slotClickedBtnClose = m_pBtnClose->SigClicked().Connect(this, &CAttendanceGui::OnClicked_Close);

	// the tournament only widgets of the script stay hidden, the window only shows the frame
	static const char* apHideComponent[] = { "btnLeft", "btnRight", "btnParty", "btnIndivisual", "btnNextInfo", "stbType" };

	for (RwInt32 i = 0; i < (RwInt32)(sizeof(apHideComponent) / sizeof(apHideComponent[0])); i++)
	{
		gui::CComponent* pComponent = GetComponent(apHideComponent[i]);
		if (pComponent)
			pComponent->Show(false);
	}

	BuildSlots();

	m_slotPaint = m_pThis->SigPaint().Connect(this, &CAttendanceGui::OnPaint);
	m_slotMove = m_pThis->SigMove().Connect(this, &CAttendanceGui::OnMove);
	m_slotCaptureMouseDown = GetNtlGuiManager()->GetGuiManager()->SigCaptureMouseDown().Connect(this, &CAttendanceGui::OnCaptureMouseDown);

	Show(false);

	NTL_RETURN(TRUE);
}

VOID CAttendanceGui::Destroy()
{
	NTL_FUNCTION("CAttendanceGui::Destroy");

	for (RwInt32 i = 0; i < ATTENDANCE_REWARD_MAX; i++)
		m_aSlot[i].Destroy();

	CNtlPLGui::DestroyComponents();
	CNtlPLGui::Destroy();

	NTL_RETURNVOID();
}

VOID CAttendanceGui::BuildSlots()
{
	for (RwInt32 i = 0; i < ATTENDANCE_REWARD_MAX; i++)
	{
		m_anSlotX[i] = dATTENDANCE_SLOT_FIRST_X + (i % 4) * dATTENDANCE_SLOT_GAP_X;
		m_anSlotY[i] = dATTENDANCE_SLOT_FIRST_Y + (i / 4) * dATTENDANCE_SLOT_GAP_Y;

		m_aSlot[i].Create(m_pThis, DIALOG_ATTENDANCE, REGULAR_SLOT_ITEM_TABLE, SDS_COUNT | SDS_LOCK);
		m_aSlot[i].SetSize(dATTENDANCE_SLOT_SIZE);
		m_aSlot[i].SetPosition_fromParent(m_anSlotX[i], m_anSlotY[i]);

		CRectangle rect;
		rect.SetRectWH(m_anSlotX[i], m_anSlotY[i] - dATTENDANCE_DAY_LABEL_GAP, dATTENDANCE_SLOT_SIZE, dATTENDANCE_DAY_LABEL_HEIGHT);
		m_apstbDay[i] = NTL_NEW gui::CStaticBox(rect, m_pThis, GetNtlGuiManager()->GetSurfaceManager(), COMP_TEXT_CENTER);
		m_apstbDay[i]->CreateFontStd(DEFAULT_FONT, DEFAULT_FONT_SIZE, DEFAULT_FONT_ATTR);
		m_apstbDay[i]->Enable(false);
	}
}

RwInt32 CAttendanceGui::SwitchDialog(bool bOpen)
{
	if (bOpen)
	{
		CenterWindow();
		LocateComponent();

		// the server owns the streak and the reward list, ask for both on every open
		GetDboGlobal()->GetGamePacketGenerator()->SendAttendanceLoadReq();
	}

	Show(bOpen);

	return TRUE;
}

VOID CAttendanceGui::CenterWindow()
{
	RwInt32 iWidth = m_pThis->GetWidth();
	RwInt32 iHeight = m_pThis->GetHeight();

	if (iWidth <= 0)
		iWidth = dATTENDANCE_WINDOW_WIDTH;

	if (iHeight <= 0)
		iHeight = dATTENDANCE_WINDOW_HEIGHT;

	RwInt32 iPosX = (GetDboGlobal()->GetScreenWidth() - iWidth) / 2;
	RwInt32 iPosY = (GetDboGlobal()->GetScreenHeight() - iHeight) / 2;

	if (iPosX < 0)
		iPosX = 0;

	if (iPosY < 0)
		iPosY = 0;

	m_pThis->SetPosition(iPosX, iPosY);
}

VOID CAttendanceGui::UpdateInfo(const sGU_ATTENDANCE_INFO* pInfo)
{
	m_byClaimedDays = pInfo->byClaimedDays;
	m_byClaimableDay = pInfo->byClaimableDay;
	m_byRewardCount = pInfo->byRewardCount;

	for (RwInt32 i = 0; i < ATTENDANCE_REWARD_MAX; i++)
	{
		m_abRewardDay[i] = 0;
		m_abyRewardCount[i] = 0;
		m_aRewardItem[i] = INVALID_TBLIDX;
	}

	for (BYTE i = 0; i < pInfo->byRewardCount && i < ATTENDANCE_REWARD_MAX; i++)
	{
		m_abRewardDay[i] = pInfo->aReward[i].byDay;
		m_abyRewardCount[i] = pInfo->aReward[i].byCount;
		m_aRewardItem[i] = pInfo->aReward[i].itemTblidx;
	}

	Refresh();
}

VOID CAttendanceGui::Refresh()
{
	WCHAR awcText[64] = { 0, };

	for (RwInt32 i = 0; i < ATTENDANCE_REWARD_MAX; i++)
	{
		if (m_aRewardItem[i] == INVALID_TBLIDX || m_abRewardDay[i] == 0)
		{
			m_aSlot[i].Clear();
			m_apstbDay[i]->SetText(L"");
			continue;
		}

		m_aSlot[i].SetIcon(m_aRewardItem[i], m_abyRewardCount[i]);

		if (m_abRewardDay[i] <= m_byClaimedDays)
		{
			// already taken in this cycle
			m_aSlot[i].ShowLock(TRUE);
			m_aSlot[i].ClickEffect(FALSE);

			if (m_abRewardDay[i] == ATTENDANCE_REWARD_MAX)
				swprintf_s(awcText, L"Bonus");
			else
				swprintf_s(awcText, L"Day %u", m_abRewardDay[i]);
		}
		else
		{
			m_aSlot[i].ShowLock(FALSE);

			if (m_abRewardDay[i] == m_byClaimableDay)
			{
				m_aSlot[i].ClickEffect(TRUE);

				if (m_abRewardDay[i] == ATTENDANCE_REWARD_MAX)
					swprintf_s(awcText, L"Bonus !");
				else
					swprintf_s(awcText, L"Day %u !", m_abRewardDay[i]);
			}
			else
			{
				m_aSlot[i].ClickEffect(FALSE);

				if (m_abRewardDay[i] == ATTENDANCE_REWARD_MAX)
					swprintf_s(awcText, L"Bonus");
				else
					swprintf_s(awcText, L"Day %u", m_abRewardDay[i]);
			}
		}

		m_apstbDay[i]->SetText(awcText);
	}

	if (m_pstbStatus == NULL)
		return;

	if (m_byRewardCount == 0)
	{
		m_pstbStatus->SetText(L"No reward is configured");
	}
	else if (m_byClaimableDay != 0)
	{
		if (m_byClaimableDay == ATTENDANCE_REWARD_MAX)
			swprintf_s(awcText, L"Claimed %u  -  perfect streak bonus is ready", m_byClaimedDays);
		else
			swprintf_s(awcText, L"Claimed %u  -  day %u is ready", m_byClaimedDays, m_byClaimableDay);

		m_pstbStatus->SetText(awcText);
	}
	else
	{
		swprintf_s(awcText, L"Claimed %u  -  come back tomorrow", m_byClaimedDays);
		m_pstbStatus->SetText(awcText);
	}
}

VOID CAttendanceGui::LocateComponent()
{
	CRectangle rtScreen = m_pThis->GetScreenRect();

	for (RwInt32 i = 0; i < ATTENDANCE_REWARD_MAX; i++)
		m_aSlot[i].SetParentPosition(rtScreen.left, rtScreen.top);
}

VOID CAttendanceGui::OnPaint()
{
	for (RwInt32 i = 0; i < ATTENDANCE_REWARD_MAX; i++)
		m_aSlot[i].Paint();
}

VOID CAttendanceGui::OnMove(RwInt32 iOldX, RwInt32 iOldY)
{
	LocateComponent();
}

VOID CAttendanceGui::OnClicked_Close(gui::CComponent* pComponent)
{
	GetDialogManager()->SwitchDialog(DIALOG_ATTENDANCE);
}

VOID CAttendanceGui::OnCaptureMouseDown(const CKey& key)
{
	CAPTURE_MOUSEDOWN_RAISE(DIALOG_ATTENDANCE, key.m_fX, key.m_fY);

	if (m_byClaimableDay == 0)
		return;

	CRectangle rtScreen = m_pThis->GetScreenRect();
	RwInt32 iX = (RwInt32)key.m_fX - rtScreen.left;
	RwInt32 iY = (RwInt32)key.m_fY - rtScreen.top;

	for (RwInt32 i = 0; i < ATTENDANCE_REWARD_MAX; i++)
	{
		if (m_abRewardDay[i] != m_byClaimableDay)
			continue;

		if (iX >= m_anSlotX[i] && iX <= m_anSlotX[i] + dATTENDANCE_SLOT_SIZE &&
			iY >= m_anSlotY[i] && iY <= m_anSlotY[i] + dATTENDANCE_SLOT_SIZE)
		{
			GetDboGlobal()->GetGamePacketGenerator()->SendAttendanceClaimReq(m_byClaimableDay);
			break;
		}
	}
}

VOID CAttendanceGui::HandleEvents(RWS::CMsg& msg)
{
	if (msg.Id == g_EventEndterWorld)
	{
		if (!s_bAttendanceAutoOpened)
		{
			s_bAttendanceAutoOpened = TRUE;

			if (!GetDialogManager()->IsOpenDialog(DIALOG_ATTENDANCE))
				GetDialogManager()->SwitchDialog(DIALOG_ATTENDANCE);
		}
	}
}

//////////////////////////////////////////////////////////////////////////
// CAttendanceSideIconGui
//////////////////////////////////////////////////////////////////////////

CAttendanceSideIconGui::CAttendanceSideIconGui(const RwChar* pName)
: CSideIconBase(pName)
, m_pBtnIcon(NULL)
{
}

CAttendanceSideIconGui::~CAttendanceSideIconGui(void)
{
}

RwBool CAttendanceSideIconGui::Create()
{
	NTL_FUNCTION("CAttendanceSideIconGui::Create");

	if (!CNtlPLGui::Create("", "gui\\BenefitSideIcon.srf", "gui\\benefitsideicon.frm"))
		NTL_RETURN(FALSE);

	CNtlPLGui::CreateComponents(CNtlPLGuiManager::GetInstance()->GetGuiManager());

	m_pThis = (gui::CDialog*)GetComponent("dlgMain");

	m_pBtnIcon = (gui::CButton*)GetComponent("btnBenefitSideIcon");
	if (m_pBtnIcon)
		m_slotIconBtn = m_pBtnIcon->SigClicked().Connect(this, &CAttendanceSideIconGui::OnIconButtonClicked);

	Show(true);

	NTL_RETURN(TRUE);
}

VOID CAttendanceSideIconGui::Destroy()
{
	CNtlPLGui::DestroyComponents();
	CNtlPLGui::Destroy();

	Show(false);
}

VOID CAttendanceSideIconGui::OnIconButtonClicked(gui::CComponent* pComponent)
{
	GetDialogManager()->SwitchDialog(DIALOG_ATTENDANCE);
}

VOID CAttendanceSideIconGui::OnSideViewClosed()
{
}

VOID CAttendanceSideIconGui::HandleEvents(RWS::CMsg &msg)
{
}

void CAttendanceSideIconGui::Show(bool bShow)
{
	__super::Show(bShow);
}
