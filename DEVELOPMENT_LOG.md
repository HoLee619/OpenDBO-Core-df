### Remaining issues

- The `CLASHDBG` lines are still in the code (temporary diagnostics, remove after the test).
- `MELEE_CLASH_DETECTION_WINDOW_MS` is still 2000 ms (the request mentioned 1500 ms); this was
  left untouched as required.
- The movement lock covers move, dest-move and jump. Client-side dash input is blocked too, but
  the server has no dedicated guard for dash packets; a grounded clash cannot normally start one.

### 2026-12-07 - Persistent winner attack animation (investigation & fix)

**Problem**: After a melee clash ends, the winner remains stuck in the accelerated basic auto-attack animation (3x speed from `MELEE_CLASH_ANIM_SPEED_MUL`) instead of returning to the normal combat stance.

**Root Cause**: After clash resolution, the server never sends a signal to the client to exit the fight/clash animation state. The `GU_CHAR_ACTION_ATTACK` packets sent during the clash contain `bChainAttack = TRUE`, which keeps the client's animation controller in the attack state indefinitely. The `ChangeAttackProgress(false)` called at clash start only resets at the beginning of the clash, not at the end.

**Fix**: Added `ChangeFightMode(false)` calls to both the winner and loser after clash resolution in `CMeleeClashManager::ResolveClash()` and `CMeleeClashManager::ClearClash()` (`MeleeClashManager.cpp:337-339`). The existing `ChangeFightMode()` function broadcasts a `GU_CHAR_FIGHTMODE` packet to the client, which tells the animation controller to exit the fight state and return to the normal combat stance. This is the same mechanism used when a character faints or leaves combat.

**Files Modified**:
- `DboServer/Server/GameServer/MeleeClashManager.cpp`:
  - `ResolveClash()`: Added `pWinner->ChangeFightMode(false)` and `pLoser->ChangeFightMode(false)` after sending clash result packets
  - `ClearClash()`: Added `pPlayer0->ChangeFightMode(false)` and `pPlayer1->ChangeFightMode(false)` for early clash termination cases (faint, leaving world)

### 2026-12-07 - Melee clash loser knockback (investigation & fix)

**Problem**: After a melee clash ends, the losing player falls at exactly the same position without any backward pushback. In normal DBO combat, knockdown causes the character to be pushed backward 2-3 meters before falling.

**Root Cause**: In `CMeleeClashManager::ResolveClash()`, the knockdown shift vector `vShift` was hardcoded to `(0.0f, 0.0f, 0.0f)`, causing the loser to fall at the exact same position. The normal knockdown implementation in `char_battle.cpp` calculates `vShift = (victim_pos - attacker_pos).SafeNormalize() * NTL_BATTLE_KNOCKDOWN_DISTANCE` (5.6f), which pushes the character backward away from the attacker.

**Fix**: Added proper knockdown pushback calculation in `CMeleeClashManager::ResolveClash()` (`MeleeClashManager.cpp:341-359`):
- Compute direction vector from loser to winner using `CNtlVector`
- Convert to `sVECTOR3` using `memcpy` and normalize using `NormalizeV3D()` from `NtlShared2/NtlVector.h`
- Apply `NTL_BATTLE_KNOCKDOWN_DISTANCE` (5.6f constant)
- Send the proper shift vector via `SendCharStateKnockdown(vShift)`

**Files Modified**:
- `DboServer/Server/GameServer/MeleeClashManager.cpp`:
  - `ResolveClash()`: Added proper knockdown pushback calculation and vector type conversion from `CNtlVector` to `sVECTOR3` using `memcpy` and `NormalizeV3D`

### 2026-12-07 - Build regressions after melee clash modifications

**Problem**: After the melee clash modifications, the GameServer build reported compiler errors.

**Server Build Errors Fixed**:
1. **C2664 (line 350)**: `SendCharStateKnockdown(sVECTOR3&)` cannot convert argument 1 from `CNtlVector`. Fixed by properly converting using `memcpy` and `NormalizeV3D()` from `NtlShared2/NtlVector.h`.
2. **C2601 (lines 353, 382, 444, 469, 483, 497)**: Local function definitions illegal. Root cause: missing closing brace `}` for `ResolveClash()` function, causing subsequent functions to be nested inside it.
3. **C1075 (line 314)**: No matching token found for `{`. Same root cause: missing closing brace.

**Fixes Applied** (`MeleeClashManager.cpp`):
- Added `#include "NtlVector.h"` for `CNtlVector` and `NormalizeV3D`
- Added missing closing brace for `ResolveClash()` function (line 362)
- Properly converted `CNtlVector` → `sVECTOR3` using `memcpy` and `NormalizeV3D()`

**Files Modified**:
- `DboServer/Server/GameServer/MeleeClashManager.cpp`: Fixed both vector type conversion and syntax error
- `DEVELOPMENT_LOG.md`: Documented build fix root causes

### 2026-12-07 - Melee clash knockdown direction and distance adjustment

**Problem**: After the previous fixes, the melee clash system was working but the loser's knockdown had two issues:
1. **Wrong direction**: The loser was being pushed TOWARD the winner instead of AWAY from the winner.
2. **Distance too short**: The knockdown displacement was only 5.6f (NTL_BATTLE_KNOCKDOWN_DISTANCE) - requested to test with 3x distance for gameplay evaluation.

**Root Cause (Direction)**: The knockback direction vector was calculated as `vWinnerLoc - vLoserLoc` (winner minus loser), which points FROM loser TO winner. The normal DBO knockdown in `char_battle.cpp` uses `vVictim - vAttacker` (victim minus attacker), pushing the victim AWAY from the attacker. The clash code had the order reversed.

**Root Cause (Distance)**: The default `NTL_BATTLE_KNOCKDOWN_DISTANCE` (5.6f) was used, but the user requested 3x this distance for testing purposes.

**Fixes Applied** (`MeleeClashManager.cpp:350-358`):
- **Direction fix**: Changed `vWinnerLoc - vLoserLoc` to `vLoserLoc - vWinnerLoc` (loser minus winner), matching the normal knockdown pattern `vVictim - vAttacker` from `char_battle.cpp:49`
- **Distance fix**: Multiplied by 3.0f, making the knockdown distance 16.8f (3 × 5.6f) for testing

**Files Modified**:
- `DboServer/Server/GameServer/MeleeClashManager.cpp`: Fixed knockback direction and increased distance 3x
- `DEVELOPMENT_LOG.md`: Documented direction root cause and distance adjustment

### 2026-12-07 - Melee clash knockdown distance increased to 6× original

**Problem**: The current knockdown distance was 3× the original normal knockdown distance (16.8f = 3 × 5.6f). The user requested to increase this to 6× the original for further gameplay testing.

**Fix Applied** (`MeleeClashManager.cpp:356-358`):
- Changed multiplier from 3.0f to 6.0f
- New distance: 33.6f (6 × 5.6f = 33.6f)
- This applies ONLY to clash knockdowns; normal knockdowns outside the clash system remain at 1× (5.6f)

**Files Modified**:
- `DboServer/Server/GameServer/MeleeClashManager.cpp`: Increased clash knockdown distance multiplier from 3× to 6×
- `DEVELOPMENT_LOG.md`: Documented distance increase

**Verification**: Braces balanced (48/48), all 9 member functions at global scope. Knockback direction unchanged (correctly pushes loser away from winner). Only clash knockdown distance affected. Ready for GameServer Release|x64 rebuild.
