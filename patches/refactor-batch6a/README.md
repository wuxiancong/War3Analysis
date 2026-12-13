# Refactor Batch 6a — 补丁应用与编译说明 (`README.md`)

本目录包含 Refactor Batch 6a 的 4 份机械拆分补丁（零可见行为变化）、行为等价验证脚本及设计文档。

## 交付清单

| 文件 | 适用仓库与基线 | 说明 |
|---|---|---|
| `L1-proto-bncs.diff` | `War3Launcher` (`main@e93114e`) | 拆分 `logBNCSPacketDetails` 至 `hooker/war3hook_proto_bncs.cpp`（106 个静态函数） |
| `L2-proto-w3gs.diff` | `War3Launcher`（叠在 L1 上） | 拆分 `logW3GSPacketDetails` 至 `hooker/war3hook_proto_w3gs.cpp`（62 个静态函数，保留 4 组 fall-through） |
| `B1-handle-w3gs.diff` | `War3Bot` (`main@a068cfe`) | 拆分 `Client::handleW3GSPacket` 至 `src/client_w3gs_join.cpp` + `src/client_w3gs.cpp` |
| `B2-settle-match.diff` | `War3Bot`（叠在 B1 上） | 拆分 `Client::settleMatchResult` 为 5 个阶段私有成员 |
| `tools/verify_batch6a.py` | 通用 | 字符串字面量多重集 + 语句多重集行为等价验证脚本 |
| `DESIGN.md` | — | 映射表、fall-through/提前 return 清单、等价校验输出、疑似 bug 与实机验证点 |

---

## 应用顺序

### 1. War3Launcher（基于 `e93114e`）

```powershell
cd D:\Qt\workspace\War3Launcher
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6a\L1-proto-bncs.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6a\L2-proto-w3gs.diff
```

### 2. War3Bot（基于 `a068cfe`）

```powershell
cd D:\Qt\workspace\War3Bot
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6a\B1-handle-w3gs.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6a\B2-settle-match.diff
```

---

## 编译命令（MSVC 32-bit Release / Ninja）

需先加载 VS 32-bit 编译环境（`vcvars32.bat`）并将 `Ninja` 与 `CMake` 加入 `PATH`。

### War3Launcher（`ENABLE_TEST_HOOKS=ON` 与 `OFF` 双配置）

```bat
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat"
set "PATH=D:\Qt\Tools\Ninja;D:\Qt\Tools\CMake_64\bin;%PATH%"

REM 1) ENABLE_TEST_HOOKS=ON
cmake -S <launcher_dir> -B <build_dir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=ON
cmake --build <build_dir> --target War3Hook War3Launcher --parallel 2

REM 2) ENABLE_TEST_HOOKS=OFF
cmake -S <launcher_dir> -B <build_dir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=OFF
cmake --build <build_dir> --target War3Hook War3Launcher --parallel 2
```

### War3Bot（Release）

```bat
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat"
set "PATH=D:\Qt\Tools\Ninja;D:\Qt\Tools\CMake_64\bin;%PATH%"

cmake -S <bot_dir> -B <build_dir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019
cmake --build <build_dir> --parallel 2
```

---

## 各步编译与校验结果

| 步骤 | 配置 / 校验项 | 结果 |
|---|---|---|
| L1 单独应用 | `War3Hook` + `War3Launcher` (`ENABLE_TEST_HOOKS=ON`, `-j2`) | **通过（0 error，0 新增 warning）** |
| L1 + L2 叠加 | `War3Hook` + `War3Launcher` (`ENABLE_TEST_HOOKS=ON`, `-j2`) | **通过（0 error，0 新增 warning）** |
| L1 + L2 叠加 | `War3Hook` + `War3Launcher` (`ENABLE_TEST_HOOKS=OFF`, `-j2`) | **通过（0 error，0 新增 warning）** |
| L1 + L2 `ENABLED_LOG` 关闭 | `war3hook_proto.cpp` / `war3hook_proto_bncs.cpp` / `war3hook_proto_w3gs.cpp` 三 TU 单独编译 | **通过（0 error，0 warning）**（未改动的 `war3hook_process.cpp` 存在既有 `logMemoryHex` 未守卫问题，见 `DESIGN.md`） |
| L1 → L2 干净基线 `git apply` | `War3Launcher@e93114e` 按序应用 | **通过（exit 0）** |
| B1 单独应用 | `War3Bot` (`Release`, `-j2`) | **通过（0 error，0 新增 warning）** |
| B1 + B2 叠加 | `War3Bot` (`Release`, `-j2`) | **通过（0 error，0 新增 warning）** |
| B1 → B2 干净基线 `git apply` | `War3Bot@a068cfe` 按序应用 | **通过（exit 0）** |

---

## 回滚方式

在未提交状态下，逆序执行 `git apply -R` 即可完整还原：

```powershell
# War3Launcher
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch6a\L2-proto-w3gs.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch6a\L1-proto-bncs.diff

# War3Bot
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch6a\B2-settle-match.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch6a\B1-handle-w3gs.diff
```
