#include "stdafx.h"
#include "MeleeClashManager.h"

#include "GameServer.h"
#include "CPlayer.h"
#include "Skill.h"
#include "ObjectManager.h"

#include "NtlPacketGU.h"
#include "NtlPacketUG.h"
#include "NtlBattle.h"
#include "NtlResultCode.h"
#include "NtlVector.h"

CMeleeClashManager* g_pMeleeClashManager = NULL;
CMeleeClashManager* CMeleeClashManager::s_pInstance = NULL;

// "Moa Chigi" is stored once per training grade (10311..10315). A character
// that trained the skill carries the higher table id in its slot, so every
// grade has to be accepted as the clash skill. (Checked in
// Table_Skill_Data.rdf: same class, slot, animation and range, only
// bySkill_Grade and the table id differ.)
static bool ClashIsClashSkill(DWORD dwSkillId)
{
	return (dwSkillId >= MELEE_CLASH_TEST_SKILL_TBLIDX && dwSkillId <= MELEE_CLASH_TEST_SKILL_TBLIDX_LAST);
}

CMeleeClashManager* CMeleeClashManager::GetInstance()
{
	if (s_pInstance == NULL)
	{
		s_pInstance = new CMeleeClashManager();
		g_pMeleeClashManager = s_pInstance;
	}

	return s_pInstance;
}

void CMeleeClashManager::DestroyInstance()
{
	if (s_pInstance)
	{
		delete s_pInstance;
		s_pInstance = NULL;
		g_pMeleeClashManager = NULL;
	}
}

CMeleeClashManager::CMeleeClashManager()
{
	memset(m_aPending, 0, sizeof(m_aPending));
	memset(m_aClash, 0, sizeof(m_aClash));
}

CMeleeClashManager::~CMeleeClashManager()
{
}

static CPlayer* ClashResolvePlayer(HOBJECT hChar)
{
	if (hChar == INVALID_HOBJECT)
		return NULL;

	CCharacter* pChar = g_pObjectManager->GetChar(hChar);
	if (pChar == NULL || pChar->IsInitialized() == false || pChar->IsPC() == false)
		return NULL;

	return (CPlayer*)pChar;
}

static bool ClashIsPlayerUsable(CPlayer* pPlayer)
{
	if (pPlayer == NULL || pPlayer->IsInitialized() == false)
		return false;

	if (pPlayer->GetCurWorld() == NULL)
		return false;

	if (pPlayer->GetCharStateID() == CHARSTATE_FAINTING)
		return false;

	if (pPlayer->GetCurLP() <= 0)
		return false;

	return true;
}

int CMeleeClashManager::FindFreePending()
{
	for (int i = 0; i < MELEE_CLASH_MAX_PENDING; i++)
	{
		if (m_aPending[i].bUsed == false)
			return i;
	}

	return -1;
}

int CMeleeClashManager::FindFreeClash()
{
	for (int i = 0; i < MELEE_CLASH_MAX_ACTIVE; i++)
	{
		if (m_aClash[i].bUsed == false)
			return i;
	}

	return -1;
}

int CMeleeClashManager::FindClash(HOBJECT hChar)
{
	for (int i = 0; i < MELEE_CLASH_MAX_ACTIVE; i++)
	{
		if (m_aClash[i].bUsed == false)
			continue;

		if (m_aClash[i].hPlayer[0] == hChar || m_aClash[i].hPlayer[1] == hChar)
			return i;
	}

	return -1;
}

bool CMeleeClashManager::IsInClash(HOBJECT hChar)
{
	return FindClash(hChar) >= 0;
}

