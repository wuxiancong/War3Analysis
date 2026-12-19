# Refactor Batch 5c — Apply, Build, Verify & Rollback Guide

- **Target Repo**: `War3Launcher` only (baseline `main@3a1a76a`). `War3Bot` and `hooker/war3hook_ai*` are untouched.

---

## 1. Patch Apply Order

```powershell
cd D:\Qt\workspace\War3Launcher
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\g0-offset-dump.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\g1-version-profile.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\g2-find-version-offset.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\g3-inline-hook-table.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\g4-internal-header-split.diff
```

---

## 2. Build Commands (`ENABLE_TEST_HOOKS=ON` and `OFF`)

```powershell
$env:PATH = "D:\Qt\Tools\Ninja;D:\Qt\Tools\CMake_64\bin;$env:PATH"

# ON build (includes G0 offsets_dump.log in hook.dll):
cmd /c 'call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul && cmake -S <LauncherDir> -B <BuildOn> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=ON && cmake --build <BuildOn> --target War3Hook War3Launcher --parallel'

# OFF build (production / G0 dump compiled out):
cmd /c 'call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul && cmake -S <LauncherDir> -B <BuildOff> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=OFF && cmake --build <BuildOff> --target War3Hook War3Launcher --parallel'
```

Confirm `<BuildDir>\hook.dll` and `<BuildDir>\War3Launcher.exe` are produced with 0 errors and 0 new warnings (baseline has 2 pre-existing C4573 warnings in `AiControlManager.cpp`).

---

## 3. Core Verification: G0 Runtime Dump Comparison (1.26)

1. **Old dump (baseline `3a1a76a` + `g0-offset-dump.diff` only)**:
   - Apply only `g0-offset-dump.diff`, build `War3Hook` (`ENABLE_TEST_HOOKS=ON`), sync to `C:\War3Run`, launch War3 1.26 once so `initialize()` completes, then save:
     ```powershell
     Copy-Item C:\War3Run\War3Launcher\logs\offsets_dump.log C:\War3Run\War3Launcher\logs\offsets_dump_old.log
     ```
2. **New dump (all 5 diffs `g0 → g4`)**:
   - Apply `g1`–`g4`, rebuild `War3Hook` (`ENABLE_TEST_HOOKS=ON`), sync to `C:\War3Run`, launch War3 1.26 once, then compare byte-for-byte:
     ```powershell
     $old = (Get-FileHash C:\War3Run\War3Launcher\logs\offsets_dump_old.log -Algorithm SHA256).Hash
     $new = (Get-FileHash C:\War3Run\War3Launcher\logs\offsets_dump.log -Algorithm SHA256).Hash
     Write-Host "OLD: $old`nNEW: $new`nMATCH: $($old -eq $new)"
     fc.exe /b C:\War3Run\War3Launcher\logs\offsets_dump_old.log C:\War3Run\War3Launcher\logs\offsets_dump.log
     ```
   - **Expected**: `MATCH: True` and `FC: no differences encountered` (100% byte-for-byte identical across all 197 DWORD tables, MultiLevelRVA table, 126 signatures, and all 142 resolved `g_offsetFor*` values).

---

## 4. Static Verification Scripts

### G1 — All 11 Versions Offset & Signature Cross-Check (`tools/compare_offsets.py`)
```powershell
python D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\tools\compare_offsets.py `
  --before <baseline_1f747f1>\hooker\war3hook_offsets.cpp <baseline_1f747f1>\hooker\war3hook_jass.cpp `
  --after <patched>\hooker\war3hook_offsets.cpp <patched>\hooker\war3hook_jass.cpp
```
Expected: `DWORD tables: before=197, after=197, missing=0, extra=0, diff=0`, `MultiLevelRVA tables: 1/1`, `Signatures: 124/124`, `Total verified offset entries across 11 versions: 2154`, `RESULT: PASS`.

### G4 — Header Declaration-Set Parity (`tools/verify_header_split.py`)
```powershell
python D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\tools\verify_header_split.py `
  --before <pre_g4>\hooker\war3hook.h <pre_g4>\hooker\war3hook_internal.h `
  --after <patched>\hooker\war3hook.h <patched>\hooker\war3hook_internal.h <patched>\hooker\war3hook_internal_state.h <patched>\hooker\war3hook_internal_offsets.h <patched>\hooker\war3hook_internal_engine.h <patched>\hooker\war3hook_internal_hooks.h <patched>\hooker\war3hook_internal_runtime.h
```
Expected: `Before union declarations: 3099`, `After union declarations: 3099`, `Missing: 0, Extra: 0`, `Deduplicated: 708`, `RESULT: PASS`.

---

## 5. Regression Suites (Why All Should Pass)

| Suite | Expected | Rationale |
|---|---|---|
| `Check-ProtocolSync.ps1` (2) | PASS | `Protocol.h` untouched; wire structures unchanged. |
| `Test-RoomFlow.ps1 -Tester Claude` (6) | PASS | All 34 lobby hooks preserve identical install order, patch lengths (incl. Code:305 5/6-byte `DialogShow`), and resolved offsets. |
| `Test-Batch1Refactor.ps1` (17) | PASS | Zero changes to Launcher managers or IPC contracts. |
| `Test-Batch2Concurrency.ps1` (32) | PASS | Static `constexpr` offset tables in `.rdata` eliminate concurrent heap mutation risks during startup. |
| `Test-Batch3b.ps1` (31) | PASS | `readWar3Data` and `findVersionOffset*` preserve exact missing-key vs value-0 and fallback semantics. |
| `Test-StateRefactor.ps1` (83) | PASS | Watchdog, launch progress codes, and UI hooks untouched. |
| `Scripts\Start-AiGame.ps1 -Hero cm -NoLock -Tester Claude` | PASS | `war3hook_ai*` untouched; `g_offsetForGameEnumWidgetsInRect`, `g_offsetForGameGetWidgetWorldPos`, `g_offsetForGameHandleToItem`, `g_detectedWar3Version`, and `findVersionOffset(std::map, ...)` keep exact names, types, and values; AI controls hero normally with zero `玩家接管`. |

---

## 6. Rollback

```powershell
cd D:\Qt\workspace\War3Launcher
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\g4-internal-header-split.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\g3-inline-hook-table.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\g2-find-version-offset.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\g1-version-profile.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\g0-offset-dump.diff
```
