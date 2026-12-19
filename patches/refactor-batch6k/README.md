# Batch 6k 交付说明（`README.md`）

- 任务：`K1` — 拆分 `War3Launcher/hooker/war3hook_proto_bncs.cpp`（6,477 行 → 5 个 `.cpp` + `hooker/war3hook_internal_bncs.h`）
- 基线：`War3Launcher main@4099613`
- 补丁生成环境：`git config core.autocrlf true`（与 Windows 主仓库检出一致；补丁文件为标准 LF，`crlf=0`，同时兼容 `git apply` 与 `git apply --cached`）

---

## 1. 交付文件清单

位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6k\`：

- `K1-hook-proto-bncs-split.diff`：完整补丁（431,029 字节，SHA-256 `A80068FB3E180E7C5A3B915A4EE26856DF35989C5A6CE7AF1578E70D4895CD8B`）
- `tools/split_batch6k.py`：锚点驱动拆分脚本（不依赖硬编码行号，自动从函数定义生成 `war3hook_internal_bncs.h` 的 82 条声明）
- `tools/verify_batch6k.py`：6 项自动校验脚本（行多重集、106 函数 + 分派器完整度、`dumpbin /symbols` 外部符号、预处理守卫栈、字符串字面量、UTF-8 无 BOM + CRLF）
- `MOVE-CHECK.md`：6 项门禁校验汇总与 107 个函数起止行对照表
- `DESIGN.md`：拆分设计、后续去重/表驱动可行性分析、实机验证清单
- `README.md`：本文件（应用/回滚命令与实测校验日志）

---

## 2. 应用与回滚命令

在干净的 `War3Launcher main@4099613`（或兼容工作区）下执行：

```powershell
# 检查补丁（工作区与暂存区）
git -C D:\Qt\workspace\War3Launcher apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6k\K1-hook-proto-bncs-split.diff
git -C D:\Qt\workspace\War3Launcher apply --cached --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6k\K1-hook-proto-bncs-split.diff

# 应用补丁
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6k\K1-hook-proto-bncs-split.diff
```

回滚命令（未提交前）：

```powershell
git -C D:\Qt\workspace\War3Launcher checkout -- CMakeLists.txt hooker/war3hook_proto_bncs.cpp
Remove-Item -Force `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_internal_bncs.h, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_proto_bncs_logon.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_proto_bncs_realm.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_proto_bncs_auth.cpp, `
  D:\Qt\workspace\War3Launcher\hooker\war3hook_proto_bncs_social.cpp
```

---

## 3. 干净基线 `git apply` 与脚本重放原样输出

测试环境：`git archive 4099613` 检出于独立临时目录，`core.autocrlf=true`：

```text
=== git apply --check ===
CHECK_EXIT=0
=== git apply --cached --check ===
CACHED_CHECK_EXIT=0
=== git apply ===
APPLY_EXIT=0
=== git apply --stat ===
 CMakeLists.txt                        |    5 
 hooker/war3hook_internal_bncs.h       |   98 +
 hooker/war3hook_proto_bncs.cpp        | 4836 ---------------------------------
 hooker/war3hook_proto_bncs_auth.cpp   | 1047 +++++++
 hooker/war3hook_proto_bncs_logon.cpp  | 1426 ++++++++++
 hooker/war3hook_proto_bncs_realm.cpp  | 1192 ++++++++
 hooker/war3hook_proto_bncs_social.cpp | 1196 ++++++++
 7 files changed, 4966 insertions(+), 4834 deletions(-)
