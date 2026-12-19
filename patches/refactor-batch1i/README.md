# Grok Batch 1i 交付说明

基线 War3Launcher main@554b0ab。主仓库没有改，没有提交，没有推送。

补丁在 `core.autocrlf=true` 的检出里生成：工作区是 CRLF，`git diff` 写出 LF 补丁。

## 内容

- `I1-launcher-replaymanager-split.diff`
- `tools/split_batch1i.py`、`tools/verify_batch1i.py`
- `MOVE-CHECK.md`、`DESIGN.md`

重放：

```bat
python tools/split_batch1i.py --root <干净的 War3Launcher 检出> --diff I1-launcher-replaymanager-split.diff
python tools/verify_batch1i.py --baseline-cpp <基线 ReplayManager.cpp> --split-root <拆分后的树> --baseline-header <基线 ReplayManager.h>
```

## MSVC 编译

构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`。第一次全量编译退出码 1，五个 `ReplayManager` 源文件已经编过。与本批文件有关的行，以及导致中断的 PDB 错误：

```
[144/191] Building CXX object CMakeFiles\War3Launcher.dir\managers\ReplayManager.cpp.obj
[145/191] Building CXX object CMakeFiles\War3Launcher.dir\managers\ReplayManager_Actions.cpp.obj
[146/191] Building CXX object CMakeFiles\War3Launcher.dir\managers\ReplayManager_Tree.cpp.obj
[147/191] Building CXX object CMakeFiles\War3Launcher.dir\managers\ReplayManager_AutoSave.cpp.obj
[148/191] Building CXX object CMakeFiles\War3Launcher.dir\managers\ReplayManager_W3g.cpp.obj
C:\War3Build\g1i\managers\AiControlManager.cpp(2066): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
C:\War3Build\g1i\managers\AiControlManager.cpp(2088): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
FAILED: CMakeFiles/War3Launcher.dir/functions/BigintFunction.cpp.obj 
C:\War3Build\g1i\functions\BigintFunction.cpp(431): fatal error C1090: PDB API call failed, error code '23': (0x000006BA)
FAILED: CMakeFiles/War3Launcher.dir/functions/BnetSrp3Function.cpp.obj 
C:\War3Build\g1i\functions\BnetSrp3Function.cpp(200): fatal error C1090: PDB API call failed, error code '23': (0x000006BA)
ninja: build stopped: subcommand failed.
```

随后增量重编退出码 0：

```
**********************************************************************
** Visual Studio 2026 Developer Command Prompt v18.12.1
** Copyright (c) 2026 Microsoft Corporation
**********************************************************************
[vcvarsall.bat] Environment initialized for: 'x86'
[1/15] Building CXX object CMakeFiles\War3Launcher.dir\functions\BigintFunction.cpp.obj
[2/15] Building CXX object CMakeFiles\War3Launcher.dir\functions\BnetSrp3Function.cpp.obj
[3/15] Building CXX object CMakeFiles\War3Launcher.dir\functions\IconicThumbnail.cpp.obj
[4/15] Building CXX object CMakeFiles\War3Launcher.dir\functions\MainUIFunction.cpp.obj
[5/15] Building CXX object CMakeFiles\War3Launcher.dir\functions\BnethashFunction.cpp.obj
[6/15] Building CXX object CMakeFiles\War3Launcher.dir\extractors\JassExtractor.cpp.obj
[7/15] Building CXX object CMakeFiles\War3Launcher.dir\detectors\NetworkDetector.cpp.obj
[8/15] Building CXX object CMakeFiles\War3Launcher.dir\detectors\ChinaIPDetector.cpp.obj
[9/15] Building CXX object CMakeFiles\War3Launcher.dir\blockers\SystemHotkeyBlocker.cpp.obj
[10/15] Building CXX object CMakeFiles\War3Launcher.dir\detectors\VisualPCDetector.cpp.obj
[11/15] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_qml.cpp.obj
[12/15] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_utils.cpp.obj
[13/15] Building CXX object CMakeFiles\War3Launcher.dir\qrc_translations_generated.cpp.obj
[14/15] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_images.cpp.obj
[15/15] Linking CXX executable War3Launcher.exe
MSVC_BUILD_OK
```

基线 `ReplayManager.cpp` 用同一套 MSVC 参数单独编译，退出码 0，没有 `warning C`：

```
**********************************************************************
** Visual Studio 2026 Developer Command Prompt v18.12.1
** Copyright (c) 2026 Microsoft Corporation
**********************************************************************
[vcvarsall.bat] Environment initialized for: 'x86'
ninja: Entering directory `C:\War3Build\g1i\build\Desktop_Qt_5_15_2_MSVC_32bit_Release'
[1/2] Automatic MOC and UIC for target War3Launcher
[2/2] Building CXX object CMakeFiles\War3Launcher.dir\managers\ReplayManager.cpp.obj
BASELINE_RC 0
MSVC_BASELINE_OBJ_OK
```

## MinGW 编译

构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。配置退出码 0，五个 `.obj` 退出码 0。与本批文件有关的行：

```
-- Configuring done (1.8s)
-- Generating done (0.8s)
CMake Warning:
    CMAKE_C_COMPILER
MINGW_CONFIGURE_OK
[105/109] Building CXX object CMakeFiles/War3Launcher.dir/managers/ReplayManager_AutoSave.cpp.obj
[106/109] Building CXX object CMakeFiles/War3Launcher.dir/managers/ReplayManager_Actions.cpp.obj
[107/109] Building CXX object CMakeFiles/War3Launcher.dir/managers/ReplayManager_Tree.cpp.obj
[108/109] Building CXX object CMakeFiles/War3Launcher.dir/managers/ReplayManager.cpp.obj
[109/109] Building CXX object CMakeFiles/War3Launcher.dir/managers/ReplayManager_W3g.cpp.obj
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
D:/Qt/workspace/War3Analysis/patches/refactor-batch1i/I1-launcher-replaymanager-split.diff:4722: trailing whitespace.
    
D:/Qt/workspace/War3Analysis/patches/refactor-batch1i/I1-launcher-replaymanager-split.diff:3000: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch1i/I1-launcher-replaymanager-split.diff:3649: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch1i/I1-launcher-replaymanager-split.diff:4111: new blank line at EOF.
+
warning: 4 lines add whitespace errors.

applied_match_split=True
```

应用后的文件与拆分树逐字节相同。`split_batch1i.py` 重跑生成的 diff 与交付 diff 逐字节相同。
