import io, re, sys, os

ROOT = r"D:/DBO-end/OpenDBO-Core-df"
MC = os.path.join(ROOT, "DboServer/Server/GameServer/MeleeClashManager.cpp")
PG = os.path.join(ROOT, "DboServer/Server/GameServer/PacketGameServer.cpp")

STYLE = {}

def load(path):
    with open(path, "rb") as f:
        raw = f.read()
    crlf = raw.count(b"\r\n")
    lf = raw.count(b"\n")
    lone = lf - crlf
    if crlf and lone:
        raise SystemExit("ABORT: %s has mixed line endings" % path)
    STYLE[path] = "crlf" if crlf else "lf"
    return raw.decode("latin-1").replace("\r\n", "\n")

def save(path, text):
    out = text.replace("\n", "\r\n") if STYLE.get(path) == "crlf" else text
    with open(path, "wb") as f:
        f.write(out.encode("latin-1"))

def sub1(text, pattern, repl, name):
    new, n = re.subn(pattern, lambda m: repl, text, count=0, flags=re.S)
    # subn with lambda ignores groups; use plain string only (no backrefs)
    if n != 1:
        raise SystemExit("ABORT: %s matched %d times" % (name, n))
    return new

def sub1s(text, old, new, name):
    n = text.count(old)
    if n != 1:
        raise SystemExit("ABORT: %s matched %d times" % (name, n))
    return text.replace(old, new, 1)

# ---------------------------------------------------------------- MeleeClashManager.cpp
mc = load(MC)

NEWFN = r'''bool CMeleeClashManager::TryDelayForClash(CPlayer* pAttacker, CSkill* pSkill)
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

	if (dwSkillId != MELEE_CLASH_TEST_SKILL_TBLIDX)
	{
		ERR_LOG(LOG_USER, "CLASHDBG reject=wrong_skill attacker=%u skill=%u want=%u now=%u", hAttackerId, dwSkillId, (DWORD)MELEE_CLASH_TEST_SKILL_TBLIDX, dwNow);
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
'''

start = "bool CMeleeClashManager::TryDelayForClash(CPlayer* pAttacker, CSkill* pSkill)\n{"
end = "\nvoid CMeleeClashManager::StartClash(int iFirstPending, int iSecondPending)\n{"
i_s = mc.index(start)
i_e = mc.index(end)
mc = mc[:i_s] + NEWFN + mc[i_e:]

# StartClash: log when no free clash slot
mc = sub1s(mc,
    "\tint iClash = FindFreeClash();\n\tif (iClash < 0)\n\t{\n\t\tm_aPending[iFirstPending].bUsed = false;",
    "\tint iClash = FindFreeClash();\n\tif (iClash < 0)\n\t{\n\t\tERR_LOG(LOG_USER, \"CLASHDBG reject=no_free_clash_on_start first=%u second=%u now=%u\", m_aPending[iFirstPending].hAttacker, m_aPending[iSecondPending].hAttacker, ((CGameServer*)g_pApp)->GetCurTickCount());\n\t\tm_aPending[iFirstPending].bUsed = false;",
    "StartClash no free slot")

# StartClash: log when a participant vanished
mc = sub1s(mc,
    "\tif (pFirst == NULL || pSecond == NULL)\n\t\treturn;",
    "\tif (pFirst == NULL || pSecond == NULL)\n\t{\n\t\tERR_LOG(LOG_USER, \"CLASHDBG reject=participant_lost first=%u second=%u now=%u\", m_aPending[iFirstPending].hAttacker, m_aPending[iSecondPending].hAttacker, ((CGameServer*)g_pApp)->GetCurTickCount());\n\t\treturn;\n\t}",
    "StartClash participant lost")

# StartClash: log the created clash
mc = sub1s(mc,
    "\tSendClashStart(pFirst, pSecond, MELEE_CLASH_MAX_DURATION_MS);",
    "\tERR_LOG(LOG_USER, \"CLASHDBG created clash_idx=%d player0=%u player1=%u now=%u\", iClash, pFirst->GetID(), pSecond->GetID(), ((CGameServer*)g_pApp)->GetCurTickCount());\n\n\tSendClashStart(pFirst, pSecond, MELEE_CLASH_MAX_DURATION_MS);",
    "StartClash created")

# ResolveClash: log the result
mc = sub1s(mc,
    "\trClash.bUsed = false;\n\n\tif (pWinner && pLoser)",
    "\trClash.bUsed = false;\n\n\tERR_LOG(LOG_USER, \"CLASHDBG resolved clash_idx=%d winner=%u loser=%u progress0=%u progress1=%u elapsed=%u\", iClash, rClash.hPlayer[iWinner], rClash.hPlayer[1 - iWinner], rClash.byProgress[0], rClash.byProgress[1], ((CGameServer*)g_pApp)->GetCurTickCount() - rClash.dwStartTick);\n\n\tif (pWinner && pLoser)",
    "ResolveClash log")

