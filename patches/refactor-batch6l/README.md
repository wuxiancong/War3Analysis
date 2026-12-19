# Batch 6l 交付说明（`README.md`）

- 任务：`L1` — 拆分 `War3Launcher/hooker/war3hook_proto_w3gs.cpp`（2,118 行 → 3 个 `.cpp` + `hooker/war3hook_internal_w3gs.h`）
- 基线：`War3Launcher main@2b5bc73`
- 补丁生成环境：`git config core.autocrlf true`（与 Windows 主仓库检出一致；补丁文件为标准 LF，`crlf=0`，同时兼容 `git apply` 与 `git apply --cached`）

---

## 1. 交付文件清单

位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6l\`：

- `L1-hook-proto-w3gs-split.diff`：完整补丁（128,910 字节，SHA-256 `B96A844F12584FFF9C8D8ACE71020499A22EDF3CC8232B8038BC91EFFB60BE0D`）
- `tools/split_batch6l.py`：锚点驱动拆分脚本（不依赖硬编码行号，自动从函数定义生成 `war3hook_internal_w3gs.h` 的 51 条声明）
- `tools/verify_batch6l.py`：6 项自动校验脚本（行多重集、62 函数 + 分派器 71 `case` 完整度、`dumpbin /symbols` 外部与 `UNDEF` 符号、预处理守卫栈、字符串字面量、UTF-8 无 BOM + CRLF）
- `MOVE-CHECK.md`：6 项门禁校验汇总与 63 个函数起止行对照表
- `DESIGN.md`：拆分设计、符号与 `CMakeLists.txt` 变更边界、实机验证清单
- `README.md`：本文件（应用/回滚命令与实测校验日志）

---

## 2. 应用与回滚命令

在干净的 `War3Launcher main@2b5bc73`（或兼容工作区）下执行：

```powershell
# 检查补丁（工作区与暂存区）
git -C D:\Qt\workspace\War3Launcher apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6l\L1-hook-proto-w3gs-split.diff
git -C D:\Qt\workspace\War3Launcher apply --cached --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6l\L1-hook-proto-w3gs-split.diff

# 应用补丁
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6l\L1-hook-proto-w3gs-split.diff
```

回滚命令（未提交前）：

```powershell
git -C D:\Qt\workspace\War3Launcher checkout -- CMakeLists.txt hooker/war3hook_proto_w3gs.cpp
Remove-Item -Force `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_internal_w3gs.h, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_proto_w3gs_game.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_proto_w3gs_net.cpp
```

---

## 3. 干净基线 `git apply` 与脚本重放原样输出

测试环境：`git archive 2b5bc73` 检出于独立临时目录，`core.autocrlf=true`：

```text
=== git apply --check ===
CHECK_EXIT=0
=== git apply --cached --check ===
CACHED_CHECK_EXIT=0
=== git apply ===
APPLY_EXIT=0
=== git apply --stat ===
 CMakeLists.txt                      |    3 
 hooker/war3hook_internal_w3gs.h     |   63 +
 hooker/war3hook_proto_w3gs.cpp      | 1531 -----------------------------------
 hooker/war3hook_proto_w3gs_game.cpp |  813 +++++++++++++++++++
 hooker/war3hook_proto_w3gs_net.cpp  |  729 +++++++++++++++++
 5 files changed, 1610 insertions(+), 1529 deletions(-)
=== split_batch6l.py replay ===
[OK] Split war3hook_proto_w3gs.cpp into 3 files + hooker/war3hook_internal_w3gs.h (51 decls) in C:\War3Build\b6l_replay
[OK] Exported diff (128910 bytes, crlf=0) -> C:\War3Build\b6l_replay\replay.diff
REPLAY_EXIT=0
DIFF_ORIG=128910 SHA256=B96A844F12584FFF9C8D8ACE71020499A22EDF3CC8232B8038BC91EFFB60BE0D
DIFF_REPL=128910 SHA256=B96A844F12584FFF9C8D8ACE71020499A22EDF3CC8232B8038BC91EFFB60BE0D
DIFF_EQUAL=True
FILE_EQ CMakeLists.txt : True
FILE_EQ hooker\war3hook_internal_w3gs.h : True
FILE_EQ hooker\war3hook_proto_w3gs.cpp : True
FILE_EQ hooker\war3hook_proto_w3gs_game.cpp : True
FILE_EQ hooker\war3hook_proto_w3gs_net.cpp : True
ALL_5_FILES_EQUAL=True
```

---

## 4. `verify_batch6l.py` 校验摘要

```text
[Gate 6] UTF-8 no-BOM + CRLF PASS (3 cpps + 1 header)
[Gate 2] PASS (62 logW3GS_* + 1 dispatcher; moved=51 [game=26, net=25], kept=11; 71 cases / 62 calls resolved)
[Gate 4] Preprocessor guard stacks: 63/63 exact match (all under ENABLED_LOG) PASS
[Gate 1] Non-empty lines (cpps): baseline=1841 split=1854
         Removed: 52 (1 title + 51 static defs)
         Extra:   65 (headers/includes/guards + 51 non-static defs)
[Gate 1] PASS
[Gate 3] dumpbin External symbols (ENABLED_LOG): baseline=39 split=90 missing=0 extra=51 (game=26/26, net=25/25, core_UNDEF=51/51)
[Gate 3] PASS
[Gate 5] String literals: baseline=295 (214 unique) split=295 PASS
RESULT: PASS
```

---

## 5. 编译校验原样输出

### 5.1 MSVC 32-bit Release 全量构建（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）

构建全部目标（`War3Launcher`、`War3Hook`、`War3Load`、`War3Tester`，`-j2`），**0 error，0 新增警告**（仅 `managers/AiControlManager.cpp` 存在基线既有 2 条 `warning C4573`，3 个 W3GS `.cpp` 与 `War3Hook` 全量零警告）：

```text
[40/204] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_proto_w3gs.cpp.obj
[41/204] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_proto_w3gs_game.cpp.obj
[42/204] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_proto_w3gs_net.cpp.obj
...
[79/204] Linking CXX shared library hook.dll
...
[124/124] Linking CXX executable War3Launcher.exe
MSVC_EXIT=0
```

### 5.2 禁用 `ENABLED_LOG` 单编 3 个文件（MSVC x86）

临时注释临时构建目录 `hooker/war3hook.h:4` 的 `#define ENABLED_LOG`，使用与 `War3Hook` 完全一致的 MSVC 编译选项单编 3 个 `.cpp`（全文件被 `#ifdef ENABLED_LOG` 守卫掉），**0 error，0 warning**：

```text
war3hook_proto_w3gs.cpp
war3hook_proto_w3gs_game.cpp
war3hook_proto_w3gs_net.cpp
Generating Code...
NOLOG_EXIT=0
```

### 5.3 MinGW 32-bit Release 全量构建 `War3Hook`（`-j2`）

使用 `D:/Qt/Tools/mingw810_32/bin/g++.exe`（GNU 8.1.0）+ `D:/Qt/5.15.2/mingw81_32`，**0 error，3 个 W3GS `.cpp` 0 警告**：

```text
[36/57] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_proto_w3gs.cpp.obj
[37/57] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_proto_w3gs_game.cpp.obj
[38/57] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_proto_w3gs_net.cpp.obj
...
[57/57] Linking CXX shared library hook.dll
MINGW_EXIT=0
```
