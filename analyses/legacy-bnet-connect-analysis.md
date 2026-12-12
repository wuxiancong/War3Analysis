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

- **新的、独立的阻塞点（建房之后的开局阶段）**：1.20 / 1.21 现已进房，但 `startgame` 后开局失败，
  LaunchWatchdog 在 `progress=130 stateCode=307`（开局 / 载入阶段）超时（错误码 124），150 秒内未进游戏。
  这与本次「连不上 Battle.net」(progress=120/305) 不是同一问题，属后续单独排查（可能是旧版进局 UI / 载图 hook 偏移）。
- 1.17（1.0.17）/ 1.0.20 仅静态确认特征码与 RVA，未端到端跑（与 1.20 同码，预期连网一致）。
- `0x637BEE`（期望值计算）未细拆（修复不需要）。

## 工具

`War3Analysis/tools/legacy-bnet/`：w3dis.py（反汇编）、spintrace.py / w3probe.py（EB FE 下断）、
bnettest.ps1（不挂 hook 启动 war3 发 Alt+B 抓 TCP）、_exp.py（导出表）。调试器附加不了（DebugActiveProcess=87），只能 EB FE 自旋探针。
