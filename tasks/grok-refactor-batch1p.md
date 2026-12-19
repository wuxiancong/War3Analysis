# Grok 任务：重构 Grok Batch 1p：Launcher `managers/HookManager.cpp` 按段落拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-19
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Gemini 做 Gemini Batch 6q（War3Launcher `hooker/war3hook_net.cpp` 拆分，见 `gemini-refactor-batch6q.md`）。**同一个仓库**，文件不重叠：你只动 `managers/`，Gemini 只动 `hooker/`；`CMakeLists.txt` 各改各的块（你在主程序 `PROJECT_SOURCES`，Gemini 在 `War3Hook` 目标），补丁上下文 3 行，互不冲突。
- 前一批：Grok Batch 1o（`RoomManager_Receive.cpp` 拆 3 个文件）已合入 `f45da94`；房间测试全过。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Grok 自己的序列（1a … 1o、**1p**）；Gemini 是 `Gemini Batch 6x`。提交标题会写「重构 Grok Batch 1p：…」。见 `refactor-batch-numbering.md`。
- 风格同 Grok Batch 1i … 1o：**纯机械搬移、零可见行为变化、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。
- **上一批你没在任务文件末尾写「完成说明」**（只写在了补丁目录 `README.md`）。本批请按「交付」一节最后一条写在本文件末尾。

## 为什么是这个文件

`managers/HookManager.cpp`（980 行）负责把 `hook.dll` / `load.dll` 注入 war3、远程调用钩子导出函数、读远程导出表；最近一个月没改过。已经有 `// ==================== … ====================` 段落标记，37 个函数、最长约 155 行，按段落分 3 个文件。

结构（Claude 在基线上量的行号，开工前自己再核）：

- 1–9：`#include`（无条件编译）。10 空行。
- **11：`static const QString LOG_TAG = "hook_manager";`**，12 空行。三个部分都用 `LOG_TAG`（各约 52 / 31 / 17 处）。
- 13–227：`instance`、构造、析构、`injectDLL` ×2、`injectDLLInternal`（6 个）。
- 228 `// ==================== 检查函数 ====================`：`isDllInjected` ×2、`checkCurrentProcessInjectionStatic`（3 个）。
- 258 `// ==================== Hook DLL 注入 ====================`：`injectHookDll` ×2、`injectLoadDll` ×2、`injectByte`、`injectDll`、`getHookDllPath`、`getLoadDllPath`（8 个）。
- 456 `// ==================== 远程函数调用 ====================`：`callHookFunction` ×2、`callRemoteFunction`、`getFunctionAddress`（4 个）。
- 644 `// ==================== 处理远程钩子相关的函数 ====================`：`initialize` ×2、`installAllHooks` ×2、`uninstallAllHooks` ×2、`getHookStatus` ×2、`isInstalledOrInstalling` ×2、`hookStatusToString`（11 个）。
- 769 `// ==================== 远程函数导出信息相关方法 ====================`：`getRemoteExportFunctions` ×2、`getRemoteFunctionInfo` ×2、`parseRemoteExportTable`（5 个）。
- 没有条件编译、没有匿名命名空间、没有自由函数。
- **文件最后一行 `}` 后面没有换行**（以 `\r\n}` 结束）。

## 基线

