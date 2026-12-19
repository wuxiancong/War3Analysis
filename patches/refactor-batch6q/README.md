# Batch 6q 交付说明（`README.md`）

- 任务：`Q1` — 拆分 `War3Launcher/hooker/war3hook_net.cpp`（2,261 行 → 3 个 `.cpp`，不新建头文件）
- 基线：`War3Launcher main@f45da94`
- 补丁生成环境：`git config core.autocrlf true`（与 Windows 主仓库检出一致；补丁文件为标准 LF，`crlf=0`，同时兼容 `git apply` 与 `git apply --cached`）

---

## 1. 交付文件清单

位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6q\`：

- `Q1-hook-net-split.diff`：完整补丁（118,128 字节，SHA-256 `5CA4756B4C355DEA500521F7034AA1C15C421D9549B1E73EBA6452053509305C`）
- `tools/split_batch6q.py`：2 锚点驱动拆分脚本（`// WSARecv Hook 实现` 横幅与 `#ifndef DISABLED_HOOK`，不依赖硬编码行号，切口强制检查 `#if` 与 `{}` / `()` 深度为 0）
- `tools/verify_batch6q.py`：5 项自动校验脚本（行多重集 + 编码换行、8 段横幅 + 38 顶层定义含 MSVC/GNUC 双分支完整度、`dumpbin /symbols` 非 COMDAT 外部符号并集、逐行预处理守卫栈、字符串字面量）
- `MOVE-CHECK.md`：5 项门禁校验汇总、8 段横幅对照表与全部 38 个顶层定义对照表
- `DESIGN.md`：拆分设计、8 段样板去重可行性建议、`CMakeLists.txt` 变更边界与实机验证清单
- `README.md`：本文件（应用/回滚命令与实测校验日志）

---

## 2. 应用与回滚命令

在干净的 `War3Launcher main@f45da94`（或兼容工作区）下执行：

```powershell
# 检查补丁（工作区与暂存区）
git -C D:\Qt\workspace\War3Launcher apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6q\Q1-hook-net-split.diff
git -C D:\Qt\workspace\War3Launcher apply --cached --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6q\Q1-hook-net-split.diff

# 应用补丁
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6q\Q1-hook-net-split.diff
```

回滚命令（未提交前）：

```powershell
git -C D:\Qt\workspace\War3Launcher checkout -- CMakeLists.txt hooker/war3hook_net.cpp
Remove-Item -Force `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_net_recv.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_net_poll.cpp
```

---

## 3. 干净基线 `git apply` 与脚本重放原样输出

测试环境：`git archive f45da94` 检出于独立临时目录，`core.autocrlf=true`：

```text
=== git apply --check ===
CHECK_EXIT=0
=== git apply --cached --check ===
CACHED_CHECK_EXIT=0
=== git apply ===
D:/Qt/workspace/War3Analysis/patches/refactor-batch6q/Q1-hook-net-split.diff:2691: trailing whitespace.
    
D:/Qt/workspace/War3Analysis/patches/refactor-batch6q/Q1-hook-net-split.diff:2201: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch6q/Q1-hook-net-split.diff:2827: new blank line at EOF.
+
warning: 3 lines add whitespace errors.
APPLY_EXIT=0
=== git apply --stat ===
 CMakeLists.txt               |    2 
 hooker/war3hook_net.cpp      | 1391 ------------------------------------------
 hooker/war3hook_net_poll.cpp |  779 ++++++++++++++++++++++++
 hooker/war3hook_net_recv.cpp |  620 +++++++++++++++++++
 4 files changed, 1402 insertions(+), 1390 deletions(-)
=== split_batch6q.py replay ===
[OK] Split war3hook_net.cpp into 3 files in C:\War3Build\b6q_replay
[OK] Exported diff (118128 bytes, crlf=0) -> C:\War3Build\b6q_replay\replay.diff
REPLAY_EXIT=0
DIFF_ORIG=118128 SHA256=5CA4756B4C355DEA500521F7034AA1C15C421D9549B1E73EBA6452053509305C
DIFF_REPL=118128 SHA256=5CA4756B4C355DEA500521F7034AA1C15C421D9549B1E73EBA6452053509305C
DIFF_EQUAL=True
FILE_EQ CMakeLists.txt : True
FILE_EQ hooker\war3hook_net.cpp : True
FILE_EQ hooker\war3hook_net_recv.cpp : True
FILE_EQ hooker\war3hook_net_poll.cpp : True
ALL_4_FILES_EQUAL=True
```

> 说明：3 条 whitespace 提示均为原文件切口前分隔空行、原文件末尾空行及原样搬移的一行缩进空白，零字符修改。

---

## 4. `verify_batch6q.py` 校验摘要

```text
[Gate 1/Encoding] UTF-8 no-BOM + CRLF PASS (3 cpps)
[Gate 2] PASS (8/8 banners + 38/38 defs [func=24, naked_msvc=7, naked_gnuc=7] byte-exact)
[Gate 4] Line-level preprocessor guard stacks: 2261/2261 exact match PASS
[Gate 1] Line multiset: baseline=2261 split=2271 (-1 old title, +11 new headers/includes/blanks) PASS
[Gate 3] dumpbin External defined symbols: baseline=23 split_union=23 dup=0 missing=0 extra=0
[Gate 3] PASS
[Gate 5] String literals: baseline=433 (228 unique) split=433 PASS
RESULT: PASS
```

---

## 5. 编译校验原样输出

### 5.1 MSVC 32-bit Release 全量构建（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）

构建全部目标（`War3Launcher`、`War3Hook`、`War3Load`、`War3Tester`，`-j2`），**0 error，0 新增警告**（3 个 `war3hook_net*.cpp` 与 `War3Hook` 全量零警告；仅 `managers/AiControlManager.cpp` 存在基线既有 2 条 `warning C4573`）：

```text
[41/234] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_net.cpp.obj
[42/234] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_net_poll.cpp.obj
[43/234] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_net_recv.cpp.obj
...
[234/234] Linking CXX executable War3Launcher.exe
MSVC_EXIT=0
```

### 5.2 MinGW 32-bit Release 全量构建 `War3Hook`（`-j2`，走 `__GNUC__` 内联汇编分支）

使用 `D:/Qt/Tools/mingw810_32/bin/g++.exe`（GNU 8.1.0）+ `D:/Qt/5.15.2/mingw81_32`，**0 error，3 个 `war3hook_net*.cpp` 全部 0 警告**：

```text
[37/73] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_net_poll.cpp.obj
[38/73] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_net.cpp.obj
[40/73] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_net_recv.cpp.obj
...
[73/73] Linking CXX shared library hook.dll
MINGW_EXIT=0
```
