# Gemini 任务：重构 Batch 6a：四个巨型函数拆分（Launcher 协议日志 × 2 + War3Bot W3GS 收包 / 结算，零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-12
- 用户原话：「检查是否需要继续重构？Gemini 现在很闲，可以安排任务给它。」
- 延续 5c / 5d 风格：**纯机械、行为不变、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这四个

审查清单 RF-01 ~ RF-16（`analyses/war3-refactor-audit.md`）已全部经过 Batch 1 ~ 5d。剩下的结构债集中在几个超长函数，其中两个是 5b 明确推迟的（「`Client::handleW3GSPacket`（1,096 行）、`settleMatchResult`（335 行）的拆分：以后单独一轮」）：

| # | 仓库 | 函数 | 位置（基线） | 行数 | 结构 |
|---|---|---|---|---|---|
| L1 | War3Launcher | `logBNCSPacketDetails` | `hooker/war3hook_proto.cpp:316-5513` | ≈5,200 | `switch (protoId)`，126 个 `case` |
| L2 | War3Launcher | `logW3GSPacketDetails` | `hooker/war3hook_proto.cpp:5515-6864` | ≈1,350 | `switch`，71 个 `case` |
| B1 | War3Bot | `Client::handleW3GSPacket` | `src/client.cpp:805-1915` | ≈1,110 | `switch (id)`，12 个 `case`，其中 `W3GS_REQJOIN` 一个就 ≈450 行 |
| B2 | War3Bot | `Client::settleMatchResult` | `src/client.cpp:8312-8639` | ≈330 | 顺序流程 |

（行号是 Claude 在基线上量的，开工前自己再核一遍。）

## 基线

- War3Launcher `main@6b9b4bc`（已推送）。
- War3Bot `main@95d0a23`（已推送）。
- 两仓工作区里都有**别人的未提交改动**，不是你的、也不要带进补丁：Launcher 的 `hooker/war3hook_memhud.cpp`、`translations_new/*.ts`；War3Bot 的 `test/scripts/Check-ProtocolSync.ps1`、`updates/` 下的删除。用干净 worktree 从基线检出，别从主工作区复制文件。

## 硬性约束

- **只动**：Launcher `hooker/war3hook_proto.cpp`、新拆出的 `hooker/war3hook_proto_*.cpp`、`hooker/war3hook_internal_*.h`（如需声明）、`CMakeLists.txt`（加新文件）；War3Bot `src/client.cpp`、`src/client_w3gs.cpp`（或新文件 `src/client_w3gs_join.cpp` 等）、`include/client.h`（新私有成员声明）。War3Bot 的 `CMakeLists.txt` 用 `GLOB_RECURSE src/*.cpp`，新文件不用登记。
- **严禁改动**：`hooker/war3hook_ai*`、`hooker/war3hook_memhud.cpp`、`hooker/war3hook_ui.cpp`、`hooker/war3hook_lobby.cpp`、`hooker/war3hook_engine.cpp`、`hooker/war3hook_offsets.cpp`、`loader/`（Claude 正在这些文件里修旧版本 bug）；War3Bot 的 `test/`、`updates/`。
- 不碰 War3Launcher `stash@{0}`，不 `git stash`。
- **零可见行为变化**：日志文本（含树形前缀 `├─ │ └─`、emoji、空格、换行）、日志写入顺序与目标文件、协议字节、回包、指令回复、状态迁移、信号发射顺序一律不变。做不到「完全一致」的地方不要硬改，写进 `DESIGN.md` 的「未合并项」交给 Claude 决定。
- 不做「顺手修复」：看到疑似 bug 只记进 `DESIGN.md`，不改。
- 安全相关（签名密钥、6120 鉴权、`bindemail`）不碰；补丁与文档里不得出现任何密钥 / 口令原文。
- 本机内存很小（约 0.8 GB 可用）：编译用 `-j2`，worktree 用 sparse checkout；`git worktree add` 曾因内存不足失败过，失败就换浅检出（`git clone --no-checkout --filter=blob:none` 本地仓再 sparse）。临时目录放 `C:\War3Build\b6a`，结束删除。

## 要做的

### L1：`logBNCSPacketDetails` 拆分

1. 整个函数原样移到新文件 `hooker/war3hook_proto_bncs.cpp`（`#ifdef ENABLED_LOG` 等预处理块照搬）。
2. 每个 `case`（或几个共用一段代码的 `case` 组）抽成 `static std::string logBNCS_<SID名>(const unsigned char *buf, int len, bool isClientToServer, const wchar_t *logPath)` 一类的文件内静态函数；`switch` 只剩分发。函数需要的局部变量（`case` 之前声明的、`switch` 之后用的）按值 / 引用传参，**不新增全局变量**。
3. `case` 里的 `break` / `return` / 落空（fall-through）语义必须一一保留；有 fall-through 的组不要拆开，整组放一个函数并在 `DESIGN.md` 注明。
4. 返回值（`std::string`）的拼接顺序与原来逐字节相同。

### L2：`logW3GSPacketDetails` 拆分

同 L1，移到 `hooker/war3hook_proto_w3gs.cpp`，按 `case` 抽 `static` 函数。

### B1：`Client::handleW3GSPacket` 拆分

