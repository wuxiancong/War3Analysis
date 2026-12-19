# Grok Batch 1m 交付说明

基线 War3Launcher main@b06a5dc。主仓库没有改，没有提交，没有推送。

补丁在 `core.autocrlf=true` 的检出里生成：工作区是 CRLF，`git diff` 写出 LF 补丁。

## 内容

- `M1-launcher-netmgr-commands-split.diff`
- `tools/split_batch1m.py`、`tools/verify_batch1m.py`
- `MOVE-CHECK.md`、`DESIGN.md`

重放：

```bat
python tools/split_batch1m.py --root <干净的 War3Launcher 检出> --diff M1-launcher-netmgr-commands-split.diff
python tools/verify_batch1m.py --baseline-cpp <基线 NetworkManager_Commands.cpp> --split-root <拆分后的树> --baseline-header <基线 NetworkManager.h>
```

## MSVC 编译

构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`，`ENABLED_AI_CONTROL=ON`，`ENABLE_TEST_HOOKS=ON`。四个本批源文件先编过。第一次全量在无关文件上遇到 `C1090`，增量重试后退出码 0。与本批文件有关的行，以及日志里仅有的警告：

```
[179/218] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Commands.cpp.obj
[180/218] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Commands_Game.cpp.obj
[181/218] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Commands_Room.cpp.obj
[182/218] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Commands_Shop.cpp.obj
C:\War3Build\b1m\managers\AiControlManager.cpp(2066): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
C:\War3Build\b1m\managers\AiControlManager.cpp(2088): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
[212/218] Building CXX object CMakeFiles\War3Launcher.dir\detectors\VisualPCDetector.cpp.obj
FAILED: CMakeFiles/War3Launcher.dir/detectors/VisualPCDetector.cpp.obj
C:\War3Build\b1m\detectors\VisualPCDetector.cpp(1047): fatal error C1090: PDB API call failed, error code '23': (0x000006BA)
[213/218] Building CXX object CMakeFiles\War3Launcher.dir\qrc_translations_generated.cpp.obj
FAILED: CMakeFiles/War3Launcher.dir/qrc_translations_generated.cpp.obj
C:\War3Build\b1m\build\Desktop_Qt_5_15_2_MSVC_32bit_Release\qrc_translations_generated.cpp(176218): fatal error C1090: PDB API call failed, error code '23': (0x000006BA)
ninja: build stopped: subcommand failed.
```

增量重试：

```
ninja: Entering directory `C:\War3Build\b1m\build\Desktop_Qt_5_15_2_MSVC_32bit_Release'
[1/7] Building CXX object CMakeFiles\War3Launcher.dir\qrc_translations_generated.cpp.obj
[2/7] Building CXX object CMakeFiles\War3Launcher.dir\detectors\VisualPCDetector.cpp.obj
[3/7] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_qml.cpp.obj
[4/7] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_utils.cpp.obj
[5/7] Building CXX object CMakeFiles\War3Launcher.dir\managers\AiTestCommands.cpp.obj
[6/7] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_images.cpp.obj
[7/7] Linking CXX executable War3Launcher.exe
MSVC_BUILD_OK
```

基线 `NetworkManager_Commands.cpp` 用同一套 MSVC 参数单独编译，退出码 0，没有 `warning C`：

```
**********************************************************************
** Visual Studio 2026 Developer Command Prompt v18.12.1
** Copyright (c) 2026 Microsoft Corporation
**********************************************************************
[vcvarsall.bat] Environment initialized for: 'x86'
ninja: Entering directory `C:\War3Build\b1m\build\Desktop_Qt_5_15_2_MSVC_32bit_Release'
[1/2] Automatic MOC and UIC for target War3Launcher
[2/2] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Commands.cpp.obj
MSVC_BASELINE_OBJ_OK
```

## MinGW 编译

构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。配置退出码 0，四个 `.obj` 退出码 0。与本批文件有关的行：

```
-- Configuring done (1.5s)
-- Generating done (0.6s)
MINGW_CONFIGURE_OK
[117/120] Building CXX object CMakeFiles/War3Launcher.dir/managers/NetworkManager_Commands.cpp.obj
[118/120] Building CXX object CMakeFiles/War3Launcher.dir/managers/NetworkManager_Commands_Game.cpp.obj
[119/120] Building CXX object CMakeFiles/War3Launcher.dir/managers/NetworkManager_Commands_Shop.cpp.obj
[120/120] Building CXX object CMakeFiles/War3Launcher.dir/managers/NetworkManager_Commands_Room.cpp.obj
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
D:/Qt/workspace/War3Analysis/patches/refactor-batch1m/M1-launcher-netmgr-commands-split.diff:1700: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch1m/M1-launcher-netmgr-commands-split.diff:2207: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch1m/M1-launcher-netmgr-commands-split.diff:2404: new blank line at EOF.
+
warning: 3 lines add whitespace errors.


applied_match_split=True
```

应用后的文件与拆分树逐字节相同。`split_batch1m.py` 重跑生成的 diff 与交付 diff 逐字节相同。
