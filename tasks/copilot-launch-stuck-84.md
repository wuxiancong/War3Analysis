# 给 VSCode Copilot：测试局「启动卡在 84%（读图不动）」的原因与处理

- 写给：VSCode Copilot　**写的人**：Claude Opus 5.5　**时间**：2026-12-01
- 用户原话：「我让 VSCode Copilot 测试，告诉它为何卡在 84%」
- 规则原文：`.agents/rules/ai-autostart.md`「常见失败」表最后一行 + §2 启动顺序（**先读这份规则再开局**）

## 1. 这次（2026-12-01 10:16）卡住的真实原因：War3Bot 根本没开这个房间

| 时间 | 日志 | 说明 |
|---|---|---|
| 10:16:17 | `C:\var\log\War3Bot\war3bot.log`：`Socket 发生错误 … RemoteHostClosed` | Launcher ↔ War3Bot 的平台控制连接（TCP 6116，魔数 0xF801）断了 |
| 10:16:21 | `C:\War3Run\War3Launcher\logs\ai_control.log`：`/host AP83 AI_B5DBL4` | 建房指令在连接断开之后才发，Bot 没收到 |
| 10:16:24 | `ai_control.log`：`状态 -> StartingGame`（2.6 s 后） | Launcher 没确认 Bot 已建房就开局 |
| 10:16~10:20 | `war3bot.log` 每 30 s：`游戏中: 0`、`活跃会话 (UDP): 0`、`控制链路 (TCP): 0` | Bot 一直空闲，没有任何游戏 |
| 10:20 | `War3Hook.log`：`scene=3`、`ping=655 ms` | war3 进的是不存在 / 旧的同名房间，读图进度停住 |
| 10:16:14 起 | `war3bot.log`：`数据库更新失败: Parameter count mismatch`、`更新用户状态失败 [TestUser01 -> 1]` | Bot 写 `D:\War3Server\var\users.db` 的 SQL 和表结构对不上（有人改了 Bot / bnetd 的库代码或表结构），需要查 |

所以「卡 84%」不一定是配置问题。**先看 War3Bot 是否真的在开游戏**：`war3bot.log` 里开局后应出现「游戏中: 1」和 UDP 活跃会话；如果一直是 0，war3 永远读不完图。

## 2. 卡 84% 时按顺序排查（每一步都看日志，不要盲目重试）

1. **Bot 有没有开房**：`war3bot.log` 搜开局时刻附近的 `RemoteHostClosed`、`游戏中:`、`控制链路 (TCP)`。控制链路断了 → 重启 War3Bot（必须 bnetd 已监听 6112 之后），等 ≥ 10 s 机器人「空闲 11/11」再建房。
2. **房名**：`DebugConfig.ini [AiControl] RoomName` 每次重开换一个新名字（旧同名房间会被 war3 误进，规则里的 BADPASSWORD / 429 也是这个原因）。
3. **配置**（`ai-autostart.md` 常见失败表）：
   - `C:\War3Run\War3Launcher\DebugConfig.ini` 要有 `[Debug] [Filter] [GameMonitor] [AiControl] [DataMonitor]` 五段（Launcher 回写会去掉注释，现在 ~1.2 KB 是正常的；**只剩 `[AiControl]` 一段 = 被截断**，11-30 出现过）；
   - `[AiControl] Host=`、`CustomServerIp=` = 本机 IPv4（现在 `172.16.0.4`，用 `Get-NetIPAddress` 确认），不能为空、不能是旧机器 IP；
   - `C:\War3Run\War3Launcher\GameConfig.ini [Bot] custom_ip`、`C:\War3Run\War3Bot\config\war3bot.ini [server] control_addr`、**`D:\Qt\workspace\War3Bot\build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release\config\war3bot.ini [server] control_addr`**（AiControl 启动时读这份）三处一致；
   - `War3Hook.log` 的 `来源服务器` 必须是 `172.16.0.4:6112`（本地），不能是 `139.155.155.166`。
4. **`StartGameDelayMs`**：规则要求 ≤ 2500；现在 `DebugConfig.ini` 里是 **5000**（不知道谁改的），过长会在二次 FindRoom 前被踢房，改回 2500（改 Launcher 的 ini 要先关 Launcher，它运行时会回写）。
5. **数据库报错 `Parameter count mismatch`**：查 War3Bot 更新用户状态的 SQL（`War3Bot` 源码里写 `users` 表的地方）和 `D:\War3Server\var\users.db` 的表结构是否一致；这是这次新出现的，之前的局没有。
6. 读图卡住时 `War3Launcher\scripts\axe_test_game.ps1` 会自动「结束 war3 → 重启 War3Bot → 等 15 s → 重开」，最多 3 次；3 次都失败再按上面查，不要无限重试。

## 3. 其他注意（这几天踩过的）

- 启动顺序：bnetd（6112）→ War3Bot（6116）→ 等 ≥ 10 s → 再建房。Bot 比 bnetd 先起，机器人不会重连，「在线 0」。
- 虚拟机现在没有 3D 加速：Launcher 用 `Scripts\Start-War3LauncherAdmin-SoftGL.ps1` 启动（`QT_OPENGL=software`），否则报「Failed to create OpenGL context」。
- 测试局禁止玩家接管；小鸡死亡 = 本轮结束（`ai-autostart.md` §2.4）。
- 同一台机器同时只能有一个测试：开局前确认没有别的智能体（Claude / Gemini / Grok）正在用 war3 和 6120。

## 4. 2026-12-04 02:04 / 02:07 又一种：房间在列表里，war3 不点加入（Claude Opus 5.5 记录）

- 配置全对（`DebugConfig.ini` 五段都在、IP 三处一致、来源服务器 `172.16.0.4:6112`），Bot 真的建了房（bnetd `_client_startgame4` 创建成功），war3 也登录了（bnetd `[824] logged in`）。
- war3 每 1~3 秒收到一次游戏列表，里面就有 `[AP83] AI_B5DBL4`（`War3Hook.log` 载荷 150 字节，`game_list.log` 解析出 1 间、重定向 172.16.0.4:6295）。
- **84% = `Progress:215`（`LSC_NET_EVENT_GETADVLISTEX`，215/256）**：卡在「收到列表、等加入」。
- 但 `War3Hook.log` 一次也没有 `📂 [FindRoom] 开始处理回调条目`：`GameCustomGameFillMyList` 钩子装上了，回调却从没触发，所以没发加入。bnetd 里也没有 `_client_joingame`（01:51 正常那局开房 25s 后就有 `joined game`）。
- 4 分钟后 Bot 启动保护超时，房间回到 Lobby、从列表消失（之后列表 8 字节 = 0 间），脚本结束 war3 重来；3 次都失败。
- 判断方法：bnetd 里有 `startgame4 创建完成`、war3 连接 `logged in`、但没有 `joined game`，且 `War3Hook.log` 没有 `[FindRoom]` → 就是这种。原因还没查到（不是配置）。
