# Batch 6k 拆分设计文档（`DESIGN.md`）

- 任务：`K1` — 将 `War3Launcher/hooker/war3hook_proto_bncs.cpp`（6,477 行）按 BNCS（`0xFF`）协议包号区间拆分为 5 个 `.cpp` 与 1 个内部头文件 `hooker/war3hook_internal_bncs.h`
- 基线：`War3Launcher main@4099613`
- 原则：纯机械搬移、零可见行为变化、不改公共头 `war3hook.h`、不顺手修逻辑

---

## 1. 拆分方案与规模分布

原文件 `hooker/war3hook_proto_bncs.cpp` 全部位于 `#ifdef ENABLED_LOG … #endif` 守卫内，包含 106 个按包号升序排列的 `static void logBNCS_0xNN_*` 解析函数与末尾 1 个 `logBNCSPacketDetails` 分派器，无任何文件级静态变量或匿名命名空间。按包号区间切分后，单个文件体量从 6,477 行降至 1,047–1,645 行：

| 文件 | 协议区间与职责 | 函数数 | 拆分后行数 |
|---|---|---:|---:|
| `hooker/war3hook_proto_bncs.cpp`（保留） | `0x00..0x1C` 心跳、广播、游戏列表、聊天、频道、广告 + `logBNCSPacketDetails` 分派器 | 24（`static`）+ 1 分派器 | 1,645 |
| `hooker/war3hook_proto_bncs_logon.cpp` | `0x1D..0x36` 旧版登录、Cookie、用户数据、天梯、CD-Key、文件时间、Realm 查询 | 26 | 1,426 |
| `hooker/war3hook_proto_bncs_realm.cpp` | `0x37..0x4E` `LOGONRESPONSE2`、`LOGONREALMEX`、`WARCRAFTGENERAL`、新闻、Work 系列、锦标赛 | 18 | 1,192 |
| `hooker/war3hook_proto_bncs_auth.cpp` | `0x50..0x60` `AUTH_*`、邮箱/密码、换产品、崩溃报告、Warden、玩家搜索 | 16 | 1,047 |
| `hooker/war3hook_proto_bncs_social.cpp` | `0x65..0x81` 好友与战队系统 | 22 | 1,196 |
| `hooker/war3hook_internal_bncs.h`（新增） | 82 个跨编译单元 `logBNCS_*` 函数声明（包在 `#ifdef ENABLED_LOG` 内，分 4 组标注归属文件） | 82 声明 | 98 |

### 1.1 函数计数核对说明

- 全文件实际共有 **106** 个 `logBNCS_0xNN_*` 函数（`24 + 26 + 18 + 16 + 22 = 106`），其中留在原文件 24 个（保持 `static`），搬入 4 个新文件 **82** 个（去掉 `static` 并在 `war3hook_internal_bncs.h` 声明）。
- 任务书正文规则 2 处口头写作「84 个」，系初稿笔误；任务书自身的拆分表明细（`26 + 18 + 16 + 22`）及基线源码均精确为 **82** 个。
- 全仓库 `grep` 已确认 `logBNCS_` 仅出现于 `war3hook_proto_bncs.cpp`（106 处定义 + 106 处分派器调用），零符号冲突风险。

### 1.2 `CMakeLists.txt` 变更边界

- 仅修改 `War3Hook` 目标块：
  - 头文件列表在 `hooker/war3hook_internal_lobby.h` 后加入 `hooker/war3hook_internal_bncs.h`；
  - 源文件列表在 `hooker/war3hook_proto_bncs.cpp` 后按字母序加入 4 个新 `.cpp`（`auth` / `logon` / `realm` / `social`）。
- 完全不触碰主程序 `PROJECT_SOURCES` 及 `managers/`，与同期 Grok Batch 1j（`managers/ClientManager.cpp` 拆分）零上下文冲突。

---

## 2. 后续重构可行性分析：106 个 `logBNCS_*` 函数的去重与表驱动

> 本批严格执行零行为变化，未对函数体做任何样板抽取；以下分析供后续批次决策参考。

### 2.1 现有样板特征

1. **统一函数签名**：全部 106 个函数共享完全相同的 6 参数签名：
   ```cpp
   void fn(unsigned char protoId, const unsigned char *buf, int len,
           bool isClientToServer, const wchar_t *logPath, std::string &packetName)
   ```