# TickProcess: log a pending activation that expired without a clash (skill cast normally)
mc = sub1s(mc,
    "\t\trPending.bUsed = false;\n\t\trPending.pSkill->CheckCasting();",
    "\t\tERR_LOG(LOG_USER, \"CLASHDBG pending_expired attacker=%u target=%u age=%u window=%u now=%u (skill cast normally)\", rPending.hAttacker, rPending.hTarget, dwNow - rPending.dwTick, (DWORD)MELEE_CLASH_DETECTION_WINDOW_MS, dwNow);\n\t\trPending.bUsed = false;\n\t\trPending.pSkill->CheckCasting();",
    "TickProcess pending expired")

# TickProcess: log a clash cleared because a participant became unusable
mc = sub1s(mc,
    "\t\tif (ClashIsPlayerUsable(pPlayer0) == false || ClashIsPlayerUsable(pPlayer1) == false)\n\t\t{\n\t\t\tClearClash(i);",
    "\t\tif (ClashIsPlayerUsable(pPlayer0) == false || ClashIsPlayerUsable(pPlayer1) == false)\n\t\t{\n\t\t\tERR_LOG(LOG_USER, \"CLASHDBG cleared clash_idx=%d player0=%u player1=%u now=%u\", i, rClash.hPlayer[0], rClash.hPlayer[1], dwNow);\n\t\t\tClearClash(i);",
    "TickProcess cleared")

# OnSwipe: log swipe progress
mc = sub1s(mc,
    "\tint iPlayer = (rClash.hPlayer[0] == pPlayer->GetID()) ? 0 : 1;\n",
    "\tint iPlayer = (rClash.hPlayer[0] == pPlayer->GetID()) ? 0 : 1;\n\n\tERR_LOG(LOG_USER, \"CLASHDBG swipe player=%u progress=%u slot=%d now=%u\", pPlayer->GetID(), byProgress, iPlayer, ((CGameServer*)g_pApp)->GetCurTickCount());\n",
    "OnSwipe log")

save(MC, mc)
print("patched", MC)

# ---------------------------------------------------------------- PacketGameServer.cpp
pg = load(PG)

# entry: every incoming skill request
pg = sub1s(pg,
    "\tif (CMeleeClashManager::GetInstance()->IsInClash(cPlayer->GetID()))\n\t{\n\t\tCNtlPacket packet(sizeof(sGU_CHAR_SKILL_RES));",
    "\tERR_LOG(LOG_USER, \"CLASHDBG skill_req player=%u inClash=%u now=%u\", cPlayer->GetID(), (CMeleeClashManager::GetInstance()->IsInClash(cPlayer->GetID()) ? 1 : 0), ((CGameServer*)g_pApp)->GetCurTickCount());\n\n\tif (CMeleeClashManager::GetInstance()->IsInClash(cPlayer->GetID()))\n\t{\n\t\tERR_LOG(LOG_USER, \"CLASHDBG reject=blocked_by_clash player=%u now=%u\", cPlayer->GetID(), ((CGameServer*)g_pApp)->GetCurTickCount());\n\t\tCNtlPacket packet(sizeof(sGU_CHAR_SKILL_RES));",
    "RecvCharSkillReq entry")

# per-request detail (slot / target / apply target)
pg = sub1s(pg,
    "\tsUG_CHAR_SKILL_REQ *req = (sUG_CHAR_SKILL_REQ*)pPacket->GetPacketData();\n\n\t//using a skill ends the invisibility of the ACTIVE_HIDE buff",
    "\tsUG_CHAR_SKILL_REQ *req = (sUG_CHAR_SKILL_REQ*)pPacket->GetPacketData();\n\n\tERR_LOG(LOG_USER, \"CLASHDBG skill_req_detail player=%u slot=%u hTarget=%u targetCount=%u applyTarget0=%u now=%u\", cPlayer->GetID(), req->bySlotIndex, req->hTarget, req->byApplyTargetCount, req->ahApplyTarget[0], ((CGameServer*)g_pApp)->GetCurTickCount());\n\n\t//using a skill ends the invisibility of the ACTIVE_HIDE buff",
    "RecvCharSkillReq detail")

# final result sent to the client
pg = sub1s(pg,
    "\telse resultcode = GAME_SKILL_YOU_DONT_HAVE_THE_SKILL;\n\n\tCNtlPacket packet(sizeof(sGU_CHAR_SKILL_RES));",
    "\telse resultcode = GAME_SKILL_YOU_DONT_HAVE_THE_SKILL;\n\n\tERR_LOG(LOG_USER, \"CLASHDBG skill_res player=%u result=%u now=%u\", cPlayer->GetID(), resultcode, ((CGameServer*)g_pApp)->GetCurTickCount());\n\n\tCNtlPacket packet(sizeof(sGU_CHAR_SKILL_RES));",
    "RecvCharSkillReq result")

save(PG, pg)
print("patched", PG)