- War3Launcher `main@f45da94`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`scripts/axe_test_game.ps1`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive f45da94` 到 `C:\War3Build\b1p`），**别从主工作区复制**。C: 空间紧，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### P1：`HookManager.cpp` 拆成 3 个文件

| 文件 | 放哪些（基线行） | 个数 |
|---|---|---:|
| `managers/HookManager.cpp`（保留） | 1–455：includes、`LOG_TAG`、单例与构造析构、DLL 注入核心、检查函数、Hook DLL 注入（`instance` … `getLoadDllPath`） | 17 |
| `managers/HookManager_Remote.cpp` | 456–768：远程函数调用 + 处理远程钩子相关的函数（`callHookFunction` … `hookStatusToString`） | 15 |
| `managers/HookManager_Exports.cpp` | 769–末尾：远程函数导出信息相关方法（`getRemoteExportFunctions` … `parseRemoteExportTable`） | 5 |

（合计 37 个。）

规则：

1. 函数体与段落标记行一字不改；各文件内顺序与原文件一致；切口处的空行归前一段。段落标记行跟着它下面的函数走。
2. **`LOG_TAG`**：保留文件里第 11 行不动；两个新文件各在 `#include` 之后放一份**逐字节相同**的 `static const QString LOG_TAG = "hook_manager";`（后跟一个空行，与原文件 11–12 行一致）。这是每个翻译单元各自一份同值的内部常量，日志标签不变。在 `DESIGN.md` 写明这一点；不要把它挪进头文件，不要改成别的写法。
3. 不需要任何共享声明：所有函数都是 `HookManager` 成员（声明在 `HookManager.h`）。**不新建头文件**，`HookManager.h` 不改。
4. 新文件开头一行注释 `// 由 HookManager.cpp 按段落切分。函数体保持原样。`，然后放该文件需要的 `#include`（拿不准就把原 1–9 全带上，在 `DESIGN.md` 写清楚每个文件带了哪些、为什么），然后是 `LOG_TAG` 两行。
5. **文件结尾**：`_Exports.cpp` 末尾就是原文件末尾，保持「`}` 后没有换行」，逐字节一致；保留文件和 `_Remote.cpp` 的末尾就是切口前的内容（`}` + CRLF + 空行）。
6. 函数名、日志字符串（含 emoji、`├─ │ └─`）、`tr()` 文本、`PERF_FUNCTION()` 位置、Win32 句柄的打开 / 关闭一律不变。
7. `CMakeLists.txt`：2 个新 `.cpp` 登记在主程序 `PROJECT_SOURCES` 里 `managers/HookManager.cpp` 正下面（`_Exports` 在 `_Remote` 前）；只改这一处。
8. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致。

### 生成脚本

交付 `tools/split_batch1p.py`：输入干净的 War3Launcher 根目录，按**段落标记锚点**（`// ==================== 远程函数调用 ====================`、`// ==================== 远程函数导出信息相关方法 ====================`，不按行号）切分，写出新文件与 diff；任一锚点找不到或出现两次就报错退出；`LOG_TAG` 那一行找不到或不止一行也报错退出。

## 硬性约束

- **只动**：`managers/HookManager.cpp`、上面 2 个新 `.cpp`、`CMakeLists.txt`（只改主程序源文件列表）。
- **严禁改动**：`hooker/`（Gemini 的范围）、`managers/HookManager.h`、其他 `managers/*.cpp`（尤其 `AiControlManager*`、`AiRemoteCommands.cpp`）、`main.cpp`、`helpers/`、`functions/`、`shared/`、`loader/`、任何 `.qml`、`scripts/`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑点（例如句柄泄漏、重复的按进程名 / 按 PID 重载）只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`，**不要对任何进程做注入**。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch1p.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行（去行尾空白）与拆分后全部行比较；只允许多出文件头注释、`#include`、两个新文件里的 `LOG_TAG` 行和空行，不允许少任何行。
2. **定义完整**：37 个 `HookManager::` 定义各在新文件里出现一次、逐字节相同，输出「函数名 → 新文件 → 起止行」；5 个段落标记行各出现一次。
3. **头文件**：`HookManager.h` 字节不变；`git diff --stat` 只列允许的文件。
4. **字符串字面量多重集**：除两个新文件各多一个 `"hook_manager"` 外完全相同。
5. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher` 并链接；MinGW 32-bit Release 单编 3 个文件。0 error、0 新增警告，原样输出写进 `README.md`。
6. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch1p.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1p\`：

- `P1-launcher-hookmgr-split.diff`
- `tools/split_batch1p.py`、`tools/verify_batch1p.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 启动 Launcher，1.27、1.24.4、1.26 各起一次 war3：`hook.dll` 注入成功、安装段 0 失败、钩子个数与拆分前一致（走 `injectHookDll` / `callHookFunction` / `installAllHooks`）。
- `logs\hook_manager.log` 照常写出，标签不变。
- `Test-RoomFlow.ps1`；`Scripts\Start-AiGame.ps1 -Hero cm` 进局。
- 退出 Launcher 一次（走 `uninstallAllHooks`），无崩溃转储。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1p-launcher-hookmgr-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