bool CMeleeClashManager::TryDelayForClash(CPlayer* pAttacker, CSkill* pSkill)
{
	// CLASHDBG: temporary diagnostics, remove before shipping.
	CGameServer* app = (CGameServer*)g_pApp;
	const DWORD dwNow = (app != NULL) ? app->GetCurTickCount() : 0;
	const HOBJECT hAttackerId = (pAttacker != NULL) ? pAttacker->GetID() : INVALID_HOBJECT;
	const DWORD dwSkillId = (pSkill != NULL) ? (DWORD)pSkill->GetSkillId() : 0;

	if (pAttacker == NULL || pSkill == NULL)
	{
		ERR_LOG(LOG_USER, "CLASHDBG reject=null_params attacker=%u skill=%u now=%u", hAttackerId, dwSkillId, dwNow);
		return false;
	}

	if (ClashIsClashSkill(dwSkillId) == false)
	{
		ERR_LOG(LOG_USER, "CLASHDBG reject=wrong_skill attacker=%u skill=%u want=%u..%u now=%u", hAttackerId, dwSkillId, (DWORD)MELEE_CLASH_TEST_SKILL_TBLIDX, (DWORD)MELEE_CLASH_TEST_SKILL_TBLIDX_LAST, dwNow);
		return false;
	}

	HOBJECT hTarget = pSkill->GetUseAppointedTarget();

	ERR_LOG(LOG_USER, "CLASHDBG activate attacker=%u skill=%u target=%u now=%u", hAttackerId, dwSkillId, hTarget, dwNow);

	if (ClashIsPlayerUsable(pAttacker) == false)
	{
		ERR_LOG(LOG_USER, "CLASHDBG reject=attacker_not_usable attacker=%u skill=%u target=%u now=%u", hAttackerId, dwSkillId, hTarget, dwNow);
		return false;
	}

	if (hTarget == INVALID_HOBJECT || hTarget == pAttacker->GetID())
	{
		ERR_LOG(LOG_USER, "CLASHDBG reject=invalid_target attacker=%u skill=%u target=%u now=%u", hAttackerId, dwSkillId, hTarget, dwNow);
		return false;
	}

	CPlayer* pTarget = ClashResolvePlayer(hTarget);
	if (pTarget == NULL)
	{
		ERR_LOG(LOG_USER, "CLASHDBG reject=target_not_player attacker=%u skill=%u target=%u now=%u", hAttackerId, dwSkillId, hTarget, dwNow);
		return false;
	}

	if (ClashIsPlayerUsable(pTarget) == false)
	{
		ERR_LOG(LOG_USER, "CLASHDBG reject=target_not_usable attacker=%u skill=%u target=%u now=%u", hAttackerId, dwSkillId, hTarget, dwNow);
		return false;
	}

	if (pAttacker->GetCurWorld() != pTarget->GetCurWorld())
	{
		ERR_LOG(LOG_USER, "CLASHDBG reject=different_world attacker=%u skill=%u target=%u now=%u", hAttackerId, dwSkillId, hTarget, dwNow);
		return false;
	}

	if (pAttacker->IsInRange(pTarget, MELEE_CLASH_MAX_DISTANCE) == false)
	{
		ERR_LOG(LOG_USER, "CLASHDBG reject=out_of_range attacker=%u skill=%u target=%u max=%d now=%u", hAttackerId, dwSkillId, hTarget, (int)MELEE_CLASH_MAX_DISTANCE, dwNow);
		return false;
	}

	if (IsInClash(pAttacker->GetID()) || IsInClash(pTarget->GetID()))
	{
		ERR_LOG(LOG_USER, "CLASHDBG reject=already_in_clash attacker=%u skill=%u target=%u now=%u", hAttackerId, dwSkillId, hTarget, dwNow);
		return false;
	}

	// the opponent already activated the same skill on us inside the window?
	// if yes the clash always triggers (100%, no probability check)
	for (int i = 0; i < MELEE_CLASH_MAX_PENDING; i++)
	{
		sPENDING_ACTIVATION& rPending = m_aPending[i];
		if (rPending.bUsed == false)
			continue;

		if (rPending.hAttacker != pTarget->GetID() || rPending.hTarget != pAttacker->GetID())
			continue;

		const DWORD dwAge = dwNow - rPending.dwTick;

		if (dwAge >= MELEE_CLASH_DETECTION_WINDOW_MS)
		{
			ERR_LOG(LOG_USER, "CLASHDBG match_expired attacker=%u target=%u pending_attacker=%u pending_tick=%u age=%u window=%u now=%u",
				hAttackerId, hTarget, rPending.hAttacker, rPending.dwTick, dwAge, (DWORD)MELEE_CLASH_DETECTION_WINDOW_MS, dwNow);
			continue;
		}

		int iSecond = FindFreePending();
		int iClash = FindFreeClash();
		if (iSecond < 0 || iClash < 0)
		{
			ERR_LOG(LOG_USER, "CLASHDBG reject=no_free_slot attacker=%u target=%u pending_idx=%d clash_idx=%d now=%u",
				hAttackerId, hTarget, iSecond, iClash, dwNow);
			break;
		}

		ERR_LOG(LOG_USER, "CLASHDBG match attacker=%u target=%u age=%u window=%u pending_tick=%u now=%u",
			hAttackerId, hTarget, dwAge, (DWORD)MELEE_CLASH_DETECTION_WINDOW_MS, rPending.dwTick, dwNow);

		m_aPending[iSecond].bUsed = true;
		m_aPending[iSecond].hAttacker = pAttacker->GetID();
		m_aPending[iSecond].hTarget = pTarget->GetID();
		m_aPending[iSecond].pSkill = pSkill;
		m_aPending[iSecond].dwTick = dwNow;

		StartClash(i, iSecond);
		return true;
	}

	int iPending = FindFreePending();
	if (iPending < 0)
	{
		ERR_LOG(LOG_USER, "CLASHDBG reject=no_pending_slot attacker=%u target=%u now=%u", hAttackerId, hTarget, dwNow);
		return false;	// no slot: the skill runs normally
	}

	m_aPending[iPending].bUsed = true;
	m_aPending[iPending].hAttacker = pAttacker->GetID();
	m_aPending[iPending].hTarget = pTarget->GetID();
	m_aPending[iPending].pSkill = pSkill;
	m_aPending[iPending].dwTick = dwNow;

	ERR_LOG(LOG_USER, "CLASHDBG capture attacker=%u skill=%u target=%u pending_idx=%d now=%u", hAttackerId, dwSkillId, hTarget, iPending, dwNow);

	return true;
}

