# Grok Batch 1o 交付说明

基线 War3Launcher main@1a15247。主仓库没有改，没有提交，没有推送。

补丁在 `core.autocrlf=true` 的检出里生成：工作区是 CRLF，`git diff` 写出 LF 补丁。

## 内容

- `O1-launcher-roommgr-receive-split.diff`
- `tools/split_batch1o.py`、`tools/verify_batch1o.py`
- `MOVE-CHECK.md`、`DESIGN.md`

重放：

```bat
python tools/split_batch1o.py --root <干净的 War3Launcher 检出> --diff O1-launcher-roommgr-receive-split.diff
python tools/verify_batch1o.py --baseline-cpp <基线 RoomManager_Receive.cpp> --split-root <拆分后的树> --baseline-header <基线 RoomManager.h>
```

## MSVC 编译

构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`，`ENABLED_AI_CONTROL=ON`，`ENABLE_TEST_HOOKS=ON`。全量编译退出码 0。与本批文件有关的行，以及日志里仅有的警告：

```
ninja: Entering directory `C:\War3Build\b1o\build\Desktop_Qt_5_15_2_MSVC_32bit_Release'
[156/230] Building CXX object CMakeFiles\War3Launcher.dir\managers\RoomManager_Receive.cpp.obj
[157/230] Building CXX object CMakeFiles\War3Launcher.dir\managers\RoomManager_Receive_Events.cpp.obj
[158/230] Building CXX object CMakeFiles\War3Launcher.dir\managers\RoomManager_Receive_Handlers.cpp.obj
C:\War3Build\b1o\managers\AiControlManager.cpp(2066): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
C:\War3Build\b1o\managers\AiControlManager.cpp(2088): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
[230/230] Linking CXX executable War3Launcher.exe
MSVC_BUILD_OK
```

基线 `RoomManager_Receive.cpp` 用同一套 MSVC 参数单独编译，退出码 0，没有 `warning C`：

```
**********************************************************************
** Visual Studio 2026 Developer Command Prompt v18.12.1
** Copyright (c) 2026 Microsoft Corporation
**********************************************************************
[vcvarsall.bat] Environment initialized for: 'x86'
ninja: Entering directory `C:\War3Build\b1o\build\Desktop_Qt_5_15_2_MSVC_32bit_Release'
[1/2] Automatic MOC and UIC for target War3Launcher
[2/2] Building CXX object CMakeFiles\War3Launcher.dir\managers\RoomManager_Receive.cpp.obj
MSVC_BASELINE_OBJ_OK
```

## MinGW 编译

构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。配置退出码 0，三个 `.obj` 退出码 0。与本批文件有关的行：

```
-- Configuring done (1.5s)
-- Generating done (0.6s)
MINGW_CONFIGURE_OK
[125/127] Building CXX object CMakeFiles/War3Launcher.dir/managers/RoomManager_Receive.cpp.obj
[126/127] Building CXX object CMakeFiles/War3Launcher.dir/managers/RoomManager_Receive_Events.cpp.obj
[127/127] Building CXX object CMakeFiles/War3Launcher.dir/managers/RoomManager_Receive_Handlers.cpp.obj
MINGW_OBJS_OK
CMake Warning:
  Manually-specified variables were not used by the project:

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
D:/Qt/workspace/War3Analysis/patches/refactor-batch1o/O1-launcher-roommgr-receive-split.diff:1161: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch1o/O1-launcher-roommgr-receive-split.diff:1628: new blank line at EOF.
+
warning: 2 lines add whitespace errors.


applied_match_split=True
```

应用后的文件与拆分树逐字节相同。`split_batch1o.py` 重跑生成的 diff 与交付 diff 逐字节相同。
