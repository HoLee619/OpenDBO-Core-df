/*****************************************************************************
* File		: DboPacketGenerator_MeleeClash.cpp
* Abstract	: packet generator of the melee clash prototype
*****************************************************************************/

#include "precomp_dboclient.h"
#include "DboPacketGenerator.h"
#include "NtlPacketUG.h"
#include "NtlNetSender.h"


bool CGamePacketGenerator::SendMeleeClashSwipe(BYTE byProgress)
{
	sUG_MELEE_CLASH_SWIPE sPacket;
	memset(&sPacket, 0, sizeof(sPacket));

	sPacket.wOpCode = UG_MELEE_CLASH_SWIPE;
	sPacket.byProgress = byProgress;

	return m_pNetSender->SendPacket(sizeof(sPacket), &sPacket);
}