2. **高频重复样板**：
   - 几乎每个函数开头均重复 `(void)protoId;`、`packetName = "SID_...";`、以及 `isClientToServer` / `len >= N` 分支检查；
   - 超过半数函数手工编写小端 `uint32_t` / `uint16_t` 偏移读取（`buf[offset] | (buf[offset+1] << 8) ...`）与 `null`-terminated 字符串扫描，且部分函数在局部使用重复的 `snprintf` + `writeLog` 树形格式（`├─` / `│` / `└─`）。
3. **分派器现状**：`logBNCSPacketDetails` 是 106 个连续 `case 0xNN: logBNCS_0xNN_...(...); break;`。

### 2.2 可行方案对比

| 方案 | 做法 | 预估收益 | 风险与代价 | 建议 |
|---|---|---|---|---|
| **方案 A：函数指针分派表** | 用 `using BncsLogFn = void(*)(...);` + `static const BncsLogFn kHandlers[256]` 替代 106 个 `case` | `logBNCSPacketDetails` 从 ~115 行缩至 ~20 行；新增包只需注册表项 | 需保证 `protoId` 越界安全（`unsigned char` 天然 0..255），不影响单包日志格式 | **推荐（低风险）**，可作为后续小批次独立提交 |
| **方案 B：轻量级 `PacketReader` 辅助类 + 声明宏** | 引入 `BncsReader(buf, len)` 提供 `readU8/U16/U32/readCStr/remaining()`，并用 `DEFINE_BNCS_HANDLER(id, name)` 宏统一签名与 `packetName` 赋值 | 可消除约 30%–40% 的手写偏移累加、长度判断和 `(void)` 样板（预计减少 ~1,800–2,200 行），同时统一越界保护 | 改动触及 106 个函数体，**无法再用逐字节/行多重集校验**，必须依赖协议抓包回归测试（逐包比对日志输出） | **中长期可选**，建议先建立离线回放单测（喂入合成/脱敏包字节流比对日志）后再推进 |
| **方案 C：纯数据驱动（声明式字段描述表）** | 用结构体数组描述每个包的字段类型与名称，统一解释器打印 | 对简单定长包极精简 | `SID_GETADVLISTEX`、`SID_WARCRAFTGENERAL`、`SID_WARDEN`、`SID_CLAN*` 等存在多层变长数组、子命令分派与条件字段，强行表驱动反而会引入复杂 DSL | **不推荐**，仅适合简单定长包，复杂包仍需手写解析函数 |

### 2.3 建议落地顺序

1. 短期：保持当前 5 文件结构，优先完成同构文件 `war3hook_proto_w3gs.cpp`（2,118 行）拆分。
2. 中期：为 `logBNCSPacketDetails` 补充一组最小离线单测（覆盖典型定长/变长包）后，再落地「方案 A（分派表）+ 方案 B（`BncsReader`）」。

---

## 3. 实机验证清单（供 Claude 合入后执行）

1. **三版本注入与钩子安装验证**：
   - 分别启动 War3 **1.27**、**1.24.4**、**1.26** 各一次；
   - 检查启动器 / `hook.dll` 日志：钩子安装段均显示「全部成功」、**0 失败**（与 `4099613` 基线一致）。
2. **BNCS 协议日志回归比对**：
   - 依次执行登录、进大厅、建房 / 进房、频道与房间聊天（可运行 `War3Bot\test\scripts\Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`）；
   - 检查 BNCS 协议日志，确认关键包名与字段解析行均正常输出：
     - `SID_AUTH_INFO`（`war3hook_proto_bncs_auth.cpp`）
     - `SID_ENTERCHAT`、`SID_CHATEVENT`、`SID_GETADVLISTEX`（`war3hook_proto_bncs.cpp`）
     - `SID_LOGONREALMEX` / `SID_WARCRAFTGENERAL`（`war3hook_proto_bncs_realm.cpp`）
     - `SID_FRIENDSLIST`（`war3hook_proto_bncs_social.cpp`）
     - `SID_PING` / `SID_NOTIFYJOIN`（`war3hook_proto_bncs_logon.cpp`）
   - 与拆分前同流程日志逐行比对包名与字段名结构（脱敏，不记录账号/密钥等字段值），确认零差异。