void CMeleeClashManager::StartClash(int iFirstPending, int iSecondPending)
{
	int iClash = FindFreeClash();
	if (iClash < 0)
	{
		ERR_LOG(LOG_USER, "CLASHDBG reject=no_free_clash_on_start first=%u second=%u now=%u", m_aPending[iFirstPending].hAttacker, m_aPending[iSecondPending].hAttacker, ((CGameServer*)g_pApp)->GetCurTickCount());
		m_aPending[iFirstPending].bUsed = false;
		m_aPending[iSecondPending].bUsed = false;
		return;
	}

	CPlayer* pFirst = ClashResolvePlayer(m_aPending[iFirstPending].hAttacker);
	CPlayer* pSecond = ClashResolvePlayer(m_aPending[iSecondPending].hAttacker);

	m_aPending[iFirstPending].bUsed = false;
	m_aPending[iSecondPending].bUsed = false;

	if (pFirst == NULL || pSecond == NULL)
	{
		ERR_LOG(LOG_USER, "CLASHDBG reject=participant_lost first=%u second=%u now=%u", m_aPending[iFirstPending].hAttacker, m_aPending[iSecondPending].hAttacker, ((CGameServer*)g_pApp)->GetCurTickCount());
		return;
	}

	CGameServer* app = (CGameServer*)g_pApp;

	sCLASH& rClash = m_aClash[iClash];
	memset(&rClash, 0, sizeof(rClash));
	rClash.bUsed = true;
	rClash.hPlayer[0] = pFirst->GetID();
	rClash.hPlayer[1] = pSecond->GetID();
	rClash.byProgress[0] = 0;
	rClash.byProgress[1] = 0;
	rClash.dwStartTick = app->GetCurTickCount();
	rClash.dwLastAnimTick = rClash.dwStartTick;
	rClash.byAnimSeq = 0;

	// interrupt both attacks while the clash runs
	pFirst->ChangeAttackProgress(false);
	pFirst->SetAttackTarget(INVALID_HOBJECT);
	pSecond->ChangeAttackProgress(false);
	pSecond->SetAttackTarget(INVALID_HOBJECT);

	// melee clash: both participants stand still until the clash ends. The move
	// handlers refuse movement while IsInClash() is true; this state also stops
	// a move that was already running when the clash started.
	pFirst->SendCharStateStanding();
	pSecond->SendCharStateStanding();

	ERR_LOG(LOG_USER, "CLASHDBG created clash_idx=%d player0=%u player1=%u now=%u", iClash, pFirst->GetID(), pSecond->GetID(), ((CGameServer*)g_pApp)->GetCurTickCount());

	SendClashStart(pFirst, pSecond, MELEE_CLASH_MAX_DURATION_MS);
	SendClashStart(pSecond, pFirst, MELEE_CLASH_MAX_DURATION_MS);

	// basic auto attack animation for both characters
	SendClashAttackAnimation(pFirst, pSecond, 0);
	SendClashAttackAnimation(pSecond, pFirst, 0);
}

