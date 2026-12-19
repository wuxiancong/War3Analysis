# Grok Batch 1h 交付说明

基线 War3Launcher main@303f902。主仓库没有改，没有提交，没有推送。

补丁在 `core.autocrlf=true` 的检出里生成：工作区是 CRLF，`git diff` 写出 LF 补丁。

## 内容

- `H1-launcher-settingsmanager-split.diff`
- `tools/split_batch1h.py`、`tools/verify_batch1h.py`
- `MOVE-CHECK.md`、`DESIGN.md`

重放：

```bat
python tools/split_batch1h.py --root <干净的 War3Launcher 检出> --diff H1-launcher-settingsmanager-split.diff
python tools/verify_batch1h.py --baseline-cpp <基线 SettingsManager.cpp> --split-root <拆分后的树> --baseline-header <基线 SettingsManager.h>
```

## MSVC 编译

构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`。退出码 0。与本批文件有关的行：

```
-- Configuring done (5.1s)
-- Generating done (1.7s)
[155/183] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager.cpp.obj
[156/183] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager_Setters.cpp.obj
[157/183] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager_KeySchemes.cpp.obj
[158/183] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager_GameSync.cpp.obj
[159/183] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager_Paths.cpp.obj
[160/183] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager_SharedMemory.cpp.obj
[161/183] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager_Shout.cpp.obj
[162/183] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager_Storage.cpp.obj
C:\War3Build\g1h\managers\AiControlManager.cpp(2066): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
C:\War3Build\g1h\managers\AiControlManager.cpp(2088): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
[183/183] Linking CXX executable War3Launcher.exe
MSVC_BUILD_OK
```

基线 `SettingsManager.cpp` 用同一套 MSVC 参数单独编译，退出码 0，没有 `warning C`：

```
**********************************************************************
** Visual Studio 2026 Developer Command Prompt v18.12.1
** Copyright (c) 2026 Microsoft Corporation
**********************************************************************
[vcvarsall.bat] Environment initialized for: 'x86'
ninja: Entering directory `C:\War3Build\g1h\build\Desktop_Qt_5_15_2_MSVC_32bit_Release'
[0/1] Re-running CMake...
-- >> Automation test hooks (ENABLE_TEST_HOOKS): OFF
-- Final Hook Exports:
	initialize
	getHookStatus
	installAllHooks
	uninstallAllHooks
	isWar3HookInitialized
	getOriginalGameChatInputLogicInGame
-- >> Translation enabled. Prefix: War3Launcher_ | Mode: MODE_2
-- [AutoDeploy] 成功定位 v145 运行库路径: C:/Program Files (x86)/Microsoft Visual Studio/18/BuildTools/VC/Redist/MSVC/14.52.37025/x86/Microsoft.VC145.CRT
-- Configuring done (0.3s)
-- Generating done (1.2s)
-- Build files have been written to: C:/War3Build/g1h/build/Desktop_Qt_5_15_2_MSVC_32bit_Release
[1/10] Automatic MOC and UIC for target War3Load
[2/8] Automatic MOC and UIC for target War3Hook
[3/6] Automatic MOC and UIC for target War3Launcher
[4/6] Generating qrc_translations_generated.cpp
[5/6] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager.cpp.obj
BASELINE_RC 0
MSVC_BASELINE_OBJ_OK
```

## MinGW 编译

构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。配置退出码 0，八个 `.obj` 退出码 0。与本批文件有关的行：

```
-- Configuring done (2.6s)
-- Generating done (1.9s)
CMake Warning:
    CMAKE_C_COMPILER
MINGW_CONFIGURE_OK
[101/108] Building CXX object CMakeFiles/War3Launcher.dir/managers/SettingsManager_KeySchemes.cpp.obj
[102/108] Building CXX object CMakeFiles/War3Launcher.dir/managers/SettingsManager_SharedMemory.cpp.obj
[103/108] Building CXX object CMakeFiles/War3Launcher.dir/managers/SettingsManager_Setters.cpp.obj
[104/108] Building CXX object CMakeFiles/War3Launcher.dir/managers/SettingsManager_Paths.cpp.obj
[105/108] Building CXX object CMakeFiles/War3Launcher.dir/managers/SettingsManager_GameSync.cpp.obj
[106/108] Building CXX object CMakeFiles/War3Launcher.dir/managers/SettingsManager.cpp.obj
[107/108] Building CXX object CMakeFiles/War3Launcher.dir/managers/SettingsManager_Storage.cpp.obj
[108/108] Building CXX object CMakeFiles/War3Launcher.dir/managers/SettingsManager_Shout.cpp.obj
MINGW_OBJS_OK
```

Ninja 编这些 `.obj` 时会先编 Hook / tester 依赖。那些目标里原有的 `warning:` 和 `utils/QrCode.js` 提示与本批文件无关。

## 补丁应用

干净基线上的原样输出：

```
===== git apply --check =====
exit_code=0
--- stdout ---
--- stderr ---

===== git apply --cached --check =====
exit_code=0
--- stdout ---
--- stderr ---

===== git apply =====
exit_code=0
--- stdout ---
--- stderr ---
D:/Qt/workspace/War3Analysis/patches/refactor-batch1h/H1-launcher-settingsmanager-split.diff:4155: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch1h/H1-launcher-settingsmanager-split.diff:4499: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch1h/H1-launcher-settingsmanager-split.diff:5470: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch1h/H1-launcher-settingsmanager-split.diff:6211: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch1h/H1-launcher-settingsmanager-split.diff:6758: new blank line at EOF.
+
warning: squelched 1 whitespace error
warning: 6 lines add whitespace errors.

applied_match_split=True
```

应用后的文件与拆分树逐字节相同。`split_batch1h.py` 重跑生成的 diff 与交付 diff 逐字节相同。