=== split_batch6k.py replay ===
[OK] Split war3hook_proto_bncs.cpp into 5 files + hooker/war3hook_internal_bncs.h (82 decls) in C:\War3Build\b6k_replay
[OK] Exported diff (431029 bytes, crlf=0) -> C:\War3Build\b6k_replay\replay.diff
REPLAY_EXIT=0
DIFF_ORIG=431029 SHA256=A80068FB3E180E7C5A3B915A4EE26856DF35989C5A6CE7AF1578E70D4895CD8B
DIFF_REPL=431029 SHA256=A80068FB3E180E7C5A3B915A4EE26856DF35989C5A6CE7AF1578E70D4895CD8B
DIFF_EQUAL=True
FILE_EQ CMakeLists.txt : True
FILE_EQ hooker\war3hook_internal_bncs.h : True
FILE_EQ hooker\war3hook_proto_bncs.cpp : True
FILE_EQ hooker\war3hook_proto_bncs_logon.cpp : True
FILE_EQ hooker\war3hook_proto_bncs_realm.cpp : True
FILE_EQ hooker\war3hook_proto_bncs_auth.cpp : True
FILE_EQ hooker\war3hook_proto_bncs_social.cpp : True
ALL_7_FILES_EQUAL=True
```

---

## 4. `verify_batch6k.py` 校验摘要

```text
[Gate 6] UTF-8 no-BOM + CRLF PASS (5 cpps + 1 header)
[Gate 2] PASS (106 logBNCS_* + 1 dispatcher; moved=82, kept=24; 106/106 cases resolved)
[Gate 4] Preprocessor guard stacks: 107/107 exact match; internal #ifdef ENABLED_LOG=3/3 PASS
[Gate 1] Non-empty lines (cpps): baseline=5501 split=5526
         Removed: 83 (1 title + 82 static defs)
         Extra:   108 (headers/includes/guards + 82 non-static defs)
[Gate 1] PASS
[Gate 3] dumpbin External symbols (ENABLED_LOG): baseline=40 split=122 missing=0 extra=82 (matched_moved=82/82)
[Gate 3] PASS
[Gate 5] String literals: baseline=1165 (814 unique) split=1165 PASS
RESULT: PASS
```

---

## 5. 编译校验原样输出

### 5.1 MSVC 32-bit Release 全量构建（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）

构建全部目标（`War3Launcher`、`War3Hook`、`War3Load`、`War3Tester`，`-j2`），**0 error，0 新增警告**（仅 `managers/AiControlManager.cpp` 存在基线既有 2 条 `warning C4573`，5 个 BNCS `.cpp` 与 `War3Hook` 全量零警告）：

```text
[... War3Hook 5 个 BNCS 文件均无警告通过，全量链接完成 ...]
Generating code
Finished generating code
[100%] Linking CXX shared library hook.dll
[100%] Linking CXX executable War3Launcher.exe
[100%] Linking CXX executable War3Load.exe
[100%] Linking CXX executable War3Tester.exe
Exit code: 0
```

### 5.2 禁用 `ENABLED_LOG` 单编 5 个文件（MSVC x86）

临时注释临时构建目录 `hooker/war3hook.h:4` 的 `#define ENABLED_LOG`，使用与 `War3Hook` 完全一致的 MSVC 编译选项单编 5 个 `.cpp`（全文件被 `#ifdef ENABLED_LOG` 守卫掉），**0 error，0 warning**：

```text
war3hook_proto_bncs.cpp
war3hook_proto_bncs_logon.cpp
war3hook_proto_bncs_realm.cpp
war3hook_proto_bncs_auth.cpp
war3hook_proto_bncs_social.cpp
Generating Code...
NOLOG_EXIT=0
```

### 5.3 MinGW 32-bit Release 全量构建 `War3Hook`（`-j2`）

使用 `D:/Qt/Tools/mingw810_32/bin/g++.exe`（GNU 8.1.0）+ `D:/Qt/5.15.2/mingw81_32`，**0 error，5 个 BNCS `.cpp` 0 警告**：

```text
[31/55] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_proto_bncs.cpp.obj
[32/55] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_proto_bncs_auth.cpp.obj
[33/55] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_proto_bncs_logon.cpp.obj
[34/55] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_proto_bncs_realm.cpp.obj
[35/55] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_proto_bncs_social.cpp.obj
...
[55/55] Linking CXX shared library hook.dll
MINGW_EXIT=0
```
