# Refactor Batch 5c Design Document (RF-16 Batches 2 & 3)

- **Baseline**: `War3Launcher main@3a1a76a` (`War3Bot` untouched; all `hooker/war3hook_ai*` files untouched).
- **Principle**: **Zero visible behavior change** across all 5 stacked patches (G0–G4). Every resolved offset, signature string, patch byte, hook install order, log message, and launch progress code is preserved verbatim.

---

## 1. G0 — Test Offset Dump (`g0-offset-dump.diff`)

- Compiled **only** when `-DENABLE_TEST_HOOKS=ON` (`CMakeLists.txt` propagates `ENABLE_TEST_HOOKS` to `War3Hook`).
- Invoked in `war3hook.cpp` inside `initialize()` immediately after `findVersionOffset()` (and **before** `cleanupInitializationData()` clears any runtime containers).
- Writes `C:\War3Run\War3Launcher\logs\offsets_dump.log` (overwrite, LF endings, lexicographically sorted):
  - `[OFFSETS_DWORD]`: all 197 non-AI `DWORD` table instances (`war3hook_offsets.cpp` + 10 in `war3hook_jass.cpp` via `collectJassOffsetDumpEntriesForTest`) as `<table>|<version>=0x%08lX` (present entries only).
  - `[OFFSETS_MULTILEVEL_RVA]`: `g_offsetsForGameCustomGameRoomStatus|<version>=0x%08lX,0x%08lX`.
  - `[OFFSETS_VEC_DWORD]`: `g_offsetsForGameCameraZoomLevelImm4|<version>=0x...,...`.
  - `[SIGNATURES]`: all 125 `war3hook_offsets.cpp` + 1 `war3hook_jass.cpp` `g_signFor*` entries as `<sigName>[<idx>]=<exact_string>`.
  - `[RESOLVED_CURRENT_VERSION]`: `detected_version=<g_detectedWar3Version>` + all 142 `g_offsetFor*` resolved `DWORD` values (`war3hook_offsets.cpp` + 4 in `war3hook_globals.cpp`).
- Standalone on `3a1a76a`; in G1, the dump lambdas switch to iterating `VersionOffsetTable` / `VersionMultiLevelRvaTable` with the exact same output format, guaranteeing byte-for-byte identical dumps before and after G1–G4.

---

## 2. G1 — Static `VersionProfile` Offset Tables (`g1-version-profile.diff`)

### 2.1 Data Model (`hooker/war3hook.h`)
- **`War3VersionIndex`** (`uint8_t`, `0..10`, `Count = 11`) + **`kWar3VersionStrings[11]`**: single authoritative mapping between version string and array index for all 11 supported War3 versions (`1.0.17.5988` through `1.27.0.52240`).
- **`VersionOffsetEntry { DWORD value; bool present; }`** wrapped in **`VersionOffsetTable { VersionOffsetEntry entries[11]; }`** (with `makeOffset(v)` vs `kNoOffset`).
- **`VersionMultiLevelRvaEntry { MultiLevelRVA value; bool present; }`** wrapped in **`VersionMultiLevelRvaTable`**.
- **Explicitly distinguishes absent key (`present == false`) from present-with-zero (`{ 0, true }`)**, preserving `g_offsetsForGameHandleToItem` (`0x000000` for `1.0.17`–`1.21.0`) vs partial tables (`g_offsetsForGameMainMenuBnetDisabled` 1 entry, `g_offsetsForGameCameraZoomDistanceTable` 1 entry, `g_offsetsForGameNetCommandAllyPingXY` 7 entries).

### 2.2 Static Initialization Safety (Zero SIOF)
- All 148 non-AI offset tables (`138` in `war3hook_offsets.cpp` + `10` in `war3hook_jass.cpp`) are POD aggregates initialized with `constexpr` expressions (`makeOffset` / `kNoOffset` / `makeMultiLevelRva`).
- Under C++17 (both MSVC and MinGW), constant initialization places them directly in read-only `.rdata` **before** any dynamic C++ constructors or `DllMain` / `initialize()` code runs — eliminating all 198 `std::map` heap allocations, all red-black tree dynamic initializers, any risk of Static Initialization Order Fiasco (SIOF), and 184 `.clear()` calls in `cleanupInitializationData()`.
- All `g_offsetFor*` (singular `DWORD` resolved results) and `g_detectedWar3Version` keep their exact names and types (required by `war3hook_ai*`).

