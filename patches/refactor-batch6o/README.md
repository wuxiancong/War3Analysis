# Batch 6o 交付说明（`README.md`）

- 任务：`O1` — 拆分 `War3Launcher/hooker/war3hook_ui_bnet.cpp`（2,269 行 → 4 个 `.cpp`，不新建头文件）
- 基线：`War3Launcher main@4c7e4bd`
- 补丁生成环境：`git config core.autocrlf true`（与 Windows 主仓库检出一致；补丁文件为标准 LF，`crlf=0`，同时兼容 `git apply` 与 `git apply --cached`）

---

## 1. 交付文件清单

位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6o\`：

- `O1-hook-ui-bnet-split.diff`：完整补丁（169,172 字节，SHA-256 `62BC780E0061BB53DE4681C4C35CF01A9C4B73EBC58732D087AC746383F9391C`）
- `tools/split_batch6o.py`：3 横幅锚点驱动拆分脚本（不依赖硬编码行号，切口强制检查 `#if` 与 `{}` / `()` 深度为 0，含撞名检查）
- `tools/verify_batch6o.py`：5 项自动校验脚本（行多重集 + 编码换行、11 段横幅 + 55 顶层定义完整度、`dumpbin /symbols` 非 COMDAT 外部符号并集与 2 个 `static` 归属、逐行预处理守卫栈、字符串字面量）
- `MOVE-CHECK.md`：5 项门禁校验汇总、11 段横幅对照表与全部 55 个顶层定义对照表
- `DESIGN.md`：拆分设计、11 段重复样板去重可行性建议、`CMakeLists.txt` 变更边界与实机验证清单
- `README.md`：本文件（应用/回滚命令与实测校验日志）

---

## 2. 应用与回滚命令

在干净的 `War3Launcher main@4c7e4bd`（或兼容工作区）下执行：

```powershell
# 检查补丁（工作区与暂存区）
git -C D:\Qt\workspace\War3Launcher apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6o\O1-hook-ui-bnet-split.diff
git -C D:\Qt\workspace\War3Launcher apply --cached --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6o\O1-hook-ui-bnet-split.diff

# 应用补丁
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6o\O1-hook-ui-bnet-split.diff
```

回滚命令（未提交前）：

```powershell
git -C D:\Qt\workspace\War3Launcher checkout -- CMakeLists.txt hooker/war3hook_ui_bnet.cpp
Remove-Item -Force `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_ui_bnet_login.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_ui_bnet_chat.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_ui_bnet_room.cpp
```

---

## 3. 干净基线 `git apply` 与脚本重放原样输出

测试环境：`git archive 4c7e4bd` 检出于独立临时目录，`core.autocrlf=true`：

```text
=== git apply --check ===
CHECK_EXIT=0
=== git apply --cached --check ===
CACHED_CHECK_EXIT=0
=== git apply ===
D:/Qt/workspace/War3Analysis/patches/refactor-batch6o/O1-hook-ui-bnet-split.diff:2382: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch6o/O1-hook-ui-bnet-split.diff:2856: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch6o/O1-hook-ui-bnet-split.diff:3361: new blank line at EOF.
+
warning: 3 lines add whitespace errors.
APPLY_EXIT=0
=== git apply --stat ===
 CMakeLists.txt                    |    3 
 hooker/war3hook_ui_bnet.cpp       | 1652 -------------------------------------
 hooker/war3hook_ui_bnet_chat.cpp  |  698 ++++++++++++++++
 hooker/war3hook_ui_bnet_login.cpp |  468 ++++++++++
 hooker/war3hook_ui_bnet_room.cpp  |  499 +++++++++++
 5 files changed, 1669 insertions(+), 1651 deletions(-)
=== split_batch6o.py replay ===
[OK] Split war3hook_ui_bnet.cpp into 4 files in C:\War3Build\b6o_replay
[OK] Exported diff (169172 bytes, crlf=0) -> C:\War3Build\b6o_replay\replay.diff
REPLAY_EXIT=0
DIFF_ORIG=169172 SHA256=62BC780E0061BB53DE4681C4C35CF01A9C4B73EBC58732D087AC746383F9391C
DIFF_REPL=169172 SHA256=62BC780E0061BB53DE4681C4C35CF01A9C4B73EBC58732D087AC746383F9391C
DIFF_EQUAL=True
FILE_EQ CMakeLists.txt : True
FILE_EQ hooker\war3hook_ui_bnet.cpp : True
FILE_EQ hooker\war3hook_ui_bnet_login.cpp : True
FILE_EQ hooker\war3hook_ui_bnet_chat.cpp : True
FILE_EQ hooker\war3hook_ui_bnet_room.cpp : True
ALL_5_FILES_EQUAL=True
```

> 说明：3 条 `new blank line at EOF` 提示是因为遵循规则 1「切口处的空行归前一段」且基线文件本身以空行（`}` + CRLF + CRLF）结尾。

---

## 4. `verify_batch6o.py` 校验摘要

```text
[Gate 1/Encoding] UTF-8 no-BOM + CRLF PASS (4 cpps)
[Gate 2] PASS (11/11 banners + 55/55 defs [53 non-static funcs incl. 14 naked jump* + 1 static func + 1 static var] byte-exact)
[Gate 4] Line-level preprocessor guard stacks: 2269/2269 exact match PASS
[Gate 1] Line multiset: baseline=2269 split=2284 (-1 old title, +16 new headers/includes/blanks) PASS
[Gate 3] dumpbin External defined symbols: baseline=53 split_union=53 dup=0 missing=0 extra=0; 2 statics only in _room PASS
[Gate 3] PASS
[Gate 5] String literals: baseline=504 (177 unique) split=504 PASS
RESULT: PASS
```

---

## 5. 编译校验原样输出

### 5.1 MSVC 32-bit Release 全量构建（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）

构建全部目标（`War3Launcher`、`War3Hook`、`War3Load`、`War3Tester`，`-j2`），**0 error，0 新增警告**（4 个 `war3hook_ui_bnet*.cpp` 与 `War3Hook` 全量零警告；仅 `managers/AiControlManager.cpp` 存在基线既有 2 条 `warning C4573`）：

```text
[25/226] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ui_bnet.cpp.obj
[26/226] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ui_bnet_chat.cpp.obj
[27/226] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ui_bnet_login.cpp.obj
[28/226] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ui_bnet_room.cpp.obj
...
[226/226] Linking CXX executable War3Launcher.exe
MSVC_EXIT=0
```

### 5.2 MinGW 32-bit Release 全量构建 `War3Hook`（`-j2`，走 `__GNUC__` 内联汇编分支）

使用 `D:/Qt/Tools/mingw810_32/bin/g++.exe`（GNU 8.1.0）+ `D:/Qt/5.15.2/mingw81_32`，**0 error，4 个 `war3hook_ui_bnet*.cpp` 全部 0 警告**：

```text
[21/69] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_ui_bnet.cpp.obj
[22/69] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_ui_bnet_chat.cpp.obj
[23/69] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_ui_bnet_login.cpp.obj
[24/69] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_ui_bnet_room.cpp.obj
...
[69/69] Linking CXX shared library hook.dll
MINGW_EXIT=0
```
