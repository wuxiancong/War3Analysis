# 1.17–1.21 连不上 Battle.net：根因与修复（服务器签名校验）

- 模型：Claude（Opus 4.8，claude-opus-4-8）
- 目的：定位 1.0.17 / 1.0.20 / 1.20.4 / 1.21.0 客户端无法连接 bnetd 的原因，给出并实施修复
- 命名：RVA 基于各版 `game.dll` 默认基址 0x6F000000；偏移均为 game.dll 内 RVA
- 时间：2026-12-12
- 前情：接续 `hook-old-version-room-join-analysis.md` 第 3 步「1.17–1.21 游戏自身连不上 Battle.net」。原先怀疑是 hook 偏移问题，本次证明与 hook 无关。

## 一句话结论

1.21 及更早的客户端在登录前会校验服务端发来的 128 字节 RSA「服务器签名」，
pvpgn/bnetd 没有暴雪私钥、只能回发全 0，校验必然失败→断开；1.22 起暴雪删除了
该校验，所以 1.22–1.27 能连。修复：在 **load.dll** 把校验结果的 `je` 改成无条件
`jmp`，让签名恒视为通过。已实测 1.20 修复后进入 Battle.net 流程。

## 证据链

### 1. 不挂 hook 也连不上，但 TCP 确实建立

- 直接 `war3.exe -window`（1.20），主菜单 Alt+B：弹「不能连接到 Battle.net」。
- 用 `w3probe.py` 在 ws2_32 上下断：客户端 **确实** 调了 `WSAStartup → socket → connect(172.16.0.4:6112) → ...`，
  `inet_addr("172.16.0.4")` 命中，connect 的 sockaddr = `fam=2 172.16.0.4:6112`。所以不是 DNS / 网关解析问题。
- bnetd 日志：`sd_accept: accepted connection from 172.16.0.4`、`handle_init_packet: client initiated bnet connection`、
  `_client_auth_info: ... product=W3XP, versionid=0x14 ...`、随后 `sd_tcpinput: read returned -1 (closing connection)`。
  **客户端在收到 AUTH_INFO 回复后主动断开。**

### 2. 断开点 = 服务器签名校验

- bnetd 的 `SERVER_AUTHREQ_109` 回复里，对 WarCraft III（W3XP/WAR3）追加 **128 字节服务器签名**，
  源码 `War3Server/src/bnetd/handle_bnet.cpp` 约 619–627 行：`memset(padding,0,128); packet_append_data(rpacket,padding,128);`——即全 0。
- 在 1.20 game.dll 下用 `spintrace.py` 跟 RSA 幂模helper `0x393EA0`：Alt+B 后命中一次，栈参数
  `[retaddr=0x6F37A862, buf, len=0x80, 0, 0x16]`——正是对 128 字节签名做 RSA。
- 反汇编 `0x37A660` 函数体，关键段（1.20，RVA）：
  - `0x37A84E push 0x80 / lea edx,[ebp-0x123] / push edx / lea ecx,[ebp-8] / call 0x393EA0`：RSA 解密签名→[ebp-0x123]
  - `0x37A889 call 0x637BEE`：按服务器 IP 等算出期望值→[ebp-0xA0]
  - `0x37A8A7 repe cmpsd`（比较 0x20 个 dword = 128 字节）
  - `0x37A8A9 je 0x37A8C8`：相等→成功路径；不等→落空 `xor eax,eax; ret 0x10`（失败）
- RSA_decrypt(全 0) 恒为 0，与 IP 期望值不符 → 校验失败 → 断开。

### 3. 该校验只存在于 1.17–1.21

扫描 `push 0x80 ... repe cmpsd(F3 A7) ... je(74)` 于全部 11 版 game.dll：

| 版本 | 是否有该校验 | 校验 je 的 RVA | 能否连 bnetd |
|---|---|---|---|
| 1.0.17.5988 | ✅ | 0x37A269 | ❌（修复前） |
| 1.0.20.6048 | ✅ | 0x37A769 | ❌ |
| 1.20.4.6074 | ✅ | 0x37A8A9 | ❌ |
| 1.21.0.6263 | ✅ | 0x37E5F6 | ❌ |
| 1.22.0.6328 | ❌ 无 | — | ✅ |
| 1.23.0.6352 | ❌ | — | ✅ |
| 1.24.1.6374 | ❌ | — | ✅ |
| 1.24.4.6387 | ❌ | — | ✅ |
| 1.25.1.6397 | ❌ | — | ✅ |
| 1.26.0.6401 | ❌ | — | ✅ |
| 1.27.0.52240 | ❌ | — | ✅ |

**1.22 起暴雪移除了客户端侧服务器签名校验。** 这解释了「为什么 1.22+ 对同一个 bnetd 直接能连」。

### 4. 四个失败版本该处字节完全一致

`je` 前后 13 字节在四版相同：`89 85 60 FF FF FF  F3 A7  74 1D  8B 45 FC`
（`mov [ebp-0xA0],eax` / `repe cmpsd` / `je +0x1D` / `mov eax,[ebp-4]`）。
特征码 `89 85 60 FF FF FF F3 A7 74 1D` 在四版各命中唯一一处，1.22+ 为 0 处。

