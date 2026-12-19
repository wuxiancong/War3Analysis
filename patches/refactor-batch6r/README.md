# Batch 6r 交付说明（`README.md`）

- 任务：`R1` — 拆分 `War3Launcher/hooker/war3hook_overlay_widgets.cpp`（1,676 行 → 3 个 `.cpp`，不新建头文件）
- 基线：`War3Launcher main@1c151fa`
- 补丁生成环境：`git config core.autocrlf true`（与 Windows 主仓库检出一致；补丁文件为标准 LF，`crlf=0`，同时兼容 `git apply` 与 `git apply --cached`）

---

## 1. 交付文件清单

位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6r\`：

- `R1-hook-overlay-widgets-split.diff`：完整补丁（100,229 字节，SHA-256 `31A8DCCB6F695475101FBA08C7D7011E66FF56C9981AD3E8A5D8AEA4DF20140E`）
- `tools/split_batch6r.py`：2 锚点驱动拆分脚本（`std::wstring vkCodeToKeyText(WPARAM wParam)` 与 `ComboColors getComboPreset(ColorStyle style)`，不依赖硬编码行号，切口强制检查括号深度为 0 且 `#if` 栈恰好为 `[#ifndef DISABLED_DRAW]`）
- `tools/verify_batch6r.py`：5 项自动校验脚本（行多重集 + 编码换行、27 顶层定义 + 1 `lerpColor` 声明完整度、`dumpbin /symbols` 非 COMDAT 外部符号并集与 2 个 `static` 归属、逐行预处理守卫栈与配平、字符串字面量）
- `MOVE-CHECK.md`：5 项门禁校验汇总与全部 27 顶层定义 + 1 局部声明对照表
- `DESIGN.md`：拆分设计、后续样板抽象建议、`CMakeLists.txt` 变更边界与实机验证清单
- `README.md`：本文件（应用/回滚命令与实测校验日志）

---

## 2. 应用与回滚命令

在干净的 `War3Launcher main@1c151fa`（或兼容工作区）下执行：

```powershell
# 检查补丁（工作区与暂存区）
git -C D:\Qt\workspace\War3Launcher apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6r\R1-hook-overlay-widgets-split.diff
git -C D:\Qt\workspace\War3Launcher apply --cached --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6r\R1-hook-overlay-widgets-split.diff

# 应用补丁
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6r\R1-hook-overlay-widgets-split.diff
```

回滚命令（未提交前）：

```powershell
git -C D:\Qt\workspace\War3Launcher checkout -- CMakeLists.txt hooker/war3hook_overlay_widgets.cpp
Remove-Item -Force `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_overlay_widgets_input.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_overlay_widgets_choice.cpp
```

---

## 3. 干净基线 `git apply` 与脚本重放原样输出

测试环境：`git archive 1c151fa` 检出于独立临时目录，`core.autocrlf=true`：

```text
=== git apply --check ===
CHECK_EXIT=0
=== git apply --cached --check ===
CACHED_CHECK_EXIT=0
=== git apply ===
APPLY_EXIT=0
=== git apply --stat ===
 CMakeLists.txt                             |    2 
 hooker/war3hook_overlay_widgets.cpp        | 1152 ----------------------------
 hooker/war3hook_overlay_widgets_choice.cpp |  752 ++++++++++++++++++
 hooker/war3hook_overlay_widgets_input.cpp  |  410 ++++++++++
 4 files changed, 1165 insertions(+), 1151 deletions(-)
=== split_batch6r.py replay ===
[OK] Split war3hook_overlay_widgets.cpp into 3 files in C:\War3Build\b6r_replay
[OK] Exported diff (100229 bytes, crlf=0) -> C:\War3Build\b6r_replay\replay.diff
REPLAY_EXIT=0
DIFF_ORIG=100229 SHA256=31A8DCCB6F695475101FBA08C7D7011E66FF56C9981AD3E8A5D8AEA4DF20140E
DIFF_REPL=100229 SHA256=31A8DCCB6F695475101FBA08C7D7011E66FF56C9981AD3E8A5D8AEA4DF20140E
DIFF_EQUAL=True
FILE_EQ CMakeLists.txt : True
FILE_EQ hooker\war3hook_overlay_widgets.cpp : True
FILE_EQ hooker\war3hook_overlay_widgets_input.cpp : True
FILE_EQ hooker\war3hook_overlay_widgets_choice.cpp : True
ALL_4_FILES_EQUAL=True
```

---

## 4. `verify_batch6r.py` 校验摘要

```text
[Gate 1/Encoding] UTF-8 no-BOM + CRLF PASS (3 cpps)
[Gate 2] PASS (27/27 top-level defs + 1/1 lerpColor decl byte-exact)
[Gate 4] Line-level preprocessor guard stacks: 1676/1676 exact match & 3/3 balanced PASS
[Gate 1] Line multiset: baseline=1676 split=1688 (-1 old title, +13 new headers/includes/guards/blanks) PASS
[Gate 3] dumpbin External defined symbols: baseline=25 split_union=25 dup=0 missing=0 extra=0; uiHasCjk=Static@_choice, drawComboText=Static@_choice PASS
[Gate 3] PASS
[Gate 5] String literals: baseline=170 (77 unique) split=170 PASS
RESULT: PASS
```

---

## 5. 编译校验原样输出

### 5.1 MSVC 32-bit Release 全量构建（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）

构建全部目标（`War3Launcher`、`War3Hook`、`War3Load`、`War3Tester`，`-j2`），**0 error，0 新增警告**（3 个 `war3hook_overlay_widgets*.cpp` 与 `War3Hook` 全量零警告；仅 `managers/AiControlManager.cpp` 存在基线既有 2 条 `warning C4573`）：

```text
[... War3Hook 3 个 war3hook_overlay_widgets*.cpp 全部零警告编译通过 ...]
[238/238] Linking CXX executable War3Launcher.exe
MSVC_EXIT=0
```

### 5.2 MinGW 32-bit Release 全量构建 `War3Hook`（`-j2`）

使用 `D:/Qt/Tools/mingw810_32/bin/g++.exe`（GNU 8.1.0）+ `D:/Qt/5.15.2/mingw81_32`，**0 error，3 个 `war3hook_overlay_widgets*.cpp` 全部 0 警告**：

```text
[66/75] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_overlay_widgets.cpp.obj
[67/75] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_overlay_widgets_choice.cpp.obj
[68/75] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_overlay_widgets_input.cpp.obj
...
[75/75] Linking CXX shared library hook.dll
MINGW_EXIT=0
```
