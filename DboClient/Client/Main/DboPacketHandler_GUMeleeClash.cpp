/*****************************************************************************
* File		: DboPacketHandler_GUMeleeClash.cpp
* Abstract	: packet handlers of the melee clash prototype
*****************************************************************************/

#include "precomp_dboclient.h"
#include "DboPacketHandler.h"

// gui
#include "AlarmManager.h"
#include "DialogManager.h"
#include "InterfaceShakeGui.h"

// simulation
#include "NtlSLLogic.h"


void PacketHandler_GUMeleeClashStart(void* pPacket)
{
	sGU_MELEE_CLASH_START* pStart = (sGU_MELEE_CLASH_START*)pPacket;

	// both participants are locked in place and animate at 3x until the result
	Logic_SetMeleeClashActor(pStart->hSelf, pStart->hOpponent);

	CInterfaceShakeGui* pGui = (CInterfaceShakeGui*)GetDialogManager()->GetDialog(DIALOG_INTERFACE_SHAKE);
	if (pGui == NULL)
		return;

	pGui->ShowClash(pStart->hOpponent);
}

void PacketHandler_GUMeleeClashResult(void* pPacket)
{
	sGU_MELEE_CLASH_RESULT* pResult = (sGU_MELEE_CLASH_RESULT*)pPacket;

	Logic_ClearMeleeClashActors();

	CInterfaceShakeGui* pGui = (CInterfaceShakeGui*)GetDialogManager()->GetDialog(DIALOG_INTERFACE_SHAKE);
	if (pGui && pGui->IsClashMode())
		pGui->EndClash();

	GetAlarmManager()->AlarmMessage((pResult->hWinner == pResult->hSelf) ? "Melee clash: victory!" : "Melee clash: defeat", TRUE);
}