void CMeleeClashManager::ResolveClash(int iClash, int iWinner)
{
	if (iClash < 0 || iClash >= MELEE_CLASH_MAX_ACTIVE)
		return;

	sCLASH& rClash = m_aClash[iClash];
	if (rClash.bUsed == false)
		return;

	if (iWinner < 0 || iWinner > 1)
		iWinner = 0;

	CPlayer* pWinner = ClashResolvePlayer(rClash.hPlayer[iWinner]);
	CPlayer* pLoser = ClashResolvePlayer(rClash.hPlayer[1 - iWinner]);

	rClash.bUsed = false;

	ERR_LOG(LOG_USER, "CLASHDBG resolved clash_idx=%d winner=%u loser=%u progress0=%u progress1=%u elapsed=%u", iClash, rClash.hPlayer[iWinner], rClash.hPlayer[1 - iWinner], rClash.byProgress[0], rClash.byProgress[1], ((CGameServer*)g_pApp)->GetCurTickCount() - rClash.dwStartTick);

	if (pWinner && pLoser)
	{
		SendClashResult(pWinner, pWinner->GetID(), pLoser->GetID());
		SendClashResult(pLoser, pWinner->GetID(), pLoser->GetID());

		// Reset fight mode after clash ends - tell clients to exit fight/clash animation state
		pWinner->ChangeFightMode(false);
		pLoser->ChangeFightMode(false);

		// simple victory/defeat result: the loser is knocked down (existing mechanic)
		// Apply normal knockdown pushback: push loser away from winner
		CNtlVector vWinnerLoc = pWinner->GetCurLoc();
		CNtlVector vLoserLoc = pLoser->GetCurLoc();

		// Compute shift direction: from loser toward winner, then normalize
		sVECTOR3 vShift;
		memcpy(&vShift, &vWinnerLoc, sizeof(sVECTOR3));
		CNtlVector vDiff = vLoserLoc - vWinnerLoc;
		vShift.x = vDiff.x;
		vShift.y = 0.0f;
		vShift.z = vDiff.z;
		NormalizeV3D(&vShift, &vShift);

		vShift.x *= +NTL_BATTLE_KNOCKDOWN_DISTANCE * 6.0f;
		vShift.y *= +NTL_BATTLE_KNOCKDOWN_DISTANCE * 6.0f;
		vShift.z *= +NTL_BATTLE_KNOCKDOWN_DISTANCE * 6.0f;

		pLoser->SendCharStateKnockdown(vShift);
	}
}

