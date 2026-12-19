# Grok Batch 1n 交付说明

基线 War3Launcher main@4c7e4bd。主仓库没有改，没有提交，没有推送。

补丁在 `core.autocrlf=true` 的检出里生成：工作区是 CRLF，`git diff` 写出 LF 补丁。

## 内容

- `N1-launcher-netmgr-helpers-split.diff`
- `tools/split_batch1n.py`、`tools/verify_batch1n.py`
- `MOVE-CHECK.md`、`DESIGN.md`

重放：

```bat
python tools/split_batch1n.py --root <干净的 War3Launcher 检出> --diff N1-launcher-netmgr-helpers-split.diff
python tools/verify_batch1n.py --baseline-cpp <基线 NetworkManager_Helpers.cpp> --split-root <拆分后的树> --baseline-header <基线 NetworkManager.h>
```

## MSVC 编译

构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`，`ENABLED_AI_CONTROL=ON`，`ENABLE_TEST_HOOKS=ON`。三个本批源文件先编过。第一次全量在无关文件上遇到 `C1051`，删掉过期 PDB 后增量重试退出码 0。与本批文件有关的行，以及日志里仅有的警告：

```
[190/225] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Helpers.cpp.obj
[191/225] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Helpers_BotStatus.cpp.obj
[192/225] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Helpers_Strings.cpp.obj
C:\War3Build\b1n\managers\AiControlManager.cpp(2066): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
C:\War3Build\b1n\managers\AiControlManager.cpp(2088): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
[222/225] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_qml.cpp.obj
FAILED: CMakeFiles/War3Launcher.dir/War3Launcher_autogen/EWIEGA46WW/qrc_qml.cpp.obj
C:\War3Build\b1n\build\Desktop_Qt_5_15_2_MSVC_32bit_Release\War3Launcher_autogen\EWIEGA46WW\qrc_qml.cpp: error C2471: cannot update program database ''
C:\War3Build\b1n\build\Desktop_Qt_5_15_2_MSVC_32bit_Release\War3Launcher_autogen\EWIEGA46WW\qrc_qml.cpp: fatal error C1051: program database file, '', has an obsolete format, delete it and recompile
[223/225] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_utils.cpp.obj
FAILED: CMakeFiles/War3Launcher.dir/War3Launcher_autogen/EWIEGA46WW/qrc_utils.cpp.obj
C:\War3Build\b1n\build\Desktop_Qt_5_15_2_MSVC_32bit_Release\War3Launcher_autogen\EWIEGA46WW\qrc_utils.cpp: error C2471: cannot update program database ''
C:\War3Build\b1n\build\Desktop_Qt_5_15_2_MSVC_32bit_Release\War3Launcher_autogen\EWIEGA46WW\qrc_utils.cpp: fatal error C1051: program database file, '', has an obsolete format, delete it and recompile
ninja: build stopped: subcommand failed.
```

增量重试：

```
ninja: Entering directory `C:\War3Build\b1n\build\Desktop_Qt_5_15_2_MSVC_32bit_Release'
[1/4] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_utils.cpp.obj
[2/4] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_qml.cpp.obj
[3/4] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_images.cpp.obj
[4/4] Linking CXX executable War3Launcher.exe
MSVC_BUILD_OK
```

基线 `NetworkManager_Helpers.cpp` 用同一套 MSVC 参数单独编译，退出码 0，没有 `warning C`：

```
**********************************************************************
** Visual Studio 2026 Developer Command Prompt v18.12.1
** Copyright (c) 2026 Microsoft Corporation
**********************************************************************
[vcvarsall.bat] Environment initialized for: 'x86'
ninja: Entering directory `C:\War3Build\b1n\build\Desktop_Qt_5_15_2_MSVC_32bit_Release'
[1/2] Automatic MOC and UIC for target War3Launcher
[2/2] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Helpers.cpp.obj
MSVC_BASELINE_OBJ_OK
```

保留文件在不定义 `ENABLE_TEST_HOOKS` 下单独编译，退出码 0，没有警告：

```
**********************************************************************
** Visual Studio 2026 Developer Command Prompt v18.12.1
** Copyright (c) 2026 Microsoft Corporation
**********************************************************************
[vcvarsall.bat] Environment initialized for: 'x86'
NetworkManager_Helpers.cpp
MSVC_NOHOOKS_OK
```

## MinGW 编译

构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。配置退出码 0，三个 `.obj` 退出码 0。与本批文件有关的行：

```
-- Configuring done (3.4s)
-- Generating done (1.4s)
MINGW_CONFIGURE_OK
[122/124] Building CXX object CMakeFiles/War3Launcher.dir/managers/NetworkManager_Helpers.cpp.obj
[123/124] Building CXX object CMakeFiles/War3Launcher.dir/managers/NetworkManager_Helpers_BotStatus.cpp.obj
[124/124] Building CXX object CMakeFiles/War3Launcher.dir/managers/NetworkManager_Helpers_Strings.cpp.obj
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
D:/Qt/workspace/War3Analysis/patches/refactor-batch1n/N1-launcher-netmgr-helpers-split.diff:1203: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch1n/N1-launcher-netmgr-helpers-split.diff:1652: new blank line at EOF.
+
warning: 2 lines add whitespace errors.


applied_match_split=True
```

应用后的文件与拆分树逐字节相同。`split_batch1n.py` 重跑生成的 diff 与交付 diff 逐字节相同。
