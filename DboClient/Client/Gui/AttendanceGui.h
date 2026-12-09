/******************************************************************************
* File			: AttendanceGui.h
* Abstract          : 7 day login attendance window and its side icon
*****************************************************************************
* Desc              : the window is built from the Tenkaichi Budokai bracket script
*                     (gui\BudokaiTournament.frm), because the gui scripts are read
*                     from the packed resource files and a loose .frm is never loaded.
*                     Day slots are placed from code and the reward list comes from
*                     the game server.
*****************************************************************************/

#ifndef __ATTENDANCE_GUI_H__
#define __ATTENDANCE_GUI_H__

#pragma once

// core
#include "ceventhandler.h"

// shared
#include "NtlPacketGU.h"

// presentation
#include "NtlPLGui.h"

// dbo
#include "SideIconGui.h"
#include "SlotGui.h"

// the sizes have to match gui\BudokaiTournament.frm and its bracket frame art
#define dATTENDANCE_WINDOW_WIDTH	792
#define dATTENDANCE_WINDOW_HEIGHT	601

// two rows of four slots, centred inside the bracket panel
#define dATTENDANCE_SLOT_SIZE		96
#define dATTENDANCE_SLOT_GAP_X		140
#define dATTENDANCE_SLOT_GAP_Y		170
#define dATTENDANCE_SLOT_FIRST_X	138
#define dATTENDANCE_SLOT_FIRST_Y	180

#define dATTENDANCE_DAY_LABEL_HEIGHT	20
#define dATTENDANCE_DAY_LABEL_GAP		26

/**
 * \ingroup Client
 * \brief 7 day login attendance rewards
 */
class CAttendanceGui : public CNtlPLGui, public RWS::CEventHandler
{
public:
	CAttendanceGui(const RwChar* pName);
	virtual ~CAttendanceGui(void);

	RwBool			Create();
	VOID			Destroy();

	RwInt32			SwitchDialog(bool bOpen);
	VOID			HandleEvents(RWS::CMsg& msg);

	VOID			UpdateInfo(const sGU_ATTENDANCE_INFO* pInfo);

protected:
	VOID			OnCaptureMouseDown(const CKey& key);
	VOID			OnPaint();
	VOID			OnMove(RwInt32 iOldX, RwInt32 iOldY);
	VOID			OnClicked_Close(gui::CComponent* pComponent);

	VOID			BuildSlots();
	VOID			Refresh();
	VOID			LocateComponent();
	VOID			CenterWindow();

protected:
	gui::CSlot		m_slotCaptureMouseDown;
	gui::CSlot		m_slotPaint;
	gui::CSlot		m_slotMove;
	gui::CSlot		m_slotClickedBtnClose;

	gui::CButton*	m_pBtnClose;

	gui::CStaticBox*	m_pstbTitle;
	gui::CStaticBox*	m_pstbStatus;
	gui::CStaticBox*	m_apstbDay[ATTENDANCE_REWARD_MAX];

	CRegularSlotGui	m_aSlot[ATTENDANCE_REWARD_MAX];

	RwInt32			m_anSlotX[ATTENDANCE_REWARD_MAX];
	RwInt32			m_anSlotY[ATTENDANCE_REWARD_MAX];

	BYTE			m_byClaimedDays;
	BYTE			m_byClaimableDay;
	BYTE			m_byRewardCount;
	BYTE			m_abRewardDay[ATTENDANCE_REWARD_MAX];
	BYTE			m_abyRewardCount[ATTENDANCE_REWARD_MAX];
	TBLIDX			m_aRewardItem[ATTENDANCE_REWARD_MAX];
};

/**
 * \ingroup Client
 * \brief side icon that opens the attendance window
 */
class CAttendanceSideIconGui : public CSideIconBase, public RWS::CEventHandler
{
public:
	CAttendanceSideIconGui(const RwChar* pName);
	virtual ~CAttendanceSideIconGui(void);

	RwBool			Create();
	VOID			Destroy();

	virtual VOID	OnSideViewClosed();
	virtual void	Show(bool bShow);

protected:
	virtual VOID	HandleEvents(RWS::CMsg &msg);
	VOID			OnIconButtonClicked(gui::CComponent* pComponent);

protected:
	gui::CSlot		m_slotIconBtn;
	gui::CButton*	m_pBtnIcon;
};

#endif//__ATTENDANCE_GUI_H__
