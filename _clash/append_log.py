import os

LOG = r"D:/DBO-end/OpenDBO-Core-df/DEVELOPMENT_LOG.md"

SECTION = """

---

### 2026-12-07 - Melee clash never triggered: root cause and temporary diagnostics

Status: **Root cause identified (static analysis, high confidence). Runtime confirmation pending.**

No clash condition, no occurrence chance (100%) and no window value were changed. All existing
clash code was preserved; only `ERR_LOG` lines were added.

#### Symptom

Two players activated the clash skill (tblidx 10311) on each other; no clash started and both
casts resolved as ordinary skill casts.

#### Root cause

The server never receives the skill request outside a PvP context, so
`CMeleeClashManager::TryDelayForClash` is never called.

Client chain: `CNtlSobSkillIcon::Use` -> `AppointTargetCheck`
(`DboClient/Lib/NtlSimulation/NtlSobSkillIcon.cpp:335`) -> `ApplyTargetCheck` (`:441`) ->
`CNtlWorldConcept::IsEnemyTargetFromAvatarActor` (`NtlWorldConcept.cpp:507`).

For a `SLCLASS_PLAYER` target, `IsEnemyTargetFromAvatarActor` returns TRUE only while a PvP
concept is active (FREE_PVP_ZONE, FREE_PVP, RANK_BATTLE, BUDOKAI, DOJO_SCRAMBLE, DB scramble).
In an ordinary field it is FALSE, `ApplyTargetCheck` returns 3, the client raises
`GAME_SKILL_INVALID_TARGET_APPOINTED` and `CNtlSobSkillIcon::Use` returns FALSE **before**
`SendCharSkillReq` (`NtlSLPacketGenerator.cpp:523`). No `UG_CHAR_SKILL_REQ` is sent, so
`CClientSession::RecvCharSkillReq` -> `CSkillPc::UseSkill` (`SkillPc.cpp:80`) ->
`TryDelayForClash` never runs. This is why the server log showed no skill activity at all.

The skill data is valid (verified in both tables): 10311 "모아 치기", skill class 1 (active),
`byAppoint_Target = TARGET`, `byApply_Target = ENEMY`, `byApply_Target_Max = 1`,
`bySkill_Active_Type = DD` (harmful), cast time 0 ms, cooldown 1000 ms, range 3 m,
`dwNextSkillTblidx = 10312` (tiers 10311-10315).

All server-side preconditions of `TryDelayForClash` were checked line by line and are correct:
skill id match, usable attacker and target, same world, distance <= 30 m, the 2000 ms window,
and the mutual-target swap (`pending.hAttacker == target && pending.hTarget == attacker`),
which does pass for the second player. The clock is milliseconds (`CGameServer::Run` assigns
`m_dwCurTickCount = GetTickCount()` every loop). The hook in `CSkillPc::UseSkill` runs after
`CSkill::UseSkill` stored `m_hUseAppointedTarget`, so the accessor is valid.

A second gate exists but is also pre-hook: `RecvCharSkillReq` rejects harmful skills with
`GAME_SKILL_INVALID_TARGET_APPOINTED` in `DBO_WORLD_ATTR_BASIC_FORBID_PC_BATTLE` areas when the
player is not in a PvP zone, not in free battle, and the world is not dynamic (line ~5181).

Evidence from the existing test run (`DboServer/ExecutionEnv/logs/gameserver/channel0/gamelog_2026-12-07.txt`,
03:03-03:10, matching the 03:00 build): both players were in channel 0, no crash, no skill error
(the server logs nothing for a request it never receives), `DboClient/DragonBall/Client.RPT`
was unchanged (no client crash), and `channel9` had no EnterWorld (both players on one process).

#### Temporary diagnostics added (server only; client untouched)

`DboServer/Server/GameServer/MeleeClashManager.cpp`, all as `ERR_LOG(LOG_USER, "CLASHDBG ...")`:

- `activate` - every call that reaches the hook: attacker id, skill id, target id, tick.
- `reject=<reason>` - `null_params`, `wrong_skill`, `attacker_not_usable`, `invalid_target`,
  `target_not_player`, `target_not_usable`, `different_world`, `out_of_range`,
  `already_in_clash`, `no_free_slot`, `no_pending_slot`, `no_free_clash_on_start`,
  `participant_lost`.
- `capture` - first activation stored as pending.
- `match` / `match_expired` - the mutual activation was found (or was outside the window).
- `created` - a clash was actually created (both player ids).
- `pending_expired` - a captured activation timed out and the skill was cast normally.
- `cleared`, `resolved`, `swipe` - clash lifecycle and swipe progress.

`DboServer/Server/GameServer/PacketGameServer.cpp`, in `RecvCharSkillReq`:

- `skill_req` - the request arrived (player id, whether the player is already in a clash, tick).
- `reject=blocked_by_clash` - request refused because the player is in a clash.
- `skill_req_detail` - slot index, `hTarget`, `byApplyTargetCount`, `ahApplyTarget[0]`.
- `skill_res` - the result code finally returned to the client.

No logic was changed: the diff contains only inserted `ERR_LOG` statements (and `app`/`dwNow`
were moved to the top of `TryDelayForClash`). Build: GameServer `Release|x64` exit code 0; the
resulting `DboServer/ExecutionEnv/GameServer.exe` contains the `CLASHDBG` strings.

#### How to read the log

`grep CLASHDBG DboServer/ExecutionEnv/logs/gameserver/channel0/gamelog_<date>.txt`

- `skill_req` present + `activate` present + `capture` twice + `created` -> the clash works.
- `skill_req` present + `skill_res result=<not 0>` -> the request reached the server but was
  refused; the result code names the gate (e.g. `GAME_SKILL_INVALID_TARGET_APPOINTED` from the
  forbidden-battle area check).
- `activate` + `reject=...` -> the request reached the hook; the reason names the failed check.
- `match_expired` -> both players activated but more than 2000 ms apart.
- **No `skill_req` at all** -> the client suppressed the request (the root cause above).

#### Retest procedure

1. Both players must be in a PvP-enabled context: a PvP zone / free-PvP zone, or free battle
   enabled. In a normal field the client refuses the target locally and sends nothing.
2. Both players select the opponent and cast the clash skill within 2 seconds of each other.
3. Check the log for the sequence above.

#### Remaining issues

- The hook matches only tblidx `10311`; the upgraded tiers 10312-10315 (same skill line,
  `dwNextSkillTblidx` chain) would not be captured.
- These `CLASHDBG` lines are temporary and must be removed after the test.
"""

with open(LOG, "rb") as f:
    raw = f.read()
crlf = raw.count(b"\r\n")
lone = raw.count(b"\n") - crlf
if crlf and lone:
    raise SystemExit("ABORT: log has mixed line endings")

text = SECTION
if not crlf:
    text = text  # LF file
else:
    text = text.replace("\n", "\r\n")

with open(LOG, "ab") as f:
    f.write(text.encode("utf-8"))

print("appended to", LOG, "style=", "crlf" if crlf else "lf")
