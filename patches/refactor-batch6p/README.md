# Batch 6p 交付说明（`README.md`）

- 任务：`P1` — 拆分 `War3Launcher/hooker/war3hook_lobby_list.cpp`（2,121 行 → 3 个 `.cpp`，不新建头文件）
- 基线：`War3Launcher main@1a15247`
- 补丁生成环境：`git config core.autocrlf true`（与 Windows 主仓库检出一致；补丁文件为标准 LF，`crlf=0`，同时兼容 `git apply` 与 `git apply --cached`）

---

## 1. 交付文件清单

位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6p\`：

- `P1-hook-lobby-list-split.diff`：完整补丁（113,438 字节，SHA-256 `E4CF7B7333538178298E0B6BC016C1E7300A232E1BC8E9F8989CBBA1BBF6250F`）
- `tools/split_batch6p.py`：2 锚点驱动拆分脚本（`// GameCustomGameJoinMyRoom Hook 实现` 横幅与 `#ifndef DISABLED_HOOK`，不依赖硬编码行号，切口强制检查 `#if` 与 `{}` / `()` 深度为 0）
- `tools/verify_batch6p.py`：5 项自动校验脚本（行多重集 + 编码换行、11 段横幅 + 56 顶层定义完整度、`dumpbin /symbols` 非 COMDAT 外部符号并集与 10 个 `kHookDesc_*` 归属、逐行预处理守卫栈、字符串字面量）
- `MOVE-CHECK.md`：5 项门禁校验汇总、11 段横幅对照表与全部 56 个顶层定义对照表
- `DESIGN.md`：拆分设计、11 段样板去重可行性建议、`CMakeLists.txt` 变更边界与实机验证清单
- `README.md`：本文件（应用/回滚命令与实测校验日志）

---

## 2. 应用与回滚命令

在干净的 `War3Launcher main@1a15247`（或兼容工作区）下执行：

```powershell
# 检查补丁（工作区与暂存区）
git -C D:\Qt\workspace\War3Launcher apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6p\P1-hook-lobby-list-split.diff
git -C D:\Qt\workspace\War3Launcher apply --cached --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6p\P1-hook-lobby-list-split.diff

# 应用补丁
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6p\P1-hook-lobby-list-split.diff
```

回滚命令（未提交前）：

```powershell
git -C D:\Qt\workspace\War3Launcher checkout -- CMakeLists.txt hooker/war3hook_lobby_list.cpp
Remove-Item -Force `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_lobby_list_rooms.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_lobby_list_host.cpp
```

---

## 3. 干净基线 `git apply` 与脚本重放原样输出

测试环境：`git archive 1a15247` 检出于独立临时目录，`core.autocrlf=true`：

```text
=== git apply --check ===
CHECK_EXIT=0
=== git apply --cached --check ===
CACHED_CHECK_EXIT=0
=== git apply ===
D:/Qt/workspace/War3Analysis/patches/refactor-batch6p/P1-hook-lobby-list-split.diff:3117: new blank line at EOF.
+
warning: 1 line adds whitespace errors.
APPLY_EXIT=0
=== git apply --stat ===
 CMakeLists.txt                       |    2 
 hooker/war3hook_lobby_list.cpp       | 1536 ----------------------------------
 hooker/war3hook_lobby_list_host.cpp  |  751 +++++++++++++++++
 hooker/war3hook_lobby_list_rooms.cpp |  793 ++++++++++++++++++
 4 files changed, 1547 insertions(+), 1535 deletions(-)
=== split_batch6p.py replay ===
[OK] Split war3hook_lobby_list.cpp into 3 files in C:\War3Build\b6p_replay
[OK] Exported diff (113438 bytes, crlf=0) -> C:\War3Build\b6p_replay\replay.diff
REPLAY_EXIT=0
DIFF_ORIG=113438 SHA256=E4CF7B7333538178298E0B6BC016C1E7300A232E1BC8E9F8989CBBA1BBF6250F
DIFF_REPL=113438 SHA256=E4CF7B7333538178298E0B6BC016C1E7300A232E1BC8E9F8989CBBA1BBF6250F
DIFF_EQUAL=True
FILE_EQ CMakeLists.txt : True
FILE_EQ hooker\war3hook_lobby_list.cpp : True
FILE_EQ hooker\war3hook_lobby_list_rooms.cpp : True
FILE_EQ hooker\war3hook_lobby_list_host.cpp : True
ALL_4_FILES_EQUAL=True
```

> 说明：1 条 `new blank line at EOF` 提示是因为遵循规则 1「切口处的空行归前一段」，切口 L1375 的分隔空行保留在 `_rooms.cpp` 末尾。

---

## 4. `verify_batch6p.py` 校验摘要

```text
[Gate 1/Encoding] UTF-8 no-BOM + CRLF PASS (3 cpps)
[Gate 2] PASS (11/11 banners + 56/56 defs [46 funcs + 10 static kHookDesc_*] byte-exact)
[Gate 4] Line-level preprocessor guard stacks: 2121/2121 exact match PASS
[Gate 1] Line multiset: baseline=2121 split=2131 (-1 old title, +11 new headers/includes/blanks) PASS
[Gate 3] dumpbin External defined symbols: baseline=33 split_union=33 dup=0 missing=0 extra=0; static kHookDesc_* active=8 exclusive to owner obj, guarded_out=2 PASS
[Gate 3] PASS
[Gate 5] String literals: baseline=487 (248 unique) split=487 PASS
RESULT: PASS
```

---

## 5. 编译校验原样输出

### 5.1 MSVC 32-bit Release 全量构建（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）

构建全部目标（`War3Launcher`、`War3Hook`、`War3Load`、`War3Tester`，`-j2`），**0 error，0 新增警告**（3 个 `war3hook_lobby_list*.cpp` 与 `War3Hook` 全量零警告；仅 `managers/AiControlManager.cpp` 存在基线既有 2 条 `warning C4573`）：

```text
[34/230] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_lobby_list.cpp.obj
[35/230] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_lobby_list_host.cpp.obj
[36/230] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_lobby_list_rooms.cpp.obj
...
[230/230] Linking CXX executable War3Launcher.exe
MSVC_EXIT=0
```

### 5.2 MinGW 32-bit Release 全量构建 `War3Hook`（`-j2`，走 `__GNUC__` 内联汇编分支）

使用 `D:/Qt/Tools/mingw810_32/bin/g++.exe`（GNU 8.1.0）+ `D:/Qt/5.15.2/mingw81_32`，**0 error，3 个 `war3hook_lobby_list*.cpp` 全部 0 警告**：

```text
[30/71] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_lobby_list.cpp.obj
[31/71] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_lobby_list_host.cpp.obj
[32/71] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_lobby_list_rooms.cpp.obj
...
[71/71] Linking CXX shared library hook.dll
MINGW_EXIT=0
```
