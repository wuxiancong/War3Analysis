# Gemini 任务：War3Launcher + War3Bot 房间 / 游戏 / 玩家状态管理 —— 全量清点（只出报告，不改代码）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-07
- 用户原话：「你先看看我的War3Launcher和War3Bot对于房间状态，游戏状态，玩家状态的管理是否合理，要不你和Gemini一起重构这些代码好吗？刚才的问题明显是状态管理出现了问题！」

## 背景

先读 Claude 的初稿：`D:\Qt\workspace\War3Analysis\analyses\war3-room-game-player-state-review.md`。

触发问题：房主在房间里改设置（`/roomset`），被 Bot 回 `ERR_GAME_STARTED` 拒绝。原因是 `Bot::isUnderway()` 也包含 `Waiting` 状态，详见初稿第 0 节。

接下来要分阶段重构（初稿第 4 节）。**重构之前需要一份完整、精确到行的清单**，这是你的部分。

## 红线

- **只读**：不准修改 `D:\Qt\workspace\War3Launcher`、`D:\Qt\workspace\War3Bot` 下任何文件，不准编译、不准启动任何程序、不准 git 操作（`git log` / `git blame` / `git show` 这类只读命令可以）。
- 工作区有其他 agent 的未提交改动（斧王打野相关），当作现状读即可。
- 结论必须带 `文件:行号`；推测要标「推测」，不要写成事实。
- 报告保存为 `D:\Qt\workspace\War3Analysis\analyses\war3-state-inventory.md`。文件头写模型、目的、时间。

## 要交的内容

### A. War3Bot（`src/`、`include/`）

1. **`BotState` 迁移表**：所有 `setState(...)` / `state =` 写点，列出文件:行号、所在函数、运行线程（BotManager 线程还是 Client 线程）、触发事件、from → to。画出实际的状态图，标出代码能到达、但语义上不该有的迁移。
2. **谓词核对**：`isUnderway()`、`isOccupied()`，以及所有手写的 `state == ... || state == ...` 组合，逐一列出。说明调用点想表达的语义（「已开局」「被占用」「可接受指令」……），以及当前实现是否相符。
3. **映射表清单**：`m_ownerClientIdToBot`、`m_ownerHostNameToBot`、`m_memberClientIdToBot`、`m_memberUserNameToBot`、`m_roomNameToBot`、`m_ownerClientIdToClient`，以及 `Client` 侧收到的副本（`memberClientIdMapChanged` 等信号）。每个 insert / remove 列出：文件:行号、是否持锁、remove 前是否校验值仍指向本 bot。
4. **`PlayerState`**（NetManager）：所有 `setPlayerState` / `unlockPlayerCreating` 写点及迁移，以及它和成员映射可能出现的不一致。
5. **竞态时序**，至少分析以下场景，每个场景按事件顺序写出各表、各状态的值：
   - (a) 房主在对局中 killgame 或 `/leave`，20 秒内重新 `/host` 同名房间。
   - (b) 房主 `/roomset` 改名，同时有成员 `/join` 旧名字。
   - (c) 同一账号两个客户端（不同 clientId）。
   - (d) 房主断线（TCP 断开），没有发 `/leave`。
6. 指令路由 `onBotCommandReceived`（约 3820）：逐条列出每个指令应该按「房主」「成员」还是「房名」找房间，以及当前的实际做法。

### B. War3Launcher（`managers/`、`functions/`、`components/`）

1. **布尔状态写点表**：`RoomManager` 的 `m_isCreating / m_isJoining / m_isInRoom / m_isInGame / m_isOnHost / m_isCreateProcessing / m_isGameRunning / m_isWar3Exiting / m_isLaunchFailed / m_isEditingSettings`，以及 `RoomLaunchState` 的 4 个字段。每个写点列出文件:行号、函数、线程、触发事件、写入值；包括 QML 里的写点（`RoomComponent.qml` 等）。
2. **NetworkManager 的按房名 GameState 表**：`setGameState` / `clearGameState` / `gameState` 的所有读写，以及它和 RoomManager 各个 bool 的对应关系。
3. **重复状态**：`NetworkManager::m_isLaunchProtecting` 和 `IpcManager::m_isLaunchProtecting`，以及其他同一事实存了多份的地方。
4. **能到达的非法组合**：例如 `isInGame && !isInRoom`、`isLaunching && isEditingSettings`、`isOnHost && !isInRoom`。给出能到达它的事件序列。
5. **乐观更新**：所有「先改本地、再发服务端指令」的地方（`/roomset`、`/host`、`/join`、`/swap` 等）。说明服务端拒绝时本地是否回滚，没回滚的后果是什么。
6. **按房名匹配**：所有用房名判断「是不是我的房间」的地方，以及房名会变化时（`/roomset`、同名重建）的后果。

### C. 协议（`War3Launcher/Protocol.h`，与 Bot 共用）

1. 列出所有携带 `roomName` 的包和消息，标明方向（C→S 或 S→C）。
2. 如果引入 `roomId`（初稿建议 `botId<<16 | generation`），列出需要改的包、两端的读写点，以及兼容策略（版本号、旧客户端怎么处理）。

### D. 对重构草案的意见

针对初稿第 4 节的阶段 0–3：

- 认为不对、遗漏或顺序不当的地方，写出理由；
- 每个阶段估计影响的文件数和函数数，以及风险最高的点。

## 输出格式

- 表格为主，每行带 `文件:行号`。
- 末尾附「问题清单」，按严重度排序（会导致功能失效 > 会导致状态不一致 > 代码坏味道），每条一句话加位置。
