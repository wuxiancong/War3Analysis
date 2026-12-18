# Refactor Batch 6h — 补丁应用、重放与编译说明 (`README.md`)

`War3Launcher` `hooker/war3hook_jass.cpp` 的零行为变化按钩子拆分（1 → 4 文件）。

基线：`War3Launcher main@389f164`。所有编辑、编译、符号导出与重放校验均在临时目录 `C:\War3Build\b6h*` 完成，未改动主仓库 `D:\Qt\workspace\War3Launcher`。

## `core.autocrlf` 设置说明

- 本批所有临时 git 仓库与补丁生成均显式配置 **`core.autocrlf=true`**（与主仓库一致：对象库 LF、工作区 CRLF）。
- 生成的 `H1-hook-jass-split.diff` 为标准 LF 行尾（`crlf=0`），已实测同时通过 `git apply --check`、`git apply --cached --check` 与 `git apply`。

## 交付清单

| 文件 | 说明 |
|---|---|
| `H1-hook-jass-split.diff` | `war3hook_jass.cpp` 拆成 4 个 `.cpp` + `CMakeLists.txt`（仅改 `War3Hook` 目标块） |
| `tools/split_batch6h.py` | 按 21 个段首注释锚点可重放切分脚本（零硬编码行号） |
| `tools/verify_batch6h.py` | 行多重集、21 段逐字节完整、预处理守卫栈、COFF `dumpbin` 外部符号、字符串多重集、UTF-8 无 BOM + CRLF |
| `MOVE-CHECK.md` | 规模对照、21 段映射表、行差异清单与门禁完整输出 |
| `DESIGN.md` | 模块划分、19 个 `static` 归属、`ShowTooltipMessage_1..8` 合并可行性分析与实机验证清单 |

## 应用方式（二选一）

### 方式 A：直接应用补丁（基线 `389f164`）

```powershell
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6h\H1-hook-jass-split.diff
git apply --cached --check D:\Qt\workspace\War3Analysis\patches\refactor-batch6h\H1-hook-jass-split.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6h\H1-hook-jass-split.diff
```

### 方式 B：基线前进后重放生成脚本

```powershell
python D:\Qt\workspace\War3Analysis\patches\refactor-batch6h\tools\split_batch6h.py --repo <干净 War3Launcher 根目录> --diff-out <输出 diff>
```

## `git apply`（含 `--cached`）与脚本重放原样输出

在干净解出的 `389f164`（`core.autocrlf=true`）上执行：

```text
=== git apply --check ===
exit=0
=== git apply --cached --check ===
exit=0
=== git apply ===
D:/Qt/workspace/War3Analysis/patches/refactor-batch6h/H1-hook-jass-split.diff:5264: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch6h/H1-hook-jass-split.diff:6591: new blank line at EOF.
+
warning: 2 lines add whitespace errors.
exit=0
=== Apply tree vs generated tree ===
  CMakeLists.txt                       lines= 1167 bytes=  44670 byte_equal=True
  hooker\war3hook_jass.cpp             lines= 1854 bytes=  87982 byte_equal=True
  hooker\war3hook_jass_ping.cpp        lines= 1346 bytes=  56306 byte_equal=True
  hooker\war3hook_jass_registry.cpp    lines=  613 bytes=  24997 byte_equal=True
  hooker\war3hook_jass_tooltip.cpp     lines= 1321 bytes=  54131 byte_equal=True
[OK] Split war3hook_jass.cpp (21 segments) into 4 files and updated CMakeLists.txt in C:\War3Build\b6h_replay
[OK] Exported diff (271915 bytes, crlf=0) -> C:\War3Build\b6h_logs\replay.diff
=== Replay diff byte-equal to delivered H1-hook-jass-split.diff: True (271915 bytes) ===
```

## 编译验证结果

### 1. MSVC 32-bit Release（全量构建）

工具链：`vcvarsall.bat x86`（MSVC 19.52.37029.0），Qt 5.15.2 `msvc2019`，Ninja，`-j2`，`CMAKE_BUILD_TYPE=Release`，`ENABLED_AI_CONTROL=ON`，`ENABLE_TEST_HOOKS=ON`：

- **全量构建（172/172：`War3Hook` + `War3Load` + `War3Launcher` + `War3Tester`）**：exit=0，0 error，0 新增 `warning C`（仅保留基线 `managers/AiControlManager.cpp` 原有 2 条 `warning C4573`，`hooker/` 下 0 警告）。
- **COFF `/GL-` 真实符号比对**：基线 1 个 `.cpp` 与拆分后 4 个 `.cpp` 均 0 error 编出 COFF `.obj`，`dumpbin /symbols` 外部符号 `baseline=144, split=144, missing=0, extra=0`。

### 2. MinGW 32-bit Release（`War3Hook` 目标全量构建）

工具链：`D:\Qt\Tools\mingw810_32\bin\g++.exe`，Qt 5.15.2 `mingw81_32`，Ninja，`-j2`：

```text
MinGW configure exit=0
MinGW War3Hook build exit=0
...
[44/45] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_translate_send.cpp.obj
[45/45] Linking CXX shared library hook.dll
=== MinGW warnings in war3hook_jass*.cpp ===
(无任何警告)
```

整个 `War3Hook`（45/45，链接生成 `hook.dll`）0 error 通过，`war3hook_jass*.cpp` 四个文件 0 error、0 warning。

## 回滚

```powershell
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch6h\H1-hook-jass-split.diff
```

## 临时目录清理

`C:\War3Build\b6h*` 全部临时目录已删除，主仓库 `D:\Qt\workspace\War3Launcher` 未动、未提交、未推送。
