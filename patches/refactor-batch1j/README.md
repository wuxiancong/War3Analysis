# Grok Batch 1j 交付说明

基线 War3Launcher main@4099613。主仓库没有改，没有提交，没有推送。

补丁在 `core.autocrlf=true` 的检出里生成：工作区是 CRLF，`git diff` 写出 LF 补丁。

## 内容

- `J1-launcher-clientmanager-split.diff`
- `tools/split_batch1j.py`、`tools/verify_batch1j.py`
- `MOVE-CHECK.md`、`DESIGN.md`

重放：

```bat
python tools/split_batch1j.py --root <干净的 War3Launcher 检出> --diff J1-launcher-clientmanager-split.diff
python tools/verify_batch1j.py --baseline-cpp <基线 ClientManager.cpp> --split-root <拆分后的树> --baseline-header <基线 ClientManager.h>
```

## MSVC 编译

构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`，`ENABLED_AI_CONTROL=ON`，`ENABLE_TEST_HOOKS=ON`。第一次全量编译退出码 1，五个 `ClientManager` 源文件已经编过。与本批文件有关的行，以及导致中断的 PDB 错误：

```
[151/198] Building CXX object CMakeFiles\War3Launcher.dir\managers\ClientManager.cpp.obj
[152/198] Building CXX object CMakeFiles\War3Launcher.dir\managers\ClientManager_Auth.cpp.obj
[153/198] Building CXX object CMakeFiles\War3Launcher.dir\managers\ClientManager_Bnftp.cpp.obj
[154/198] Building CXX object CMakeFiles\War3Launcher.dir\managers\ClientManager_Chat.cpp.obj
[155/198] Building CXX object CMakeFiles\War3Launcher.dir\managers\ClientManager_Rooms.cpp.obj
FAILED: CMakeFiles/War3Launcher.dir/managers/CaptchaManager.cpp.obj 
C:\War3Build\b1j\managers\CaptchaManager.cpp(78): fatal error C1090: PDB API call failed, error code '23': (0x000006BA)
FAILED: CMakeFiles/War3Launcher.dir/managers/NetworkManager.cpp.obj 
C:\War3Build\b1j\managers\NetworkManager.cpp(1378): fatal error C1090: PDB API call failed, error code '23': (0x000006BA)
ninja: build stopped: subcommand failed.
```

随后增量重编退出码 0：

```
**********************************************************************
** Visual Studio 2026 Developer Command Prompt v18.12.1
** Copyright (c) 2026 Microsoft Corporation
**********************************************************************
[vcvarsall.bat] Environment initialized for: 'x86'
[1/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\CaptchaManager.cpp.obj
[2/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager.cpp.obj
[3/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Turn.cpp.obj
[4/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Ipc.cpp.obj
[5/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Chat.cpp.obj
[6/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Responses.cpp.obj
[7/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Commands.cpp.obj
[8/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Receive.cpp.obj
[9/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Timers.cpp.obj
[10/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Helpers.cpp.obj
[11/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\UpdatesManager.cpp.obj
[12/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\VersionManager.cpp.obj
[13/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\LanguageManager.cpp.obj
[14/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager.cpp.obj
[15/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager_Setters.cpp.obj
[16/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager_GameSync.cpp.obj
[17/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager_KeySchemes.cpp.obj
[18/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager_Paths.cpp.obj
[19/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager_SharedMemory.cpp.obj
[20/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager_Shout.cpp.obj
[21/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager_Storage.cpp.obj
[22/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\RegisterManager.cpp.obj
[23/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\TranslateManager.cpp.obj
[24/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\AnimationManager.cpp.obj
[25/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\PermissionManager.cpp.obj
[26/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\AiControlManager.cpp.obj
C:\War3Build\b1j\managers\AiControlManager.cpp(2066): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
C:\War3Build\b1j\managers\AiControlManager.cpp(2088): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
[27/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\AiRemoteCommands.cpp.obj
[28/43] Building CXX object CMakeFiles\War3Launcher.dir\functions\BigintFunction.cpp.obj
[29/43] Building CXX object CMakeFiles\War3Launcher.dir\functions\BnetSrp3Function.cpp.obj
[30/43] Building CXX object CMakeFiles\War3Launcher.dir\functions\IconicThumbnail.cpp.obj
[31/43] Building CXX object CMakeFiles\War3Launcher.dir\functions\MainUIFunction.cpp.obj
[32/43] Building CXX object CMakeFiles\War3Launcher.dir\functions\BnethashFunction.cpp.obj
[33/43] Building CXX object CMakeFiles\War3Launcher.dir\extractors\JassExtractor.cpp.obj
[34/43] Building CXX object CMakeFiles\War3Launcher.dir\detectors\NetworkDetector.cpp.obj
[35/43] Building CXX object CMakeFiles\War3Launcher.dir\detectors\ChinaIPDetector.cpp.obj
[36/43] Building CXX object CMakeFiles\War3Launcher.dir\blockers\SystemHotkeyBlocker.cpp.obj
[37/43] Building CXX object CMakeFiles\War3Launcher.dir\detectors\VisualPCDetector.cpp.obj
[38/43] Building CXX object CMakeFiles\War3Launcher.dir\qrc_translations_generated.cpp.obj
[39/43] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_qml.cpp.obj
[40/43] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_utils.cpp.obj
[41/43] Building CXX object CMakeFiles\War3Launcher.dir\managers\AiTestCommands.cpp.obj
[42/43] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_images.cpp.obj
[43/43] Linking CXX executable War3Launcher.exe
MSVC_BUILD_OK
```

基线 `ClientManager.cpp` 用同一套 MSVC 参数单独编译，退出码 0，没有 `warning C`：

```
**********************************************************************
** Visual Studio 2026 Developer Command Prompt v18.12.1
** Copyright (c) 2026 Microsoft Corporation
**********************************************************************
[vcvarsall.bat] Environment initialized for: 'x86'
ninja: Entering directory `C:\War3Build\b1j\build\Desktop_Qt_5_15_2_MSVC_32bit_Release'
[1/2] Automatic MOC and UIC for target War3Launcher
[2/2] Building CXX object CMakeFiles\War3Launcher.dir\managers\ClientManager.cpp.obj
MSVC_BASELINE_OBJ_OK
```

## MinGW 编译

构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。配置退出码 0，五个 `.obj` 退出码 0。与本批文件有关的行：

```
-- Configuring done (1.6s)
-- Generating done (0.6s)
MINGW_CONFIGURE_OK
[107/111] Building CXX object CMakeFiles/War3Launcher.dir/managers/ClientManager_Auth.cpp.obj
[108/111] Building CXX object CMakeFiles/War3Launcher.dir/managers/ClientManager.cpp.obj
[109/111] Building CXX object CMakeFiles/War3Launcher.dir/managers/ClientManager_Chat.cpp.obj
[110/111] Building CXX object CMakeFiles/War3Launcher.dir/managers/ClientManager_Bnftp.cpp.obj
[111/111] Building CXX object CMakeFiles/War3Launcher.dir/managers/ClientManager_Rooms.cpp.obj
MINGW_OBJS_OK
CMake Warning:
    CMAKE_C_COMPILER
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
D:/Qt/workspace/War3Analysis/patches/refactor-batch1j/J1-launcher-clientmanager-split.diff:2181: trailing whitespace.
        
D:/Qt/workspace/War3Analysis/patches/refactor-batch1j/J1-launcher-clientmanager-split.diff:2193: trailing whitespace.
        
warning: 2 lines add whitespace errors.

applied_match_split=True
```

应用后的文件与拆分树逐字节相同。`split_batch1j.py` 重跑生成的 diff 与交付 diff 逐字节相同。
