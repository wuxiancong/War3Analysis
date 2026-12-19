# Batch 6m 拆分设计文档（`DESIGN.md`）

- 任务：`M1` — 将 `War3Launcher/hooker/war3hook_offsets.cpp`（6,037 行）按子系统拆分为 5 个 `.cpp` 文件
- 基线：`War3Launcher main@108ca55`
- 原则：纯机械搬移、零可见行为变化、**不新建头文件**、不改 `war3hook_internal_offsets.h` / `war3hook.h`、不顺手修偏移表数值

---

## 1. 拆分方案与规模分布

原文件 `hooker/war3hook_offsets.cpp` 几乎全部是全局状态变量、各版本偏移表（`VersionOffsetTable`）、特征码表（`std::vector<std::string>`）及测试导出函数 `dumpAllOffsetsForTest()`。所有全局变量均已在 `hooker/war3hook_internal_offsets.h`（经 `war3hook_internal.h` 引入）中以 `extern` 声明，包括 `const` 表，因此跨 `.cpp` 搬移不改变链接性，无需新增任何头文件。

按顶层（`#if` 深度 0、括号深度 0）空行切分为 5 个文件后，单文件体量从 6,037 行降至 791–1,677 行：

| 文件 | 基线行区间 | 拆分后行数 | 命名空间作用域 `g_*` 定义数 | 职责内容 |
|---|---|---:|---:|---|
| `hooker/war3hook_offsets.cpp`（保留） | L1..1677 | 1,677 | 1,173（含 3 组 `#ifdef/#else` 分支） | 运行时偏移 `DWORD`、模块句柄与内存数据、日志路径、贴图/UI 状态表、Hook 字节码、Trampoline、寄存器/时间/主机/游戏变量、虚表与渲染地址、原始函数指针（含 `d3dx.dll` 块） |
| `hooker/war3hook_offsets_ui.cpp` | L1678..3021 | 1,348 | 117 | `// 版本偏移映射` 起：主菜单/战网大厅/登录/聊天/加入界面、各界面虚表与事件、局内聊天输入栏、镜头句柄、玩家动作入队、大厅新闻/热键/自定义游戏列表 |
| `hooker/war3hook_offsets_game.cpp` | L3022..4428 | 1,411 | 93（含 2 组 `#ifdef/#else` 分支） | `GameGetFirstVisibleIndex` 起：房间聊天、玩家进出、`GameNetEvent*`、镜头属性与缩放、JASS 变量与 Native 入口、`GxDevice`、提示信息 1–8、`Handle2Agent`、选中单位/小地图/盟友 Ping、按键码、`#ifndef DISABLED_DRAW` 渲染钩子 |
| `hooker/war3hook_offsets_net.cpp` | L4429..5250 | 826 | 55 | `GameMapFileSizeUnLimit_1` 起：地图大小/帧率/回放速度/光标/贴图句柄、`#ifndef DISABLED_HOOK` 网络路由/建房/广播/地图校验/全局对象/UI 绘制、用户名基址、`EnumWidgetsInRect`、`CheckRevision`、`Ws2_32*`、`Kernel32GetQueuedCompletionStatus`、`g_allowedServerIPs` |
| `hooker/war3hook_offsets_dump.cpp` | L5251..6037 | 791 | 0（仅函数 `dumpAllOffsetsForTest()`） | `#ifdef ENABLE_TEST_HOOKS` 整块（含块内 3 个 `#include` 与 `dumpAllOffsetsForTest()`） |

---

## 2. 静态初始化顺序安全性（SIOF 核验）

由于 `std::string` / `std::vector` / `std::map` 等全局变量属于动态初始化，跨编译单元（TU）拆分后不同 `.cpp` 之间的初始化顺序不再确定。本批严格核验以下两条：

1. **(a) 被搬全局初始化式自包含性**：经 `verify_batch6m.py`（Gate 7）全量扫描，`war3hook_offsets_ui.cpp`、`war3hook_offsets_game.cpp`、`war3hook_offsets_net.cpp` 中全部 263 个唯一 `g_*`（265 处定义，含 2 个 lambda 初始化的 `g_signForGameModifyInputKeyCodes_` 与 `g_signForGameNetEventCheckMapSize`）的初始化表达式均**零引用**任何其他 `g_*` 全局变量。
2. **(b) 其他 `hooker/*.cpp` 命名空间作用域依赖**：全量扫描 `hooker/` 目录下其余全部 `.cpp`（含保留的 `war3hook_offsets.cpp`），在命名空间作用域（大括号深度 0，排除 `extern` 前向声明）中**零引用**上述 263 个被搬全局变量；`REGISTER_CONTAINER(...)`（`war3hook_game.cpp`）位于函数 `registerGlobalVariables()` 内部，运行于 DLL 初始化阶段而非静态初始化阶段。

结论：本拆分**不存在**静态初始化顺序灾难（Static Initialization Order Fiasco, SIOF）风险。

---

## 3. `CMakeLists.txt` 变更边界

- 仅修改 `War3Hook` 目标块：在 `hooker/war3hook_offsets.cpp` 下按字母序新增 `war3hook_offsets_dump.cpp`、`war3hook_offsets_game.cpp`、`war3hook_offsets_net.cpp`、`war3hook_offsets_ui.cpp`。
- 完全不触碰主程序 `PROJECT_SOURCES` 与 `managers/`，与同期 Grok Batch 1l（`managers/GameManager.cpp` 拆分）零上下文冲突。

---

## 4. 实机验证清单（供 Claude 合入后执行）

1. **三版本注入与钩子安装验证**：
   - 分别启动 War3 **1.27**、**1.24.4**、**1.26** 各一次；
   - 检查启动器 / `hook.dll` 日志：钩子安装段均显示「全部成功」、**0 失败**，钩子个数与 `108ca55` 基线一致。
2. **`dumpAllOffsetsForTest()` 逐字节回归比对**：
   - 在 `ENABLE_TEST_HOOKS=ON` 构建下，于 **1.27**、**1.24.4**、**1.26** 三个版本分别导出偏移文件，与拆分前同版本导出结果逐字节比对（0 差异）。
3. **联机流程与退出稳定性**：
   - 运行 `War3Bot\test\scripts\Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`，局内发送一句 `say` 聊天；
   - 正常退出 Launcher，确认无崩溃转储（crash dump）。