### 2.3 Verification Output (`tools/compare_offsets.py`)
```text
DWORD tables: before=197, after=197, missing=0, extra=0, diff=0
MultiLevelRVA tables: before=1, after=1, missing=0, extra=0, diff=0
Signatures: before=124, after=124, missing=0, extra=0, diff=0
Total verified offset entries across 11 versions: 2154
RESULT: PASS (100% exact match across all 11 versions, tables & signatures)
```

---

## 3. G2 — `findVersionOffset*` Consolidation (`g2-find-version-offset.diff`)

- Consolidated all 5 `findVersionOffset*` functions in `hooker/war3hook_engine.cpp` into one internal `findVersionOffsetCore(const VersionOffsetTable&, const std::string&, const OffsetSearchOptions&)` + thin wrappers:
  - `findVersionOffsetOrAlternative`: `AlternativeEach` fallback, bidirectional fuzzy (only when `!version.empty()`), treats both missing & value-0 as fallback triggers, quiet logs.
  - `findVersionOffset(VersionOffsetTable, version, std::string, resolveOpcode)`: `SingleString` fallback, bidirectional fuzzy, `presetZeroSkipsFallback` when `!resolveOpcode`, `LegacyMovOnly` opcode resolve, verbose logs.
  - `findVersionOffset(VersionOffsetTable, version, std::vector<std::string>, resolveOpcode, reverse)`: `MultiChain` fallback, bidirectional fuzzy, `presetZeroSkipsFallback` when `!resolveOpcode`, `Full6ByteVerbose` opcode resolve, verbose logs.
  - `findVersionOffsetEx(...)`: module `"auto"` (`war3.exe` vs `game.dll`) resolution, one-way fuzzy (`version.find(key)`), both missing & value-0 trigger `findOffsetBySignsEx`, `Full6ByteQuiet` opcode resolve.
  - `findVersionOffset(VersionMultiLevelRvaTable, version)`: delegates to `lookupVersionMultiLevelRvaEntry` (exact then `key.find(version)`).
- **AI Compatibility Overload Retained**: `findVersionOffset(const std::map<std::string, DWORD>&, const std::string&, const std::vector<std::string>&, bool, bool)` builds a stack `VersionOffsetTable` and forwards to `findVersionOffset(VersionOffsetTable, ...)`, keeping `war3hook_ai_lane.inl` 100% unmodified.
- `readWar3Data(const VersionMultiLevelRvaTable&, DWORD)` in `war3hook_process.cpp` retains identical behavior.

---

## 4. G3 — `war3hook_lobby.cpp` Inline Hook Descriptor Table (`g3-inline-hook-table.diff`)

Reduced `hooker/war3hook_lobby.cpp` from **7,224 → 6,067 lines** (-1,157 lines) via `LobbyInlineHookDesc` + `installLobbyInlineHook()` / `uninstallLobbyInlineHook()`. `LobbyInlineHookDesc` includes an optional `perVersionPatchLen` callback slot for per-version patch lengths.

### Complete 34-Hook Inventory

