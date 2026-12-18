# Refactor Batch 6g — 补丁应用、重放与编译说明 (`README.md`)

`War3Launcher` `hooker/war3hook_process.cpp` 的零行为变化按主题拆分（1 → 6 文件）。

基线：`War3Launcher main@04c2b28`。所有编辑、编译、符号导出与重放校验均在临时目录 `C:\War3Build\b6g*` 完成，未改动主仓库 `D:\Qt\workspace\War3Launcher`。

## 交付清单

| 文件 | 说明 |
|---|---|
| `G1-hook-process-split.diff` | `war3hook_process.cpp` 拆成 6 个 `.cpp` + `CMakeLists.txt`（仅改 `War3Hook` 目标块） |
| `tools/split_batch6g.py` | 按锚点可重放切分脚本（若基线前进可直接重跑生成新 diff） |
| `tools/verify_batch6g.py` | 行多重集、156 块逐字节等价、预处理守卫栈、源符号表 + COFF `dumpbin` 外部符号、字符串多重集、UTF-8 无 BOM + CRLF |
| `MOVE-CHECK.md` | 规模对照、12 切片映射表、差异清单与门禁完整输出 |
| `DESIGN.md` | 模块划分、25 个 `static` 归属、`war3hook_internal_process.h` 省略理由与实机验证清单 |

## 应用方式（二选一）

### 方式 A：直接应用补丁（基线 `04c2b28`）

```powershell
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6g\G1-hook-process-split.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6g\G1-hook-process-split.diff
```

### 方式 B：基线前进后重放生成脚本

```powershell
python D:\Qt\workspace\War3Analysis\patches\refactor-batch6g\tools\split_batch6g.py --repo <干净 War3Launcher 根目录> --diff-out <输出 diff>
```

## `git apply --check` / `git apply` 与脚本重放原样输出

在干净解出的 `04c2b28` 上执行：

```text
=== git apply --check ===
exit=0
=== git apply ===
exit=0
=== Apply tree vs generated tree ===
  CMakeLists.txt                           lines= 1160 bytes=  44394 byte_equal=True
  hooker\war3hook_process.cpp              lines=  799 bytes=  32499 byte_equal=True
  hooker\war3hook_process_commands.cpp     lines= 1206 bytes=  52118 byte_equal=True
  hooker\war3hook_process_hero.cpp         lines= 1239 bytes=  47167 byte_equal=True
  hooker\war3hook_process_room.cpp         lines=  974 bytes=  35941 byte_equal=True
  hooker\war3hook_process_util.cpp         lines=  491 bytes=  15280 byte_equal=True
  hooker\war3hook_process_version.cpp      lines=  428 bytes=  13702 byte_equal=True
[OK] Split war3hook_process.cpp into 6 files and updated CMakeLists.txt in C:\War3Build\b6g_replay
[OK] Exported diff (338142 bytes) -> C:\War3Build\b6g_logs\replay.diff
=== Replay diff byte-equal to delivered G1-hook-process-split.diff: True (338142 bytes) ===
```

## 编译验证结果

### 1. MSVC 32-bit Release（全量构建）

工具链：`vcvarsall.bat x86`（MSVC 19.52.37029.0），Qt 5.15.2 `msvc2019`，Ninja，`-j2`，`CMAKE_BUILD_TYPE=Release`，`ENABLED_AI_CONTROL=ON`，`ENABLE_TEST_HOOKS=ON`：

- **全量构建（`War3Hook` + `War3Load` + `War3Launcher` + `War3Tester`）**：exit=0，0 error，0 新增 `warning C`（仅保留基线 `managers/AiControlManager.cpp` 原有 2 条 `warning C4573`，`hooker/` 下 0 警告）。
- **COFF `/GL-` 真实符号比对**：基线 1 个 `.cpp` 与拆分后 6 个 `.cpp` 均 0 error 编出 COFF `.obj`，`dumpbin /symbols` 外部符号 `baseline=175, split=175, missing=0, extra=0`。

### 2. MinGW 32-bit Release（全部 6 个改动 `.cpp.obj` 单独编译）

工具链：`D:\Qt\Tools\mingw810_32\bin\g++.exe`，Qt 5.15.2 `mingw81_32`，Ninja，`-j2`：

```text
MinGW configure exit=0
MinGW objs build exit=0
ninja: Entering directory `C:\War3Build\b6g\build-mingw'
[1/7] Automatic MOC and UIC for target War3Hook
[2/7] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_process.cpp.obj
[3/7] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_process_commands.cpp.obj
[4/7] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_process_hero.cpp.obj
[5/7] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_process_util.cpp.obj
[6/7] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_process_room.cpp.obj
[7/7] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_process_version.cpp.obj
```

全部 6 个目标文件 0 error、0 warning 通过（验证了 `jumpWhenGetCheckRevisionProcAddress` 与 `jumpBeforeIx86ver1JumpNewPage` 的 GNU `__attribute__((naked))` 内联汇编与 `"m"(...)` 约束在保留文件中完好有效）。

## 回滚

```powershell
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch6g\G1-hook-process-split.diff
```

## 临时目录清理

`C:\War3Build\b6g*` 全部临时目录已删除，主仓库 `D:\Qt\workspace\War3Launcher` 未动、未提交、未推送。