**做完在本文件末尾加一节「## 完成说明」**，写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- 按进程名 / 按 PID 两套重载合并：本批只搬不改，可在 `DESIGN.md` 写建议。
- `SettingsManager_Paths.cpp`、`RoomManager_Players.cpp`：以后再排。
- `NetworkManager_Chat.cpp`、`NetworkManager_Ipc.cpp`、`NetworkManager_Responses_Message.cpp`、`ReplayManager_W3g.cpp`、`ClientManager_Rooms.cpp`：一个函数几百到上千行，要先拆函数内部，以后再排。
- `SettingsManager.cpp`、`NetworkManager.cpp`、`RoomManager.cpp`：用户常改，先不排。
- `AiControlManager.cpp`、`AiRemoteCommands.cpp`：用户正在改 AI，不排。

## 完成说明

已完成。基线 War3Launcher `main@f45da94`。主仓库没有改，没有提交，没有推送。

交付目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1p\`：

- `P1-launcher-hookmgr-split.diff`（46408 字节）
- `tools/split_batch1p.py`（8821 字节）、`tools/verify_batch1p.py`（15144 字节）
- `MOVE-CHECK.md`（2964 字节）、`DESIGN.md`（3206 字节）、`README.md`（3727 字节）

分析：`analyses/refactor-batch1p-launcher-hookmgr-split.md`（1408 字节）、`analyses/refactor-batch1p-launcher-hookmgr-split-mindmap.md`（849 字节）。

校验：37 个定义各出现一次，函数体差异 0，原行缺失 0，5 个段落标记各一次，字符串基线 193、拆分后 195（多出的两条是新文件 `LOG_TAG`），`HookManager.h` 未改。MSVC 32-bit Release 全量编出 `War3Launcher.exe`，三个本批源文件无新增警告。MinGW 32-bit Release 编出三个 `.obj`。干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 退出码 0。`split_batch1p.py` 重放与交付 diff 逐字节相同。实机清单留给审核人。

## Claude 复核（2026-12-19）

- 这次在本文件末尾写了「完成说明」。
- 在 `f45da94` 的干净副本上 `git apply --cached --check`、`git apply` 都通过；`_Remote` 末尾一个空行（无害）。`CMakeLists.txt` 只在主程序源文件列表 `managers/HookManager.cpp` 正下面加了 2 行（`_Exports` 在 `_Remote` 前）。
- 落位：保留文件 17 个（单例、构造析构、注入核心、检查函数、Hook DLL 注入）；`_Remote` 15 个（远程调用、远程钩子安装卸载与状态）；`_Exports` 5 个（远程导出表）；5 个段落标记跟着各自的函数走。与任务表一致。
- `LOG_TAG`：两个新文件各在 `#include` 之后放了一份逐字节相同的 `static const QString LOG_TAG = "hook_manager";`；3 个 obj 里各有一份 `Static` 的 `LOG_TAG`，日志标签不变。`_Exports.cpp` 结尾保持原文件的「`}` 后没有换行」。
- 搬移：37 个块逐字节各在一个文件，没有丢任何行；多出的只有头注释、空行、`#include` 和两行 `LOG_TAG`；字符串 193 → 195（多的就是两个 `"hook_manager"`）；3 个文件无 BOM、CRLF。我的检查脚本报的 1 处「守卫不一致」只是 `LOG_TAG` 这一行出现次数从 1 变 3，文件里没有条件编译。
- 编译：MSVC `/GL-` 单编原文件与 3 个新文件 0 警告；外部定义符号 103 = 3 个新 obj 的并集，没有 `HookManager` 成员被定义两次。MinGW 单编 3 个文件 0 警告。
- `split_batch1p.py` 在新的干净副本上重放，diff 与交付逐字节相同。扫描：没有密码、密钥或 IP。
- 结论：可以合入，待实机。
- 合入与实机（2026-12-19 07:47–07:58）：两份补丁一起应用，MSVC 全量 0 警告，MinGW 3 个 `.obj` 0 警告。1.27 / 1.26 / 1.24.4 各起一次 war3：`hook.dll` 注入成功，`hook_manager.log` 照常写出，远程调用 `initialize`、`installAllHooks` 都报执行成功，钩子个数与拆分前一致（98 / 97 / 98，0 失败）。RoomFlow 6/6、RoomCommands 25/25、HoldSlot 17/17、ReadyColor 7/7；`Start-AiGame -Hero cm` 进局。退出无 dump，GameConfig 不变。