void CMeleeClashManager::ClearClash(int iClash)
{
	if (iClash < 0 || iClash >= MELEE_CLASH_MAX_ACTIVE)
		return;

	sCLASH& rClash = m_aClash[iClash];
	if (rClash.bUsed == false)
		return;

	// the clients only unlock movement and animation speed on a result packet,
	// so a clash that ends early (faint, leaving world...) is resolved for them too
	CPlayer* pPlayer0 = ClashResolvePlayer(rClash.hPlayer[0]);
	CPlayer* pPlayer1 = ClashResolvePlayer(rClash.hPlayer[1]);

	if (pPlayer0 && pPlayer1)
	{
		int iWinner = (rClash.byProgress[1] > rClash.byProgress[0]) ? 1 : 0;

		SendClashResult(pPlayer0, rClash.hPlayer[iWinner], rClash.hPlayer[1 - iWinner]);
		SendClashResult(pPlayer1, rClash.hPlayer[iWinner], rClash.hPlayer[1 - iWinner]);

		// Reset fight mode after clash ends - tell clients to exit fight/clash animation state
		pPlayer0->ChangeFightMode(false);
		pPlayer1->ChangeFightMode(false);
	}

	rClash.bUsed = false;
}

void CMeleeClashManager::TickProcess(DWORD dwTickDiff)
{
	CGameServer* app = (CGameServer*)g_pApp;
	const DWORD dwNow = app->GetCurTickCount();

	// captured activations that did not form a clash are cast after the window
	for (int i = 0; i < MELEE_CLASH_MAX_PENDING; i++)
	{
		sPENDING_ACTIVATION& rPending = m_aPending[i];
		if (rPending.bUsed == false)
			continue;

		CPlayer* pAttacker = ClashResolvePlayer(rPending.hAttacker);
		if (pAttacker == NULL || rPending.pSkill == NULL)
		{
			rPending.bUsed = false;
			continue;
		}

		if (dwNow - rPending.dwTick < MELEE_CLASH_DETECTION_WINDOW_MS)
			continue;

		ERR_LOG(LOG_USER, "CLASHDBG pending_expired attacker=%u target=%u age=%u window=%u now=%u (skill cast normally)", rPending.hAttacker, rPending.hTarget, dwNow - rPending.dwTick, (DWORD)MELEE_CLASH_DETECTION_WINDOW_MS, dwNow);
		rPending.bUsed = false;
		rPending.pSkill->CheckCasting();
	}

	for (int i = 0; i < MELEE_CLASH_MAX_ACTIVE; i++)
	{
		sCLASH& rClash = m_aClash[i];
		if (rClash.bUsed == false)
			continue;

		CPlayer* pPlayer0 = ClashResolvePlayer(rClash.hPlayer[0]);
		CPlayer* pPlayer1 = ClashResolvePlayer(rClash.hPlayer[1]);

		if (ClashIsPlayerUsable(pPlayer0) == false || ClashIsPlayerUsable(pPlayer1) == false)
		{
			ERR_LOG(LOG_USER, "CLASHDBG cleared clash_idx=%d player0=%u player1=%u now=%u", i, rClash.hPlayer[0], rClash.hPlayer[1], dwNow);
			ClearClash(i);
			continue;
		}

		if (dwNow - rClash.dwStartTick >= MELEE_CLASH_MAX_DURATION_MS)
		{
			// no RNG: the higher swipe bar wins, a tie goes to the first activation
			int iWinner = (rClash.byProgress[1] > rClash.byProgress[0]) ? 1 : 0;
			ResolveClash(i, iWinner);
			continue;
		}

		if (dwNow - rClash.dwLastAnimTick >= MELEE_CLASH_ATTACK_ANIM_INTERVAL_MS)
		{
			rClash.dwLastAnimTick = dwNow;
			rClash.byAnimSeq = (BYTE)((rClash.byAnimSeq + 1) % 2);

			SendClashAttackAnimation(pPlayer0, pPlayer1, rClash.byAnimSeq);
			SendClashAttackAnimation(pPlayer1, pPlayer0, rClash.byAnimSeq);
		}
	}
}

