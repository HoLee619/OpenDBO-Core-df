#pragma once

#include "NtlSharedType.h"

class CPlayer;
class CSkill;

//------------------------------------------------------------------
// Melee clash prototype (test only)
//
// Both players activate the test skill (Double Strike, tblidx 10311) on each
// other inside the detection window. There is no RNG: the second activation
// always starts the clash. The winner is the player whose swipe bar reaches
// 100% first; on timeout the higher bar wins (a tie goes to the player whose
// activation came first).
//------------------------------------------------------------------

#define MELEE_CLASH_TEST_SKILL_TBLIDX			10311
#define MELEE_CLASH_TEST_SKILL_TBLIDX_LAST		10315	// grade 2..5 of the same skill, a trained character uses one of them
#define MELEE_CLASH_DETECTION_WINDOW_MS			2000	// requested 1500 ms, slightly more forgiving for two client instances
#define MELEE_CLASH_MAX_DURATION_MS				15000
#define MELEE_CLASH_ATTACK_ANIM_INTERVAL_MS		800
#define MELEE_CLASH_PROGRESS_MAX				100
#define MELEE_CLASH_MAX_DISTANCE				30.0f
#define MELEE_CLASH_MAX_PENDING					64
#define MELEE_CLASH_MAX_ACTIVE					16

class CMeleeClashManager
{
public:
	static CMeleeClashManager*	GetInstance();
	static void					DestroyInstance();

	void						TickProcess(DWORD dwTickDiff);

	// Called after the skill passed its normal checks. Returns true when the
	// skill must not be cast right now (captured for clash detection).
	bool						TryDelayForClash(CPlayer* pAttacker, CSkill* pSkill);

	bool						IsInClash(HOBJECT hChar);

	// Client swipe progress report (0..100) of a clash participant.
	void						OnSwipe(CPlayer* pPlayer, BYTE byProgress);

private:
	struct sPENDING_ACTIVATION
	{
		bool		bUsed;
		HOBJECT		hAttacker;
		HOBJECT		hTarget;
		CSkill*		pSkill;
		DWORD		dwTick;
	};

	struct sCLASH
	{
		bool		bUsed;
		HOBJECT		hPlayer[2];
		BYTE		byProgress[2];
		DWORD		dwStartTick;
		DWORD		dwLastAnimTick;
		BYTE		byAnimSeq;
	};

	CMeleeClashManager();
	~CMeleeClashManager();

	int							FindFreePending();
	int							FindFreeClash();
	int							FindClash(HOBJECT hChar);
	void						StartClash(int iFirstPending, int iSecondPending);
	void						ResolveClash(int iClash, int iWinner);
	void						ClearClash(int iClash);
	void						SendClashStart(CPlayer* pSelf, CPlayer* pOpponent, DWORD dwMaxDuration);
	void						SendClashResult(CPlayer* pSelf, HOBJECT hWinner, HOBJECT hLoser);
	void						SendClashAttackAnimation(CPlayer* pAttacker, CPlayer* pTarget, BYTE bySeq);

	sPENDING_ACTIVATION		m_aPending[MELEE_CLASH_MAX_PENDING];
	sCLASH					m_aClash[MELEE_CLASH_MAX_ACTIVE];

	static CMeleeClashManager*	s_pInstance;
};

extern CMeleeClashManager* g_pMeleeClashManager;
