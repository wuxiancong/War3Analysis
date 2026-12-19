# Batch 6n 交付说明（`README.md`）

- 任务：`N1` — 拆分 `War3Launcher/hooker/war3hook_overlay.cpp`（3,528 行 → 6 个 `.cpp`，不新建头文件）
- 基线：`War3Launcher main@b06a5dc`
- 补丁生成环境：`git config core.autocrlf true`（与 Windows 主仓库检出一致；补丁文件为标准 LF，`crlf=0`，同时兼容 `git apply` 与 `git apply --cached`）

---

## 1. 交付文件清单

位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6n\`：

- `N1-hook-overlay-split.diff`：完整补丁（232,921 字节，SHA-256 `DEE7CCF90254F7A7434C4CEBAC04B98B78A95F11BE7174495004F991359900C3`）
- `tools/split_batch6n.py`：9 锚点驱动拆分脚本（不依赖硬编码行号，切口强制检查 `DISABLED_DRAW` 外 `#if` 与 `{}` / `()` 深度为 0，含防撞名检查）
- `tools/verify_batch6n.py`：5 项自动校验脚本（行多重集 + 编码换行、89 真实实现 + 13 `DISABLED_DRAW` 空桩完整度、`dumpbin /symbols` 非 COMDAT 外部符号并集、逐行预处理守卫栈、字符串字面量）
- `MOVE-CHECK.md`：5 项门禁校验汇总与全部 102 个函数起止行对照表
- `DESIGN.md`：拆分设计、`DISABLED_DRAW` 守卫与 `CMakeLists.txt` 变更边界、实机验证清单
- `README.md`：本文件（应用/回滚命令与实测校验日志）

---

## 2. 应用与回滚命令

在干净的 `War3Launcher main@b06a5dc`（或兼容工作区）下执行：

```powershell
# 检查补丁（工作区与暂存区）
git -C D:\Qt\workspace\War3Launcher apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6n\N1-hook-overlay-split.diff
git -C D:\Qt\workspace\War3Launcher apply --cached --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6n\N1-hook-overlay-split.diff

# 应用补丁
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6n\N1-hook-overlay-split.diff
```

回滚命令（未提交前）：

```powershell
git -C D:\Qt\workspace\War3Launcher checkout -- CMakeLists.txt hooker/war3hook_overlay.cpp
Remove-Item -Force `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_overlay_ogl.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_overlay_draw.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_overlay_texture.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_overlay_export.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_overlay_scan.cpp
```

---

## 3. 干净基线 `git apply` 与脚本重放原样输出

测试环境：`git archive b06a5dc` 检出于独立临时目录，`core.autocrlf=true`：

```text
=== git apply --check ===
CHECK_EXIT=0
=== git apply --cached --check ===
CACHED_CHECK_EXIT=0
=== git apply ===
D:/Qt/workspace/War3Analysis/patches/refactor-batch6n/N1-hook-overlay-split.diff:4183: trailing whitespace.
    
warning: 1 line adds whitespace errors.
APPLY_EXIT=0
=== git apply --stat ===
 CMakeLists.txt                      |    5 
 hooker/war3hook_overlay.cpp         | 2861 ++---------------------------------
 hooker/war3hook_overlay_draw.cpp    |  450 ++++++
 hooker/war3hook_overlay_export.cpp  |  405 +++++
 hooker/war3hook_overlay_ogl.cpp     |  439 +++++
 hooker/war3hook_overlay_scan.cpp    |  941 ++++++++++++
 hooker/war3hook_overlay_texture.cpp |  394 +++++
 7 files changed, 2765 insertions(+), 2730 deletions(-)
=== split_batch6n.py replay ===
[OK] Split war3hook_overlay.cpp into 6 files in C:\War3Build\b6n_replay
[OK] Exported diff (232921 bytes, crlf=0) -> C:\War3Build\b6n_replay\replay.diff
REPLAY_EXIT=0
DIFF_ORIG=232921 SHA256=DEE7CCF90254F7A7434C4CEBAC04B98B78A95F11BE7174495004F991359900C3
DIFF_REPL=232921 SHA256=DEE7CCF90254F7A7434C4CEBAC04B98B78A95F11BE7174495004F991359900C3
DIFF_EQUAL=True
FILE_EQ CMakeLists.txt : True
FILE_EQ hooker\war3hook_overlay.cpp : True
FILE_EQ hooker\war3hook_overlay_ogl.cpp : True
FILE_EQ hooker\war3hook_overlay_draw.cpp : True
FILE_EQ hooker\war3hook_overlay_texture.cpp : True
FILE_EQ hooker\war3hook_overlay_export.cpp : True
FILE_EQ hooker\war3hook_overlay_scan.cpp : True
ALL_7_FILES_EQUAL=True
```

> 说明：1 行 `trailing whitespace` 为基线 `war3hook_overlay.cpp` 原样搬移内容，未改动任何源行字符。

---

## 4. `verify_batch6n.py` 校验摘要

```text
[Gate 1/Encoding] UTF-8 no-BOM + CRLF PASS (6 cpps)
[Gate 2] PASS (89 real funcs + 13 DISABLED_DRAW stubs = 102 total, all byte-exact)
[Gate 4] Line-level preprocessor guard stacks: 3528/3528 exact match PASS
[Gate 1] Line multiset: baseline=3528 split=3558 (-1 old title, +31 new headers/includes/guards/blanks) PASS
[Gate 3] dumpbin External defined symbols: baseline=71 split_union=71 dup=0 missing=0 extra=0
[Gate 3] PASS
[Gate 5] String literals: baseline=279 (228 unique) split=279 PASS
RESULT: PASS
```

---

## 5. 编译校验原样输出

### 5.1 MSVC 32-bit Release 全量构建（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）

构建全部目标（`War3Launcher`、`War3Hook`、`War3Load`、`War3Tester`，`-j2`），**0 error，0 新增警告**（6 个 `war3hook_overlay*.cpp` 与 `War3Hook` 全量零警告；仅 `managers/AiControlManager.cpp` 存在基线既有 2 条 `warning C4573`）：

```text
[... War3Hook 6 个 war3hook_overlay*.cpp 全部零警告编译通过 ...]
[220/220] Linking CXX executable War3Launcher.exe
MSVC_EXIT=0
```

### 5.2 定义 `DISABLED_DRAW` 单编 6 个文件（MSVC x86）

加 `-DDISABLED_DRAW` 使用与 `War3Hook` 一致的 MSVC 编译选项单编 6 个 `.cpp`（5 个新文件完全被守卫为空、仅保留文件编译 13 个空桩），**0 error，0 warning**：

```text
war3hook_overlay.cpp
war3hook_overlay_ogl.cpp
war3hook_overlay_draw.cpp
war3hook_overlay_texture.cpp
Generating Code...
Compiling...
war3hook_overlay_export.cpp
war3hook_overlay_scan.cpp
Generating Code...
NODRAW_EXIT=0
```

### 5.3 MinGW 32-bit Release 全量构建 `War3Hook`（`-j2`）

使用 `D:/Qt/Tools/mingw810_32/bin/g++.exe`（GNU 8.1.0）+ `D:/Qt/5.15.2/mingw81_32`，**0 error，6 个 `war3hook_overlay*.cpp` 全部 0 警告**：

```text
[54/66] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_overlay_draw.cpp.obj
[55/66] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_overlay_ogl.cpp.obj
[56/66] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_overlay_export.cpp.obj
[57/66] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_overlay_scan.cpp.obj
[58/66] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_overlay_texture.cpp.obj
...
[66/66] Linking CXX shared library hook.dll
MINGW_EXIT=0
```
