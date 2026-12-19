# Refactor Batch 5d — Apply, Build, Verify & Rollback Guide

- **Target Repo**: `War3Launcher` only (baseline `main@cc174ad`).
- **Note on D2**: Both stale declarations (`resolveAxisPush` 6-param and `applyRigidPhysics` 12-param) in `hooker/war3hook.h` were already removed in commit `56890f7` (prior to `cc174ad`), leaving the exact 7-param / 13-param declarations in `hooker/war3hook_internal_runtime.h`. Hence only `d1-overlay-split.diff` is required.

---

## 1. Patch Apply Order

```powershell
cd D:\Qt\workspace\War3Launcher
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5d\d1-overlay-split.diff
```

---

## 2. Build Commands (`ENABLE_TEST_HOOKS=ON` and `OFF`)

```powershell
$env:PATH = "D:\Qt\Tools\Ninja;D:\Qt\Tools\CMake_64\bin;$env:PATH"

# ON build:
cmd /c 'call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul && cmake -S <LauncherDir> -B <BuildOn> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=ON && cmake --build <BuildOn> --target War3Hook War3Launcher --parallel'

# OFF build:
cmd /c 'call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul && cmake -S <LauncherDir> -B <BuildOff> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=OFF && cmake --build <BuildOff> --target War3Hook War3Launcher --parallel'
```

Confirm `<BuildDir>\hook.dll` and `<BuildDir>\War3Launcher.exe` build with 0 errors and 0 new warnings.

---

## 3. Byte-Identity Verification (`tools/verify_overlay_split.py`)

```powershell
python D:\Qt\workspace\War3Analysis\patches\refactor-batch5d\tools\verify_overlay_split.py `
  --before <baseline_576fa8e>\hooker\war3hook_overlay.cpp `
  --after <patched>\hooker\war3hook_overlay.cpp <patched>\hooker\war3hook_overlay_widgets.cpp <patched>\hooker\war3hook_overlay_physics.cpp <patched>\hooker\war3hook_overlay_hud.cpp <patched>\hooker\war3hook_overlay_panels.cpp `
  --allow-promoted wrapTextToWidth
```

Expected: `Before functions: 166`, `After functions: 166` (102 + 27 + 19 + 9 + 9), `RESULT: PASS`.

---

## 4. Rollback

```powershell
cd D:\Qt\workspace\War3Launcher
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5d\d1-overlay-split.diff
```
