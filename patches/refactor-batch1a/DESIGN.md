# Refactor Grok Batch 1a — 设计说明 (`DESIGN.md`)

- **批次**：War3Bot `src/client.cpp` 按职责拆成四个实现文件，零可见行为变化
- **基线**：`War3Bot main@ab912b7`
- **不改**：`War3Launcher`、`include/client.h`、已有 `client_bncs.cpp` / `client_slots.cpp` / `client_w3gs.cpp` / `client_w3gs_join.cpp`

## 1. 模块划分

| 新文件 | 职责 |
|---|---|
| `src/client_match.cpp` | 玩家动作解析与分类、对局动作日志、实时战况 JSON / DotA 同步、对局结算六段流水线 |
| `src/client_auth.cpp` | BNCS 认证、SRP3 登录、旧版 Hash、建号、进频道、房间列表解析 |
| `src/client_chat.cpp` | 房内聊天命令、消息转发、欢迎/加载公告、进房离房播报、文本着色与命令提取 |
| `src/client_room.cpp` | 房间生命周期与开局、槽位初始化/交换/查询、匹配名单、开局条件与白名单 |

`src/client.cpp` 留下构造与析构、连接与收发分发、地图下载、各类 Tick、UDP/平台包、端口与网卡、调试 dump，以及 `commandNeedInRoom` / `commandNeedIsHost`。

## 2. 共享内部符号

没有新建 `src/client_internal.h`，也没有改 `include/client.h`。

- `COLOR_*` 与 `FONT_SIZE` 只被聊天函数引用，定义随 F3 进入 `client_chat.cpp`，仍是文件作用域 `const`。`COLOR_YELLOW` 与 `COLOR_BLUE` 在基线中没有调用点，为了不把同一组颜色表拆成两半，跟有引用的常量一起搬走。
- 文件顶部匿名命名空间里的 `monotonicMilliseconds` 和 ping 超时常量仍被留在 `client.cpp` 的心跳/同步代码使用，留在原处。
- `normalizeLadderMode`、`isEligibleLadderMode` 只被结算函数使用，随 F1 区段进入 `client_match.cpp` 的匿名命名空间。
- `struct Client::MatchSettlementContext` 的完整定义原来就在 cpp 里，头文件只有前置声明。定义随结算函数进入 `client_match.cpp`。

跨 TU 调用的都是已经在 `client.h` 里声明的成员函数，不需要在 cpp 之间写 `extern`。

## 3. 头文件

`include/client.h` **零改动**。

每个新 cpp 第一行是 `#include "client.h"`，然后只包含该文件实际用到的项目头、Qt 头和标准库头。`client.cpp` 顶部原有 include 原样保留，没有顺手删掉「搬走之后可能多余」的头。

编译时补上的、初始扫描漏掉的头：

- `client_auth.cpp`：`bnethash.h`（`t_hash` / `bnet_hash`）、`<algorithm>`（`std::reverse`）、`<string>`（`std::wstring`）
- `client_chat.cpp`：`<QTextCodec>`（`QTextCodec` 在 `client.h` 里不是完整类型）

`CMakeLists.txt` 已有 `file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "src/*.cpp")`。F2 编译日志出现 `GLOB mismatch` 后自动重新配置，四个新 cpp 都被收进目标，无需手改 CMake。

## 4. 未搬移项

近似行号区间里、但不在本批名单中的函数留在 `client.cpp`：

- 游戏数据段：`gameVisibleName`、`playerInfoPacket`、`broadcastRenamedPlayer`、`broadcastPacket`、`sendHandshakeSequence`
- 槽位/玩家段：`getDotaPlayerNameMap`、`getPlayers`、`captureLaunchSnapshot`

`commandNeedInRoom` / `commandNeedIsHost` 必须留在 `src/client.cpp`。`Check-RoomCommandSync.ps1` 默认读这个路径；本批用 `-BotClientCpp` 指向拆分后的 `client.cpp`，输出 `COMMAND_NEED_IN_ROOM SYNC OK (23 commands)`。

## 5. 疑似 bug（原样保留，未改）

1. **`createAccount` / `sendLoginRequest` 的用户名长度**：`writeRawData` 的字节数用的是 `QString::length()`，数据却是 `toLatin1()` 或 `toUtf8()`（建号路径还先做了 `toLower().trimmed()`）。非 ASCII 名字或 trim 之后，长度可能和实际字节数不一致。
2. **`createGame` 的后台哈希**：`QtConcurrent::run` 捕获 `this`，在工作线程调用 `m_war3Map.load`。地图对象是否允许跨线程使用，本批没有改。
3. **`settleMatchResult` 的提前置位**：`m_matchSettled = true` 写在天梯模式资格判断之前。非正规模式直接 return 后，同一局不会再补结算。
4. **`sendPrivateMessageToSelf` 的参数名**是 `slefPid`，调用点与声明一致，保持原拼写。
5. **结算上报**：环境变量和 ini 都没有密钥时，`reportMatchSettlementToApi` 使用源码里的内置回退口令。本批只原样搬移，文档不摘录原文。
6. **`createAccount` 的 verifier**：注释写明按明文口令字节填充，日志文案却写成 Password Hash。行为未改。

## 6. 需要审核人实机验证的点

合入后执行。任一项不通过则整批不合入。本批没有启动 bnetd、War3Bot、War3Launcher 或 war3。

- 静态检查：`Check-ProtocolSync.ps1`、`Check-RoomCommandSync.ps1`
- 房间与槽位：`Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-HoldSlot.ps1`、`Test-ReadyColor.ps1`、`Test-ReplaceSlot.ps1`、`Test-RoomAccess.ps1`
- 客户端与对局：`Test-StateRefactor.ps1`、`Test-Batch3b.ps1`、`Test-ChatTranslate.ps1`、`Test-ChatTranslateSend.ps1`
- 匹配与安全：`Test-Matchmaking.ps1`、`Test-Party.ps1`、`Test-SessionSecurity.ps1`

重点看：登录（旧 Hash 与 SRP3）、建号、进频道、建房/改房/倒计时/开局、槽位交换与准备颜色、房内聊天与进房离房公告、对局动作日志与结算上报。