## 修复

把校验结果判断 `je (74 1D)` 改成无条件 `jmp (EB 1D)`，签名恒通过。1 字节改动（0x74→0xEB）。

- **位置：load.dll（War3Load）**，`loader/war3load_patches.h` 的 `game_patches_srp3_legacy[]`。
  理由：load.dll 本就在注入期按版本层（Legacy=1.20–1.21）用特征码打登录类补丁（SRP3），
  服务器签名属登录路径，与现有 `legacy_auth_req` 等同层；校验发生在 Alt+B 连接时，远晚于注入，注入期打补丁足够早。
  hook.dll 只管 game.dll 偏移类 UI/玩法补丁，不涉及登录。
- **新增**：
  ```
  特征码 89 85 60 FF FF FF F3 A7 74 1D，delta=8（指向 74），patch = EB
  legacy_server_sig_Sign / legacy_server_sig_Patch
  ```
  `isLegacyWar3Version` 覆盖 1.0.17 / 1.0.20 / 1.20.4 / 1.21.0，四版共用一条特征码。
- **对 1.22–1.27 无影响**：它们走 Mid/Modern 层，且 game.dll 里没有该特征码，不会命中。

## 实测

- 修复前（未打补丁）：1.20 Alt+B，bnetd 收到 AUTH_INFO 后 `read returned -1` 立即断开。
- 内存验证（把活进程 0x6F37A8A9 的 74→EB）：1.20 通过签名校验，继续请求 `newaccount-zhCN.txt`
  并进入 Battle.net 流程，连接保持 70 秒（直到手动结束），bnetd 侧 `file_send newaccount-zhCN.txt`。
- load.dll 正式补丁（已同步 C:\War3Run 实测）：1.20.4 / 1.21.0 均从「连不上」推进到 **phase=InRoom**
  （connect → 登录 → 建房成功，roomver GameSec=150）。本任务「连不上 Battle.net」已解决。

## 尚未确认 / 后续

- **新的、独立的阻塞点（登录成功后不进战网主菜单）**：已细查，与「连不上」不是同一问题。
  - **更正（2026-12-12 复核 Grok 分析时发现）**：此前写的「服务端登录成功」是误读。那两条
    `TestUser01 logged in` 来自 `language=enUS localip=0`、AUTH_INFO 到登录同一秒完成的脚本化连接，
    不是 war3 客户端；`game_create` 是 Bot 建的房。真实旧版客户端（`zhCN`、带 localip）会话里
    **从没有 `loginreqw3` / `logged in`**：卡在登录 **之前**，停在下载 TOS / newaccount / chathelp 这一步。
  - 客户端卡在登录后一步：进度阶梯 130(IX86ver1) → **135(GET_BATTLENET_MAIN_ADDRESS)**，
    而全程 **135 从未上报**（`Progress:135` 命中 0 次），即 war3 登录成功后 **从未构造 / 渲染 BattleNetMain 主菜单**。
  - 连锁反应：silent 自动登录看门狗在 130 停留 15 秒超时（错误码 124），执行 `restoredConnectDialog/restoredScreens`
    把客户端打回连接对话框 → 重连重登 → 循环若干次后 war3 进程自行退出（probe `war3proc=Stopped state=Completed`，
    房间仅由 Bot 维持）。看门狗 15 秒不是瓶颈（登录→主菜单正常 <2s），是客户端根本没过渡。
  - 偏移排除：`g_offsetsForGameBattleNetMainVtable_` 的 1.20=0x22DD0D / 1.21=0x230EAD 指向 BattleNetMain 构造函数里
    `mov [esi], <vtable>` 的写 vtable 处，正确；hook 也安装成功（日志 `BattleNetMainVtable [OK ✅]`）。
    所以不是该偏移错，而是 **BattleNetMain 压根没被构造**。
  - 方向（待查）：1.21 及更早登录成功后进入战网主菜单的路径与 1.22+ 不同；疑点在 silent 登录用的
    ConnectDialog ret4（`Mode A 执行 ret4 全静默`）对旧版的返回方式，使客户端停在连接阶段而不创建 BattleNetMain，
    或旧版登录成功后先走了一个不同的中间对象（非 BadPassword/TOS——`Progress:155` 与 TOS/newaccount 屏均 0 次）。
    需在 game.dll 跟「登录成功→创建 BattleNetMain」这段，对比 1.21 与 1.22 的分支。这是与 step-1 偏移工作同量级的
    独立逆向任务，暂记录待后续。
- 1.17（1.0.17）/ 1.0.20 仅静态确认特征码与 RVA，未端到端跑（与 1.20 同码，预期连网一致）。
- `0x637BEE`（期望值计算）未细拆（修复不需要）。

## 工具

`War3Analysis/tools/legacy-bnet/`：w3dis.py（反汇编）、spintrace.py / w3probe.py（EB FE 下断）、
bnettest.ps1（不挂 hook 启动 war3 发 Alt+B 抓 TCP）、_exp.py（导出表）。调试器附加不了（DebugActiveProcess=87），只能 EB FE 自旋探针。
