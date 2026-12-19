# Refactor Batch 6f — 补丁应用与编译说明 (`README.md`)

`War3Launcher` `hooker/war3hook_lobby.cpp`（J1）与 `hooker/war3hook_ui.cpp`（J2）的零行为变化拆分。两个补丁按 `J1 -> J2` 顺序 `git apply`（J2 基于 J1 应用后的 `CMakeLists.txt`）。

基线：`War3Launcher main@58e723c`。请勿在含未提交 `hooker/war3hook_ai_*` 改动的主工作区直接混用；以下应用与编译记录均来自干净 worktree `C:\War3Build\b6j` 与 `C:\War3Build\b6j_apply`。

## 交付清单

| 文件 | 说明 |
|---|---|
| `J1-hook-lobby-split.diff` | `war3hook_lobby.cpp` 拆成 4 个 `.cpp` + `war3hook_internal_lobby.h` + `CMakeLists.txt` |
| `J2-hook-ui-split.diff` | `war3hook_ui.cpp` 拆成 4 个 `.cpp` + `CMakeLists.txt` |
| `tools/verify_batch6f.py` | 行多重集、段逐字节完整、预处理守卫栈、函数定义、`dumpbin /symbols` 外部符号、字符串多重集、UTF-8 无 BOM + CRLF |
| `MOVE-CHECK.md` | 规模对照、64 段映射表、门禁与 `dumpbin` 完整输出 |
| `DESIGN.md` | 模块划分、共享内部符号表、条件编译守卫说明、实机验证清单 |

## 应用顺序

在 `War3Launcher` 仓库根目录、基线 `main@58e723c` 上：

```powershell
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6f\J1-hook-lobby-split.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6f\J1-hook-lobby-split.diff
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6f\J2-hook-ui-split.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6f\J2-hook-ui-split.diff
```

## `git apply --check` / `git apply` 原样输出

干净检出 `58e723c`（`C:\War3Build\b6j_apply`），应用后的 10 个文件与生成树逐字节 100% 一致：

```text
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6f\J1-hook-lobby-split.diff
exit=0
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6f\J1-hook-lobby-split.diff
D:/Qt/workspace/War3Analysis/patches/refactor-batch6f/J1-hook-lobby-split.diff:8326: trailing whitespace.
    
D:/Qt/workspace/War3Analysis/patches/refactor-batch6f/J1-hook-lobby-split.diff:8599: new blank line at EOF.
+
warning: 2 lines add whitespace errors.
exit=0
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6f\J2-hook-ui-split.diff
exit=0
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6f\J2-hook-ui-split.diff
D:/Qt/workspace/War3Analysis/patches/refactor-batch6f/J2-hook-ui-split.diff:4984: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch6f/J2-hook-ui-split.diff:7259: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch6f/J2-hook-ui-split.diff:9717: new blank line at EOF.
+
warning: 3 lines add whitespace errors.
exit=0
```

（提示的空白均为基线原有段尾空行与 1 行既有尾随空白，为保证逐字节搬移等价未作修改。）

## 编译验证结果

### 1. MSVC 32-bit Release（全量构建）

工具链：`vcvarsall.bat x86`（MSVC 19.52.37029.0），Qt 5.15.2 `msvc2019`，Ninja，`-j2`，`CMAKE_BUILD_TYPE=Release`，`ENABLED_AI_CONTROL=ON`，`ENABLE_TEST_HOOKS=ON`：

- **基线 `War3Hook`**：通过，0 error，0 新增 `warning C`。
- **J1 + J2 全量构建（`War3Hook` + `War3Load` + `War3Launcher`）**：通过，exit=0，0 error，0 新增 `warning C`（仅保留基线 `managers/AiControlManager.cpp` 原有的 2 条 `warning C4573`，`hooker/` 下 0 警告）。
- **COFF `/GL-` 符号比对**：基线 2 个 `.cpp` 与拆分后 8 个 `.cpp` 全部 0 error 编出 COFF `.obj`，`dumpbin /symbols` 经 `verify_batch6f.py` 验证 J1 仅多出 `installLobbyInlineHook` / `uninstallLobbyInlineHook`，J2 多出 0 个外部符号。

### 2. MinGW 32-bit Release（全部 8 个改动 `.cpp.obj` 单独编译）

工具链：`D:\Qt\Tools\mingw810_32\bin\g++.exe`，Qt 5.15.2 `mingw81_32`，Ninja，`-j2`（独立配置于 `C:\War3Build\b6j\build-mingw`，未触碰主仓库构建目录）：

```text
MinGW configure exit=0
MinGW objs build exit=0
ninja: Entering directory `C:\War3Build\b6j\build-mingw'
[1/9] Automatic MOC and UIC for target War3Hook
[2/9] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_ui.cpp.obj
[3/9] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_ui_bnet.cpp.obj
[4/9] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_ui_ingame.cpp.obj
[5/9] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_ui_mainmenu.cpp.obj
[6/9] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_lobby_bnet.cpp.obj
[7/9] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_lobby.cpp.obj
[8/9] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_lobby_list.cpp.obj
[9/9] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_lobby_ingame.cpp.obj
```

全部 8 个目标文件 0 error、0 warning 通过，验证了 `__GNUC__` 分支的 naked 内联汇编跳板与 `"m"(...)` 约束在拆分后完全有效。

## 回滚

```powershell
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch6f\J2-hook-ui-split.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch6f\J1-hook-lobby-split.diff
```

## 临时目录清理

编辑、编译、符号导出与 `git apply` 验证均在 `C:\War3Build\b6j*` 完成，交付后已全部删除并执行 `git worktree prune`，主仓库 `D:\Qt\workspace\War3Launcher` 未动、未提交、未推送。
