# Refactor Batch 6e — 补丁应用与编译说明 (`README.md`)

本目录包含 Refactor Batch 6e 的 2 份 C++ 巨型函数拆分补丁（零可见行为变化）、四重门禁自动化校验脚本与核对文档。

## 交付清单

| 补丁 / 文件 | 适用仓库与基线 | 说明 |
|---|---|---|
| `E1-launcher-remote-commands.diff` | `War3Launcher` (`main@8b79a69`) | 拆分 `AiControlManager::handleRemoteCommand` 至 `managers/AiRemoteCommands.cpp`（5 个按序分组私有成员） |
| `E2-bot-main.diff` | `War3Bot` (`main@49d2f28`) | 拆分 `processCommand` 至 `src/main_commands.cpp` + `include/main_commands.h`，其余阶段抽为 `src/main.cpp` 8 个 `static` 函数 |
| `tools/verify_batch6e.py` | 通用 | 四重门禁验证脚本（搬移等价 / 字符串字面量多重集 / 分支顺序 / 预处理块守卫） |
| `MOVE-CHECK.md` | — | 原行范围、新函数清单、四重门禁输出、多处出现命令顺序表 |
| `DESIGN.md` | — | 接口设计、`MainCommandContext` 说明、未合并项、疑似 bug 与实机验证清单 |

---

## 应用顺序

### 1. War3Launcher（基于 `main@8b79a69`）

```powershell
cd D:\Qt\workspace\War3Launcher
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6e\E1-launcher-remote-commands.diff
```

### 2. War3Bot（基于 `main@49d2f28`）

```powershell
cd D:\Qt\workspace\War3Bot
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6e\E2-bot-main.diff
```

---

## 干净基线 `git apply --check` / `git apply` 原样输出

### War3Launcher（`8b79a69`）

```text
HEAD is now at 8b79a69 房间聊天弹窗：「发送给」只在游戏内可选，房间内固定发给所有人
E1 apply --check exit: 0
E1 apply exit: 0
 M CMakeLists.txt
 M managers/AiControlManager.cpp
 M managers/AiControlManager.h
?? managers/AiRemoteCommands.cpp
```

### War3Bot（`49d2f28`）

```text
HEAD is now at 49d2f28 游戏内聊天发不出去：PLAYERINFO 不再下发玩家地址，禁止 war3 之间建 P2P
E2 apply --check exit: 0
E2 apply exit: 0
 M src/main.cpp
?? include/main_commands.h
?? src/main_commands.cpp
```

---

## 编译结果汇总

| 目标 | 配置 | 结果 |
|---|---|---|
| `War3Launcher`（E1） | MSVC 32-bit Release / Ninja `-j2`，`ENABLE_TEST_HOOKS=ON` | **通过（0 error，0 新增 warning）** |
| `War3Launcher`（E1） | MSVC 32-bit Release / Ninja `-j2`，`ENABLE_TEST_HOOKS=OFF` | **通过（0 error，0 新增 warning）** |
| `War3Launcher`（E1，MinGW） | — | 主机存在 `D:\Qt\5.15.2\mingw81_32`，因本批严禁修改主仓库及其 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release` 目录，未直接触碰主仓 MinGW 构建目录；`#ifdef Q_OS_WIN` / `#ifdef ENABLE_TEST_HOOKS` 预处理守卫已通过 `verify_batch6e.py` Gate 4 逐条核对一致，留待 Claude 合入后直接增量验证 |
| `War3Bot`（E2） | MSVC 32-bit Release / Ninja `-j2` | **通过（0 error，0 新增 warning，`GLOB_RECURSE` 自动纳入 `src/main_commands.cpp`）** |

---

## 回滚方式

```powershell
# War3Launcher
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch6e\E1-launcher-remote-commands.diff

# War3Bot
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch6e\E2-bot-main.diff
```
