# Batch 6m 交付说明（`README.md`）

- 任务：`M1` — 拆分 `War3Launcher/hooker/war3hook_offsets.cpp`（6,037 行 → 5 个 `.cpp`，不新建头文件）
- 基线：`War3Launcher main@d904e68`
- 补丁生成环境：`git config core.autocrlf true`（与 Windows 主仓库检出一致；补丁文件为标准 LF，`crlf=0`，同时兼容 `git apply` 与 `git apply --cached`）

---

## 1. 交付文件清单

位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6m\`：

- `M1-hook-offsets-split.diff`：完整补丁（445,088 字节，SHA-256 `255C75AE6B4030ED133D76025380384FDD96A8116B97DB5AA31C7D56825179C2`）
- `tools/split_batch6m.py`：锚点驱动拆分脚本（不依赖硬编码行号，切口强制检查 `#if` 与 `{}` / `()` 深度均为 0）
- `tools/verify_batch6m.py`：7 项自动校验脚本（行多重集 + 编码换行、5 段完整度、1,438 个命名空间 `g_*` 定义、`dumpbin /symbols` 非 COMDAT 外部符号并集、逐行预处理守卫栈、字符串字面量、SIOF 初始化顺序 (a)/(b)）
- `MOVE-CHECK.md`：7 项门禁校验汇总、5 段对照表与 SIOF 详细核验结果
- `DESIGN.md`：拆分设计、初始化顺序安全性分析、`CMakeLists.txt` 变更边界与实机验证清单
- `README.md`：本文件（应用/回滚命令与实测校验日志）

---

## 2. 应用与回滚命令

在干净的 `War3Launcher main@d904e68`（或兼容工作区）下执行：

```powershell
# 检查补丁（工作区与暂存区）
git -C D:\Qt\workspace\War3Launcher apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6m\M1-hook-offsets-split.diff
git -C D:\Qt\workspace\War3Launcher apply --cached --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6m\M1-hook-offsets-split.diff

# 应用补丁
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6m\M1-hook-offsets-split.diff
```

回滚命令（未提交前）：

```powershell
git -C D:\Qt\workspace\War3Launcher checkout -- CMakeLists.txt hooker/war3hook_offsets.cpp
Remove-Item -Force `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_offsets_ui.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_offsets_game.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_offsets_net.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_offsets_dump.cpp
```

---

## 3. 干净基线 `git apply` 与脚本重放原样输出

测试环境：`git archive d904e68` 检出于独立临时目录，`core.autocrlf=true`：

```text
=== git apply --check ===
CHECK_EXIT=0
=== git apply --cached --check ===
CACHED_CHECK_EXIT=0
=== git apply ===
D:/Qt/workspace/War3Analysis/patches/refactor-batch6m/M1-hook-offsets-split.diff:6603: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch6m/M1-hook-offsets-split.diff:7435: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch6m/M1-hook-offsets-split.diff:8789: new blank line at EOF.
+
warning: 3 lines add whitespace errors.
APPLY_EXIT=0
=== git apply --stat ===
 CMakeLists.txt                   |    4 
 hooker/war3hook_offsets.cpp      | 4362 --------------------------------------
 hooker/war3hook_offsets_dump.cpp |  791 +++++++
 hooker/war3hook_offsets_game.cpp | 1411 ++++++++++++
 hooker/war3hook_offsets_net.cpp  |  826 +++++++
 hooker/war3hook_offsets_ui.cpp   | 1348 ++++++++++++
 6 files changed, 4381 insertions(+), 4361 deletions(-)
=== split_batch6m.py replay ===
[OK] Split war3hook_offsets.cpp into 5 files in C:\War3Build\b6m_replay
[OK] Exported diff (445088 bytes, crlf=0) -> C:\War3Build\b6m_replay\replay.diff
REPLAY_EXIT=0
DIFF_ORIG=445088 SHA256=255C75AE6B4030ED133D76025380384FDD96A8116B97DB5AA31C7D56825179C2
DIFF_REPL=445088 SHA256=255C75AE6B4030ED133D76025380384FDD96A8116B97DB5AA31C7D56825179C2
DIFF_EQUAL=True
FILE_EQ CMakeLists.txt : True
FILE_EQ hooker\war3hook_offsets.cpp : True
FILE_EQ hooker\war3hook_offsets_ui.cpp : True
FILE_EQ hooker\war3hook_offsets_game.cpp : True
FILE_EQ hooker\war3hook_offsets_net.cpp : True
FILE_EQ hooker\war3hook_offsets_dump.cpp : True
ALL_6_FILES_EQUAL=True
```

> 说明：上述 3 条 `new blank line at EOF` 提示是因为遵循任务书规则 1「切口处的空行归前一段」，原文件切口前的分隔空行（基线 L3021、L4428、L5250）原样保留在 `_ui`、`_game`、`_net` 末尾以保证全行多重集零丢行。

---

## 4. `verify_batch6m.py` 校验摘要

```text
[Gate 1/Encoding] UTF-8 no-BOM + CRLF PASS (5 cpps)
[Gate 2] Segments (5):
  core   -> war3hook_offsets.cpp         L   1..1677 (base L   1..1677, 1677 lines)
  ui     -> war3hook_offsets_ui.cpp      L   5..1348 (base L1678..3021, 1344 lines)
  game   -> war3hook_offsets_game.cpp    L   5..1411 (base L3022..4428, 1407 lines)
  net    -> war3hook_offsets_net.cpp     L   5.. 826 (base L4429..5250, 822 lines)
  dump   -> war3hook_offsets_dump.cpp    L   5.. 791 (base L5251..6037, 787 lines)
