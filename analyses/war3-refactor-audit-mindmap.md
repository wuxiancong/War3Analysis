# War3Launcher + War3Bot 综合代码重构审查导图

- **分析模型**：Gemini 4 Neon (Medium)
- **分析目的**：配套 [war3-refactor-audit.md](file:///D:/Qt/workspace/War3Analysis/analyses/war3-refactor-audit.md) 的结构化思维导图与分批执行路线图。
- **命名方式**：按 `war3-analysis-save.md` 规则，导图 `war3-refactor-audit-mindmap.md`。
- **分析时间**：2026-12-08
- **基线提交**：`War3Bot main@44373f6` / `War3Launcher master@45f6a9a`

---

## 分批执行路线图

```mermaid
flowchart LR
    B1["Batch 1: 止血与防漂移<br/>RF-04 / RF-07 / RF-10 / RF-11"] --> B2["Batch 2: War3Bot 跨线程根治<br/>RF-01 -> RF-02 -> RF-03 (BotMirror)"]
    B2 --> B3["Batch 3: 协议清理与状态收口<br/>RF-05 / RF-12 / RF-14"]
    B3 --> B4["Batch 4: 巨型文件首批拆分与去重<br/>RF-06(Step 1) / RF-08 / RF-09"]
    B4 --> B5["Batch 5: 工程债与死代码清理<br/>RF-15 / RF-16 / RF-13"]
```

---

## 全景审查导图（R1–R7）

- **War3Launcher + War3Bot 重构审查（16 项：6 P0 / 9 P1 / 1 P2）**
  - **R1. War3Bot 跨线程安全（头号重点）**
    - **[P0] RF-01 直调工作线程 `Client` 方法与 Socket**
      - `netmanager.cpp:1988, 2004` `relayPlayerMessage` 跨线程写玩家 Socket
      - `war3bot.cpp:1466` 直调 `onClientUpdateGameList` 写 BNCS Socket
      - `war3bot.cpp:335, 533, 1090` `getListenAddr(false)` 跨线程改写成员
      - `isConnected` / `getListenPort` / `getRamUsageString` / `getClientIdsInRoom` 无锁读容器与 Socket
    - **[P0] RF-02 主线程直接写 `Bot` 可变字段**
      - `botmanager.cpp:2562-2565` 直接写 `bot->gameCreateInfo.*`（`QString` 竞争）
      - `botmanager.cpp:4131, 4141, 4165, 4180` 并发写 3 个调度时间戳
    - **[P0] RF-03 无锁读 `Bot` 与 7 类逻辑竞态 → 统一 `BotMirror` 架构**
      - 60+ 处无锁读 `bot->state` / `gameCreateInfo` / `pendingTask`
      - 7 类逻辑竞态：派单 / 幽灵清理 / 游戏列表对账 / `/unhost`+`/roomset` / 幽灵会话 / 掉线重连 / 冷却清零
      - 统一方案：主线程独占 `BotMirror` 快照表 + 工作线程带代次快照推送
    - **无害（已同步/不可变）**
      - `id` / `userName` / `passWord` / `assignedThreadName` / `std::atomic roomGeneration` / `BlockingQueuedConnection`
  - **R2. 协议重复与 `0x02` 遗留**
    - **[P0] RF-04 双份 `protocol.h` 已发生漂移**
      - `War3Launcher/Protocol.h` 缺失 `LSC_CHECK_DISK_SPACE=14`、`LSC_ERR_DISK_SPACE_LOW=108`
      - `MatchPlayerResultWire` / `SCMatchResultPacket` 缺 `static_assert`
      - 建议：短期同步 + 构建期 SHA-256 门禁，长期抽共享协议目录
    - **[P1] RF-05 `0x02` 后残留旧端兼容分支**
      - `kCSPreJoinRoomPacketBaseSize` 可选密码旧路径
      - `botmanager.cpp:3947` `roomId == 0` 绕过代次校验
      - `CSRoomPingPacket` `union` 旧字段别名、`war3hook_ipc.cpp:1892` `// 0x01` 注释
  - **R3. 巨型文件与巨型函数**
    - **≥ 300 行函数清单**：War3Bot 10 个（最长 `MatchStatsProvider::loadMatch` 2,751 行）；War3Launcher 24 个（最长 `logBNCSPacketDetails` 5,198 行）
    - **[P1] RF-06 5 个核心巨型文件渐进拆分路线**
      - `SettingsComponent.qml`（首选第一步：按 7 个 `Component` 抽子页）
      - `NetworkManager.cpp`（第一步：拆 `_Turn.cpp` 与 `_Ipc.cpp`）
      - `War3Bot/src/client.cpp`（第一步：拆 `client_w3gs_codec.cpp` 与 `client_bncs.cpp`）
      - `RoomComponent.qml`（第一步：抽 `FloatingPulseButton.qml` 与 `CreateRoomDialog.qml`）
      - `War3Bot/main.qml`（第一步：抽 `DarkModalDialog.qml` 与监控/房间子页）
  - **R4. 重复代码与可合并逻辑**
    - **[P0] RF-07 平台封包/CRC16/SHA-256 4 处重复 + 内联密钥**
      - `War3Bot/src/client.cpp:3293` 内联重复签名密钥，未复用 `NetManager::getAppSecret()`
      - 建议：统一 `PlatformCodec::buildPacket/verifyPacket`
    - **[P1] RF-08 协议与辅助样板重复**
      - `S_C_ERROR`/`SCMessagePacket` 构造 35+ 处
      - `isPrivateOrLocalIp` 3 份、`commandNeedInRoom` 2 份
      - W3GS 变长构包器 9 份（`W3GSWriter`）、手拼树形日志 2,452 行（`LogTreeBuilder`）
    - **[P1] RF-09 广播槽 O(N) 唤醒与 UI/设置样板**
      - `client.cpp` 23 个 `onClient*` 广播槽全员过滤 → `QMetaObject::invokeMethod` 定向派发
      - `SettingsManager.cpp` 81 个 setter → 表驱动元数据
      - QML 重复脉冲按钮（6 处）与暗色模态框（5 处）
  - **R5. 状态与生命周期**
    - **[P0] RF-10 War3Bot 池集合清理不完整与 `BotState` 漏洞**
      - `cleanup()` 漏清 `m_droppedBotIds`/`m_manualOfflineBotIds` → 重启后 `botId=1` 碰撞
      - `onBotDestroyed()` 只清 `m_bots`；`onBotStateChanged()` 早退漏清理且漏 `BotState::Loading`
      - 建议：统一 `purgeBotFromAllPools()`
    - **[P0] RF-11 永久失败掉线 Bot 无限占用在途容量（§13.2）**
      - `onBotAuthenticationFailed` 未移出 `m_droppedBotIds`；`reconnectToHost` 无重试上限
      - 建议：认证失败立即移入 `m_quarantinedBotIds` 并补池 + 带全服断网风暴保护的重试上限
    - **[P1] RF-12 War3Launcher `RoomPhase` 之外 11 组重叠 Bool**
      - 应折叠：双份 `m_isLaunchProtecting`、`m_isCreateProcessing` + 建房校验、`m_launchState` + `m_isLaunchFailed`、`m_isGameRunning` + `m_isWar3Exiting`、切服 3 bool、`m_deferLaunchErrors`、`AiControlManager` 7 守卫、`m_isRegistering`
      - 保持正交：UI 弹窗态、地图/网络环境态、传输缓存、会话配置
  - **R6. 死代码与过时注释**
    - **已确认 0 处**：`switch` 首 `case` 前不可达语句、`#if 0`、`if (false)`、`TODO`/`FIXME`
    - **[P2] RF-13 清理清单**
      - `war3hook_overlay.cpp:1148-1160` 5 处 `return` 后 `break`
      - 3 段大块注释代码（`war3hook.h:6-36`、`netmanager.cpp:3987-4013`、`ClientManager.cpp:216-242`）
      - 15 个无调用者 `Q_INVOKABLE`/信号、13 处过时“阶段 N”/临时注释
  - **R7. 其他工程债**
    - **[P1] RF-14 6 条测试专用 RC 命令编入 Release**
      - `probe`/`testfault`/`uileave`/`testlaunch`/`testdetect`/`testinject` → `ENABLE_TEST_HOOKS` 编译隔离
    - **[P1] RF-15 配置源分散、魔数与错误处理不统一**
      - `War3Bot` 4 套 `war3bot.ini` 探测 / 25+ 临时 `QSettings` → 单例 `BotConfig`
      - `War3Launcher` 5 处绕过 `SettingsManager` 直读 INI；端口/超时/进度魔数收敛
    - **[P1] RF-16 非 AI Hooker 基础层结构债**
      - `Code:305` 无超时看门狗开环启动（优先修：单阶段超时 + 还原 `ret4` 虚表 + `LSC_ERR_TIMEOUT`）
      - `war3hook_offsets.cpp` 139 个 `std::map<std::string>` + 6 套重复版本表 → `constexpr VersionProfile`
      - `war3hook_internal.h` 1,796 `extern`、68 处样板 Inline Hook、`GetTickCount()` 回绕