void CMeleeClashManager::OnSwipe(CPlayer* pPlayer, BYTE byProgress)
{
	if (pPlayer == NULL)
		return;

	int iClash = FindClash(pPlayer->GetID());
	if (iClash < 0)
		return;

	sCLASH& rClash = m_aClash[iClash];
	int iPlayer = (rClash.hPlayer[0] == pPlayer->GetID()) ? 0 : 1;

	ERR_LOG(LOG_USER, "CLASHDBG swipe player=%u progress=%u slot=%d now=%u", pPlayer->GetID(), byProgress, iPlayer, ((CGameServer*)g_pApp)->GetCurTickCount());

	BYTE byValue = (byProgress > MELEE_CLASH_PROGRESS_MAX) ? MELEE_CLASH_PROGRESS_MAX : byProgress;

	if (byValue <= rClash.byProgress[iPlayer])
		return;

	rClash.byProgress[iPlayer] = byValue;

	if (byValue >= MELEE_CLASH_PROGRESS_MAX)
		ResolveClash(iClash, iPlayer);
}

void CMeleeClashManager::SendClashStart(CPlayer* pSelf, CPlayer* pOpponent, DWORD dwMaxDuration)
{
	CNtlPacket packet(sizeof(sGU_MELEE_CLASH_START));
	sGU_MELEE_CLASH_START* res = (sGU_MELEE_CLASH_START*)packet.GetPacketData();

	res->wOpCode = GU_MELEE_CLASH_START;
	res->hSelf = pSelf->GetID();
	res->hOpponent = pOpponent->GetID();
	res->dwMaxDuration = dwMaxDuration;

	packet.SetPacketLen(sizeof(sGU_MELEE_CLASH_START));
	g_pApp->Send(pSelf->GetClientSessionID(), &packet);
}

void CMeleeClashManager::SendClashResult(CPlayer* pSelf, HOBJECT hWinner, HOBJECT hLoser)
{
	CNtlPacket packet(sizeof(sGU_MELEE_CLASH_RESULT));
	sGU_MELEE_CLASH_RESULT* res = (sGU_MELEE_CLASH_RESULT*)packet.GetPacketData();

	res->wOpCode = GU_MELEE_CLASH_RESULT;
	res->hSelf = pSelf->GetID();
	res->hWinner = hWinner;
	res->hLoser = hLoser;

	packet.SetPacketLen(sizeof(sGU_MELEE_CLASH_RESULT));
	g_pApp->Send(pSelf->GetClientSessionID(), &packet);
}

void CMeleeClashManager::SendClashAttackAnimation(CPlayer* pAttacker, CPlayer* pTarget, BYTE bySeq)
{
	CNtlPacket packet(sizeof(sGU_CHAR_ACTION_ATTACK));
	sGU_CHAR_ACTION_ATTACK* res = (sGU_CHAR_ACTION_ATTACK*)packet.GetPacketData();

	res->wOpCode = GU_CHAR_ACTION_ATTACK;
	res->hSubject = pAttacker->GetID();
	res->hTarget = pTarget->GetID();
	res->dwLpEpEventId = 0;
	res->bChainAttack = true;
	res->byAttackResult = BATTLE_ATTACK_RESULT_HIT;
	res->attackResultValue = 0;
	res->byAttackSequence = bySeq;
	res->fReflectedDamage = 0.0f;
	res->byBlockedAction = DBO_GUARD_TYPE_INVALID;
	res->vShift.x = 0.0f;
	res->vShift.y = 0.0f;
	res->vShift.z = 0.0f;
	memset(&res->lpEpRecovered, 0, sizeof(res->lpEpRecovered));

	packet.SetPacketLen(sizeof(sGU_CHAR_ACTION_ATTACK));

	// only the two participants need the clash animation
	g_pApp->Send(pAttacker->GetClientSessionID(), &packet);

	if (pTarget->GetClientSessionID() != pAttacker->GetClientSessionID())
		g_pApp->Send(pTarget->GetClientSessionID(), &packet);
}