[Gate 2] PASS (5/5 contiguous segments byte-exact)
[Gate 5] Preprocessor guard stacks: 6037/6037 lines exact match PASS
[Gate 1] Line multiset: baseline=6037 split=6053 (-1 old title, +17 new headers/includes/blanks) PASS
[Gate 3] Namespace-scope g_* definitions: total=1438 (unique_names=1433; war3hook_offsets.cpp=1173, war3hook_offsets_ui.cpp=117, war3hook_offsets_game.cpp=93, war3hook_offsets_net.cpp=55, war3hook_offsets_dump.cpp=0) PASS
[Gate 4] dumpbin External defined symbols (ENABLE_TEST_HOOKS): baseline=1243 split_union=1243 dup=0 missing=0 extra=0
[Gate 4] PASS
[Gate 6] String literals: baseline=1600 (1053 unique) split=1600 PASS
[Gate 7] Init-order check: (a) moved_globals=263 cross_g_refs=0; (b) other_hooker_ns_refs=0 PASS
RESULT: PASS
```

---

## 5. 编译校验原样输出

### 5.1 MSVC 32-bit Release 全量构建（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）

构建全部目标（`War3Launcher`、`War3Hook`、`War3Load`、`War3Tester`，`-j2`），**0 error，0 新增警告**（5 个 `war3hook_offsets*.cpp` 与 `War3Hook` 全量零警告；仅 `managers/AiControlManager.cpp` 存在基线既有 2 条 `warning C4573`）：

```text
[11/211] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_offsets.cpp.obj
[12/211] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_offsets_dump.cpp.obj
[13/211] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_offsets_game.cpp.obj
[14/211] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_offsets_net.cpp.obj
[15/211] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_offsets_ui.cpp.obj
...
[211/211] Linking CXX executable War3Launcher.exe
MSVC_EXIT=0
```

### 5.2 不定义 `ENABLE_TEST_HOOKS` 单编 5 个文件（MSVC x86）

移除 `-DENABLE_TEST_HOOKS` 使用与 `War3Hook` 一致的 MSVC 编译选项单编 5 个 `.cpp`（`war3hook_offsets_dump.cpp` 整块被守卫掉），**0 error，0 warning**：

```text
war3hook_offsets.cpp
war3hook_offsets_ui.cpp
war3hook_offsets_game.cpp
war3hook_offsets_net.cpp
war3hook_offsets_dump.cpp
Generating Code...
NOTEST_EXIT=0
```

### 5.3 MinGW 32-bit Release 全量构建 `War3Hook`（`-j2`）

使用 `D:/Qt/Tools/mingw810_32/bin/g++.exe`（GNU 8.1.0）+ `D:/Qt/5.15.2/mingw81_32`，**0 error，0 新增警告**（`war3hook_offsets_dump.cpp:56` 的 `addSignStr` 警告系基线原 `war3hook_offsets.cpp:5302` 既有警告，其余 4 个文件 0 警告）：

```text
[6/61] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_offsets.cpp.obj
[8/61] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_offsets_dump.cpp.obj
C:/War3Build/b6m/hooker/war3hook_offsets_dump.cpp: In function 'void dumpAllOffsetsForTest()':
C:/War3Build/b6m/hooker/war3hook_offsets_dump.cpp:56:10: warning: variable 'addSignStr' set but not used [-Wunused-but-set-variable]
[9/61] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_offsets_net.cpp.obj
[10/61] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_offsets_game.cpp.obj
[11/61] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_offsets_ui.cpp.obj
...
[61/61] Linking CXX shared library hook.dll
MINGW_EXIT=0
```