1. 每个 `case` 抽成 `Client` 的私有成员 `void handleW3GS_<名字>(QTcpSocket *socket, const QByteArray &payload)`（需要 `id` 的再传 `id`），声明进 `include/client.h` 的 private 段，紧挨 `handleW3GSPacket`。
2. `W3GS_REQJOIN`（≈450 行）再按它内部已有的阶段（校验 → 分配槽位 → 回包 / 广播 …，以代码里的注释分段为准）拆 2 ~ 4 个私有成员；拆不干净就整体保留一个函数，别硬拆。
3. 新函数放到 `src/client_w3gs.cpp`（已有 391 行，同主题）；REQJOIN 那组放 `src/client_w3gs_join.cpp`。
4. `case` 前的公共前置代码（取 `PlayerData`、长度检查等）和 `switch` 后的公共收尾，保持在 `handleW3GSPacket` 里，执行顺序不变；某个 `case` 里提前 `return` 跳过收尾的，拆出后要用返回值（`bool` 继续 / 停止）保留同样的跳过语义，并在 `DESIGN.md` 列出这些位置。
5. 锁、`QPointer` / 裸指针生命周期、`deleteLater`、信号发射位置与原来一一对应（Batch 2 的跨线程修复刚做完，这里尤其不能挪动顺序）。

### B2：`Client::settleMatchResult` 拆分

按函数内已有的阶段（收集玩家 → 计算胜负 / 分数 → 写库 → 发结果包 / 广播 …，以注释分段为准）抽 3 ~ 5 个私有成员，`settleMatchResult` 只剩顺序调用。中间数据用一个文件内 `struct`（或现有类型）在步骤间传递，不加成员变量。

## 校验（每步）

- 每个 diff 单独应用后编译通过：
  - Launcher：`War3Hook`（`hook.dll`）+ `War3Launcher`，`ENABLE_TEST_HOOKS=ON`；最后 `ON` / `OFF` 双配置全叠编译通过。用 MSVC 目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release` 的配置方式，在你自己的临时构建目录里编，别占主仓库构建目录。**`ENABLED_LOG` 开关两种状态都要能编**（`logBNCS*` 全在 `#ifdef ENABLED_LOG` 里）。
  - War3Bot：完整编译通过。
- 0 error、0 新增 warning。
- 在干净基线上按顺序 `git apply` 全部通过。
- **行为等价证明**（照 5d 的做法）：
  - 写一个脚本，把拆分前后的函数体做「语句多重集」比对：去掉缩进、去掉新加的函数头 / 调用行 / 花括号后，原有语句一条不多一条不少；把差异逐条列在 `DESIGN.md`。
  - L1 / L2：再做一个「日志串比对」：从基线源码里抽出全部宽 / 窄字符串字面量，拆分后同一组字面量必须一字不差全部存在、个数相同。
  - 不跑实机测试（不启动 / 停止 bnetd、War3Bot、War3Launcher、war3）；需要实机验证的点写进 `DESIGN.md`，留给 Claude。

## 交付

- `D:\Qt\workspace\War3Analysis\patches\refactor-batch6a\`：
  - `L1-proto-bncs.diff`、`L2-proto-w3gs.diff`（基于 Launcher `6b9b4bc`，按序可应用）；
  - `B1-handle-w3gs.diff`、`B2-settle-match.diff`（基于 War3Bot `95d0a23`，按序可应用）；
  - `README.md`：应用顺序、编译命令、各步编译结果；
  - `DESIGN.md`：拆分映射表（原 `case` / 原行号 → 新函数 / 新文件）、fall-through 与提前 `return` 清单、等价比对脚本及输出摘要、未合并项、疑似 bug 记录。
  - 等价比对脚本本身也放这个目录。
- 本任务文件末尾追加「完成说明」：一句话结论 + 交付清单 + 已核对的基线。
- 清理：`C:\War3Build\b6a` 删除；敏感串扫描命中 0；两个主仓库工作区、Launcher `stash@{0}` 未被改动。

## 不在本批（后续再排）

- QML 巨型文件：Launcher `components/SettingsComponent.qml`（10,046 行，4a 只拆了第一页）其余设置页；War3Bot `main.qml`（9,285 行）的监控 / 房间子页。→ 预定 Batch 6b。
- `war3hook_lobby.cpp`（6,078 行）、`war3hook_ui.cpp`（5,701 行）的拆分：Claude 还在这两个文件里修旧版本 bug，等修完再排。
- 打野 / 对线 AI 文件（`war3hook_ai*`）：另有会话在改，不排。

## 完成说明

四个巨型函数（`logBNCSPacketDetails`、`logW3GSPacketDetails`、`Client::handleW3GSPacket`、`Client::settleMatchResult`）已全部完成零可见行为变化的机械拆分，四份补丁在干净基线上按序 `git apply` 与全量编译（0 error / 0 新增 warning）及字符串/语句双维度等价验证均已通过。

- **已核对基线**：
  - `War3Launcher`：`6b9b4bc`（L1 → L2 按序 `git apply` 通过；`ENABLE_TEST_HOOKS=ON` 与 `OFF` 双配置编译 `War3Hook` + `War3Launcher` 通过；`ENABLED_LOG` 关闭下三份 proto TU 独立编译通过，未改动的 `war3hook_process.cpp` 既有问题已记录于 `DESIGN.md`）
  - `War3Bot`：`95d0a23`（B1 → B2 按序 `git apply` 通过；Release 全量编译 `War3Bot` 通过）
- **交付清单**（`D:\Qt\workspace\War3Analysis\patches\refactor-batch6a\`）：
  - `L1-proto-bncs.diff`（524,180 B）
  - `L2-proto-w3gs.diff`（151,293 B）
  - `B1-handle-w3gs.diff`（113,713 B）
  - `B2-settle-match.diff`（5,981 B）
  - `tools/verify_batch6a.py`（5,637 B）
  - `DESIGN.md`（13,743 B）
  - `README.md`（4,500 B）
- **清理与安全核验**：`C:\War3Build\b6a` 已删除（不存在）；交付物敏感串扫描命中 0；主仓库工作区与 `War3Launcher stash@{0}` 未被改动。