| # | Hook / Unhook | Offsets | Len | `HookType` | Status | Notes / Reason if Special |
|---|---|---|---|---|---|---|
| 01 | `GameEventDispatchInGame_` | 1-off + sign | 7 | `Other` | **In Table** | Single-offset, `patchLen=7` |
| 02 | `GameEnqueuePlayerAction_` | 2-off (`[1]` sub) | 5 | `Other` | **In Table** | Writes `outOriginalEx` |
| 03 | `GameChatRecipientInGame_` | 2-off (`[1]` no sub) | 5 | `Other` | **In Table** | `secondIsSubFunc=false`, writes `outOriginalEx` |
| 04 | `GameBnetLoginEmailPanel_` | 2-off (`[1]` sub) | 5 | `DirectCall` | **Special (kept)** | Validates x86 opcodes `E8`/`6A 10 E8` at `addr0+0x0E`, sets/clears `g_gameBnetLoginEmailPanel_SkipToAddress` |
| 05 | `GameBnetBadPassDialog__` | 1-off + sign | **5 or 6** | `Other` | **Special (kept)** | **Code:305 `DialogShow`**: calls `findGameBnetBadPassDialog__Key()`, per-version `reviseSize = (*addr == 0x56 ? 6 : 5)`, stores/reads `g_reviseSizeForGameBnetBadPassDialog__` |
| 06 | `GameLobbyNewsInformation` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 07 | `GameLobbyHotkeyRebinding` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 08 | `GameLobbySendChatMessage` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 09 | `GameLobbyEnterCustomGame` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 10 | `GameCustomGameJoinMyRoom` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Writes/clears `outOriginalEx` |
| 11 | `GameCustomGameFillMyList` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 12 | `GameGetFirstVisibleIndex` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 13 | `GameRoom_SendChatMessage` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 14 | `GameRoomPlayerJoinNotify` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 15 | `GameRoomPlayerLeftNotify` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 16 | `GameNetEventSlotInfoJoin` | 2-off (`[1]` sub) | 5 | `DirectCall` | **Special (kept)** | Pre-existing latent bug (discards `findVersionOffset` return); kept untouched for strict zero-behavior-change |
| 17 | `GameNetEvent__PlayerInfo` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 18 | `GameNetEventPlayerLoaded` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 19 | `GameNetEvent____SlotInfo` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 20 | `GameNetEventCountdownStart` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 21 | `GameNetEventCountdownEnd` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 22 | `GameNetEventInGameAction` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 23 | `GameNetEventGetAdvListEx` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard (redundant early `detectAndSetWar3Version` folded into standard guard) |
| 24 | `GameNetEventChatFromHost` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Writes `outReviseAddress` |
| 25 | `GameLogPasswordMixedCase` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 26 | `GameRegPasswordMixedCase` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 27 | `GameUpdateSlotTextFrames` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 28 | `GameValidateIllegalChars` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 29 | `GameCustomGameCreateRoom` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Writes/clears `outOriginalEx` |
| 30 | `GameCustomGameEnableHost` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 31 | `GameNetEventBroadcasting` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 32 | `GameNetEventCheckMapSize` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Standard |
| 33 | `EnterCriticalSectionWrap` | 2-off (`[1]` sub) | 5 | `DirectCall` | **In Table** | Uses `signStr` (`std::string`) |
| 34 | `CompletedGamesListUpdate` | 1-off (no sign) | 5 | `Other` | **Special (kept)** | Omits null/ver guard, no signature, stores into `void* g_trampolineCompletedGamesListUpdate` |

---

## 5. G4 — `war3hook_internal.h` Split & Deduplication (`g4-internal-header-split.diff`)

- Converted `hooker/war3hook_internal.h` (**4,234 → 46 lines**) into a thin umbrella header including 5 themed sub-headers in exact original order (zero `.cpp`/`.inl` `#include` edits; all 5 sub-headers registered in `CMakeLists.txt`):
  1. `hooker/war3hook_internal_state.h` (464 lines): runtime globals, config constants, profiler, DLL lifecycle.
  2. `hooker/war3hook_internal_offsets.h` (1,608 lines): all `g_offsetFor*`, `g_offsetsFor*`, `g_signFor*`, `g_original*`, byte buffers, trampolines, return addresses.
  3. `hooker/war3hook_internal_engine.h` (281 lines): inline hook core, IAT lookup, `findVersionOffset*`, `performOffsetTest*`.
  4. `hooker/war3hook_internal_hooks.h` (733 lines): `gfx`, `ui`, `lobby`, `jass`, `net`, `storm` hook declarations.
  5. `hooker/war3hook_internal_runtime.h` (411 lines): `proto`, `process`, shop/`ai`, `ipc`, `threads`, `overlay`, `game`, `watchdog`, `ENABLE_TEST_HOOKS` dump decls.
- Removed **708 unique exact-duplicate declarations** (715 lines) from `war3hook_internal_*.h` whose normalized signature already exists verbatim in `war3hook.h`.

### Verification Output (`tools/verify_header_split.py`)
```text
Before union declarations: 3099
After  union declarations: 3099
Missing: 0, Extra: 0
Deduplicated from war3hook_internal_*.h (already in war3hook.h): 708
  war3hook.h: 955 declarations
  war3hook_internal.h: 0 declarations
  war3hook_internal_engine.h: 39 declarations
  war3hook_internal_hooks.h: 165 declarations
  war3hook_internal_offsets.h: 1445 declarations
  war3hook_internal_runtime.h: 135 declarations
  war3hook_internal_state.h: 360 declarations
RESULT: PASS (100% identical combined declaration set)
```

