# Grok Batch 1q 交付说明

基线 War3Launcher main@1c151fa。主仓库没有改，没有提交，没有推送。

补丁在 `core.autocrlf=true` 的检出里生成：工作区是 CRLF，`git diff` 写出 LF 补丁。

C: 剩余空间不够放下完整 MSVC 构建，编译目录放在 `D:\War3Build-b1q`。源码检出仍在 `C:\War3Build\b1q`。

## 内容

- `Q1-launcher-roomplayers-split.diff`
- `tools/split_batch1q.py`、`tools/verify_batch1q.py`
- `MOVE-CHECK.md`、`DESIGN.md`

重放：

```bat
python tools/split_batch1q.py --root <干净的 War3Launcher 检出> --diff Q1-launcher-roomplayers-split.diff
python tools/verify_batch1q.py --baseline-cpp <基线 RoomManager_Players.cpp> --split-root <拆分后的树> --baseline-header <基线 RoomManager.h>
```

## MSVC 编译

构建目录 `D:\War3Build-b1q\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`，`ENABLED_AI_CONTROL=ON`，`ENABLE_TEST_HOOKS=ON`。三个本批源文件先编过。第一次全量在无关文件上遇到 `C1090`，增量重试退出码 0。与本批文件有关的行，以及第一次失败和重试里仅有的警告：

```
ninja: Entering directory `D:\War3Build-b1q\Desktop_Qt_5_15_2_MSVC_32bit_Release'
[163/238] Building CXX object CMakeFiles\War3Launcher.dir\managers\RoomManager_Players.cpp.obj
[164/238] Building CXX object CMakeFiles\War3Launcher.dir\managers\RoomManager_Players_Rank.cpp.obj
[165/238] Building CXX object CMakeFiles\War3Launcher.dir\managers\RoomManager_Players_Stats.cpp.obj
[189/238] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager.cpp.obj
FAILED: CMakeFiles/War3Launcher.dir/managers/NetworkManager.cpp.obj
C:\War3Build\b1q\managers\NetworkManager.cpp(1378): fatal error C1090: PDB API call failed, error code '23': (0x000006BA)
[190/238] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Turn.cpp.obj
FAILED: CMakeFiles/War3Launcher.dir/managers/NetworkManager_Turn.cpp.obj
C:\War3Build\b1q\managers\NetworkManager_Turn.cpp(914): fatal error C1090: PDB API call failed, error code '23': (0x000006BA)
ninja: build stopped: subcommand failed.
```

增量重试：

```
ninja: Entering directory `D:\War3Build-b1q\Desktop_Qt_5_15_2_MSVC_32bit_Release'
[1/50] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Turn.cpp.obj
[2/50] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager.cpp.obj
C:\War3Build\b1q\managers\AiControlManager.cpp(2066): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
C:\War3Build\b1q\managers\AiControlManager.cpp(2088): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
[50/50] Linking CXX executable War3Launcher.exe
MSVC_BUILD_OK
```

基线 `RoomManager_Players.cpp` 用同一套 MSVC 参数单独编译，退出码 0，没有 `warning C`：

```
**********************************************************************
** Visual Studio 2026 Developer Command Prompt v18.12.1
** Copyright (c) 2026 Microsoft Corporation
**********************************************************************
[vcvarsall.bat] Environment initialized for: 'x86'
ninja: Entering directory `D:\War3Build-b1q\Desktop_Qt_5_15_2_MSVC_32bit_Release'
[1/2] Automatic MOC and UIC for target War3Launcher
[2/2] Building CXX object CMakeFiles\War3Launcher.dir\managers\RoomManager_Players.cpp.obj
MSVC_BASELINE_OBJ_OK
```

## MinGW 编译

构建目录 `D:\War3Build-b1q\Desktop_Qt_5_15_2_MinGW_32bit_Release`。配置退出码 0，三个 `.obj` 退出码 0。与本批文件有关的行：

```
-- Configuring done (0.8s)
-- Generating done (0.5s)
MINGW_CONFIGURE_OK
[129/131] Building CXX object CMakeFiles/War3Launcher.dir/managers/RoomManager_Players_Rank.cpp.obj
[130/131] Building CXX object CMakeFiles/War3Launcher.dir/managers/RoomManager_Players.cpp.obj
[131/131] Building CXX object CMakeFiles/War3Launcher.dir/managers/RoomManager_Players_Stats.cpp.obj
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
D:/Qt/workspace/War3Analysis/patches/refactor-batch1q/Q1-launcher-roomplayers-split.diff:701: new blank line at EOF.
+
warning: 1 line adds whitespace errors.


applied_match_split=True
```

应用后的文件与拆分树逐字节相同。`split_batch1q.py` 重跑生成的 diff 与交付 diff 逐字节相同。
