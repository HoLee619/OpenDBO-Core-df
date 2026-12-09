/*****************************************************************************
* File			: DboPacketHandler_GUAttendance.cpp
* Abstract		: packet handles of the 7 day login attendance
*****************************************************************************
* Desc			: the window is refreshed from the single GU_ATTENDANCE_INFO answer,
*				  the claim sends that same answer back with the new state
*****************************************************************************/

#include "precomp_dboclient.h"
#include "DboPacketHandler.h"

// simulation
#include "NtlSLPacketGenerator.h"

// dbo
#include "AlarmManager.h"
#include "AttendanceGui.h"
#include "DialogManager.h"


void PacketHandler_GUAttendanceInfo(void* pPacket)
{
	API_GetSLPacketLockManager()->Unlock(GU_ATTENDANCE_INFO);

	sGU_ATTENDANCE_INFO* pResult = (sGU_ATTENDANCE_INFO*)pPacket;

	if (pResult->wResultCode != GAME_SUCCESS)
	{
		GetAlarmManager()->AlarmMessage(Logic_GetResultCodeString(pResult->wResultCode, "GU_ATTENDANCE_INFO"), TRUE);
		return;
	}

	CAttendanceGui* pGui = (CAttendanceGui*)GetDialogManager()->GetDialog(DIALOG_ATTENDANCE);
	if (pGui)
		pGui->UpdateInfo(pResult);
}