---

## 6. 未合并项

1. **G1 Duplicate Table Data**: `g_offsetsForGameLogPasswordMixedCase[1]` and `g_offsetsForGameRegPasswordMixedCase[1]` hold identical 11-version `DWORD` entries; kept as separate tables per task rule.
2. **G1 Non-DWORD Map**: `g_offsetsForGameCameraZoomLevelImm4` (`std::map<std::string, std::vector<DWORD>>`, 1 entry for `1.27.0.52240`, directly `.find()`-ed at `war3hook.cpp:3012`) was left untouched.
3. **G2 AI Compatibility Overload**: `findVersionOffset(const std::map<std::string, DWORD>&, ...)` is retained for `war3hook_ai_lane.inl`.
4. **G3 Special Hooks (4)**: #04 (`GameBnetLoginEmailPanel_`), #05 (`GameBnetBadPassDialog__` Code:305), #16 (`GameNetEventSlotInfoJoin`), and #34 (`CompletedGamesListUpdate`) kept outside the descriptor table.
5. **G4 Non-Exact Duplicates Between `war3hook.h` and `war3hook_internal_*.h`**:
   - 217 cosmetic duplicates (default args / `[[maybe_unused]]` / parameter name differences) and 12 macro-spelling duplicates (`WSAAPI`/`WINAPI` vs `__stdcall`) kept untouched.
   - **3 real signature mismatches** kept untouched (all 3 have stale declarations in `war3hook.h` while `war3hook_internal_*.h` matches the `.cpp` definition):
     - `applyRigidPhysics` (`war3hook.h:3558` 12 params vs `war3hook_overlay.cpp:1616` 13 params)
     - `resolveAxisPush` (`war3hook.h:3546` 6 params vs `war3hook_overlay.cpp:1590` 7 params)
     - `installInlineHookEx` (`war3hook.h:2660` `InlineHookResult&` vs `war3hook_engine.cpp:24` `InlineHookResultEx&`)

---

## 7. 疑似错误的偏移 / 特征码 / 代码（只列不改）

1. **`war3hook_lobby.cpp:3297-3298` (`hookGameNetEventSlotInfoJoin`)**: calls `findVersionOffset(...)` without assigning the return values to `g_offsetForGameNetEventSlotInfoJoin[0]` / `[1]`.
2. **`war3hook_lobby.cpp:466` (`hookGameChatRecipientInGame_`)**: `[1]` calls `findVersionOffset(g_offsetsForGameChatRecipientInGame_[1], g_detectedWar3Version, g_signForGameChatRecipientInGame_)` without `, true` (`resolveOpcode`), unlike all other 2-offset hooks.
3. **`war3hook_engine.cpp` (`findVersionOffset` single-string overload)**: `if (opcode != OPCODE_MOV_EAX_MEM && opcode != OPCODE_MOV_ECX_IMM) return offset;` rendered the subsequent `OPCODE_CALL`/`OPCODE_JMP`/`OPCODE_PUSH_LONG` branch unreachable (preserved verbatim via `OffsetOpcodeMode::LegacyMovOnly`).
4. **`war3hook.h` stale/unused declarations**: the 3 mismatched prototypes above (`applyRigidPhysics`, `resolveAxisPush`, `installInlineHookEx`), plus unimplemented `findVersionVtable` / `performVtableTest`.

---

## 8. Affected Files & Residual Risks

- **Affected Files**: `CMakeLists.txt`, `hooker/war3hook.h`, `hooker/war3hook.cpp`, `hooker/war3hook_offsets.cpp`, `hooker/war3hook_jass.cpp`, `hooker/war3hook_engine.cpp`, `hooker/war3hook_gfx.cpp`, `hooker/war3hook_process.cpp`, `hooker/war3hook_lobby.cpp`, `hooker/war3hook_internal.h`, and 5 new headers `hooker/war3hook_internal_{state,offsets,engine,hooks,runtime}.h`.
- **Untouched**: all `hooker/war3hook_ai*` files (0 lines changed), all `War3Bot` files.
- **Residual Risks**: Very low. Every offset table entry (2,154/2,154), signature (124/124), and header declaration (3,099/3,099) is mechanically verified, and G0 provides a live 1.26 runtime byte-for-byte cross-check before and after applying G1–G4.
