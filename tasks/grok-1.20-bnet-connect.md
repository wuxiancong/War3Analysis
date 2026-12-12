# Grok 任务：逆向 1.20 客户端连不上 Battle.net 的原因（只分析、出结论和修复方案，不改源码）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-12
- 用户原话：「逆向 1.20 连不上战网的问题交给 Grok，请编写任务。」

## 背景

- 目标：11 个版本都能 建房 → 加入 → 开局 → 进游戏。现状（2026-12-12 实测）：
  - 1.22–1.27 全部能进游戏（测试图 W3Test.w3x）；
  - **1.20.4.6074、1.21.0.6263 在 Battle.net 登录前就失败**；1.0.17 / 1.0.20 未复测，预计同因。
- 前因后果见 `analyses/hook-old-version-room-join-analysis.md` 的「第 3 步」，**先读那一节**，尤其是最后的「1.17–1.21：游戏自身连不上 Battle.net（未解决）」。
- **关键事实：不挂 hook 也连不上。** 直接 `war3.exe -window` 启动 1.20，主菜单按 Alt+B，弹出“不能连接到 Battle.net。你或许正在尝试连接一个无效的 Battle.net 服务器……”，而且全程**没有任何 TCP 连接**，`ws2_32!connect` 也没被调用（挂 hook 时 hook 的 connect 钩子无日志）。所以这是 1.20 客户端本身和当前网关 / 本机环境的问题，不是钩子偏移问题。

## Claude 已确认的部分（1.20 game.dll RVA，基址 0x6F000000）

- 主菜单 Battle.net 分支 `0x245B5D` → 登录起点 `0x248310` **会执行**（spintrace 命中）。
- `0x248310`：
  - 取 `[esi+0x4A0]` 网关列表的选中项，host 字符串在 +4；
  - `0x2483AA` 调 `0x2482D0`；
  - `0x2483BC` 调 `0x290E60`（ecx=0x400900C8，edx=0x1B，注册事件回调）；
  - `0x2483C3` `mov ecx,'BNET'(0x424E4554); mov edx,host; call 0x28F4C0`，启动 BNET 提供者；之后异步失败。
- 以下失败点 spintrace **都没命中**，说明错误不走这些路径：
  - `0x247AC8`（`NETERROR_COULDNOTCONNECT`，连接结果回调 `0x247AA0` 中 status≠1）；
  - `0x24852C`（`NETERROR_CANTCONNECTBNET`）；
  - `ERROR_ID_BADSERVER` 引用 `0x22E79C`、`0x22FB15`；
  - `ERROR_ID_CANTCONNECT` 引用 `0x225E27`、`0x229077`、`0x237A11`、`0x242837`、`0x244B37`。
- 网关注册表：`HKCU\Software\Blizzard Entertainment\Warcraft III` 的 `Battle.net Gateways`（REG_MULTI_SZ）现为 `1001 | 00 | 172.16.0.4 | 8 | CC对战平台-Local`。
  - 解析函数 `0x22A420`：格式号 ≥ 1001（`0x22A507`）；索引从 0 起，越界钳位（`0x22A650`）；条目解析 `0x22A200`（host 0x100 字节、zone 数字、name 0x100 字节）。
  - 名字换成纯 ASCII `LocalTest` 仍失败，排除名字编码。**改注册表前先备份，结束后原样恢复**（Claude 做过一次，已恢复）。
  - 解析失败时回退到 `BattleNet\bnserver-WAR3.ini` 默认网关（字符串在 `0x80FA94`，引用在主菜单构造 `0x2455D5`）。**未确认**本次是否走了回退。
- 进 Battle.net 前还会加载 `termsofservice-<locale>.txt`、`newaccount-<locale>.txt`、`chathelp-war3-<locale>.txt`（`0x248DB0`，路径表 `0x71AF3C`；1.22 的 `0x597960` 逻辑相同），本次失败没走到这一步。这几个文件在游戏目录和所有 MPQ 里都没有（1.22 一样没有，却能连上）。
- 1.20 的 `War3.exe` 无版本资源（改过的 exe，原版是同目录 `War3.org`）。这与本问题无关：Launcher 自己的版本校验已改为回退 game.dll 版本。但 **war3 进程本身** 是否因此出错，可以顺带确认。
- bnetd 监听 `172.16.0.4:6112`（本机局域网地址），1.22–1.27 都能正常连。

## 要你做的

1. **找到真正报错的位置。** 从 `0x28F4C0`（BNET 提供者启动）往下跟，可能进入 Storm.dll 的 SNet 提供者，查清在调用 `connect` 之前因何失败。可能的方向（只是猜测，自己验证）：
   - host 根本不是 `172.16.0.4`（解析失败走了默认网关，于是 DNS 解析 `*.battle.net` 失败）；
   - 旧版 BNET 提供者要求 `bncache.dat`、BNUpdate、UDP 测试或某个注册表项；
   - 旧 Storm 的网络初始化（WSAStartup、gethostbyname、Winsock 版本）在 Win10 上的行为差异。
   建议先确认 `0x248310` 里传给 `0x28F4C0` 的 host 字符串内容（spintrace 命中时 edx / edi 指向的字符串）。
2. **找到失败原因后给出修复方案**：环境配置（注册表 / 文件）、Launcher 侧（启动前写配置或放文件）或 hook 侧（打补丁），三选一或组合，说明理由。**不要直接改 War3Launcher / War3Bot 源码**，方案写进文档，由 Claude 实施。
3. **同样的点在全部 11 个版本里核对并列出 RVA**（工作区规则：game.dll 逆向必须覆盖 `War3Launcher/versions` 下全部版本）：
   - `0x245B5D` / `0x248310` / `0x28F4C0` / `0x22A420` 及你找到的报错点；
   - 1.21 / 1.0.17 / 1.0.20 是否同因；1.22 起为什么能连。

## 工具与路径

- 各版 game.dll / Storm.dll / War3.exe：`D:\Qt\workspace\War3Launcher\versions\<版本>\`。
- 运行目录的游戏：`C:\War3Run\iCCup Warcraft III`（当前装的是哪个版本，看 `game.dll` 的 FileVersion；Launcher RemoteControl `version <ver>` 可切换版本）。
- 脚本（Claude 写的，已放进本仓库 `tools/legacy-bnet/`；Python 用 `-I` 运行，在该目录下设 `PYTHONPATH=.`）：
  - `w3dis.py <版本> <rvaHex> [条数] [回退hex]`：capstone 反汇编；`PE(ver).off(rva)`、`.d`、`.secs`、`.text()`、`.base` 可在 Python 里用。
  - `spintrace.py <秒数> <rva>[:标签] ...`：在 game.dll 指令处写 `EB FE`，命中时打印寄存器和栈后恢复，0.3 s 后重新布置。地址必须是 ≥2 字节指令的起点。**调试器附加不了**（DebugActiveProcess 返回 87，`bptrace.py` 不可用），只能用它。
  - `bnettest.ps1 [-MenuWait 15] [-ConnWait 20] [-NoKey]`：**不挂 hook** 启动 `war3.exe -window`，主菜单发 Alt+B，记录 TCP 连接，截图到 `%TEMP%\bnettest.png`，最后结束进程。脚本须保存为 UTF-8 **带 BOM**（PowerShell 5.1）。
  - 与 spintrace 联用的写法：`Start-Job` 跑 bnettest，等 war3 起来约 10 s 后前台跑 spintrace。要抓主菜单初始化（如 `0x22A420`），spintrace 要在进程一出现、game.dll 一加载就开始。
  - `netwatch.ps1 [-Sec 150]`：轮询 war3 的 TCP 连接。
  - `mpqhas.py <mpq> 名字...`：查 MPQ 哈希表里是否有某文件（依赖 `War3Bot/tools/make_testmap.py`）。
- Ghidra / 其它工具见 `.agents/rules/war3-reverse-toolkit.md`。
- 日志：hook `C:\War3Run\War3Launcher\logs\War3Hook.log`；Launcher 认证 `C:\War3Run\War3Launcher\logs\client_auth.log`。

## 约束

- 只分析，不改 War3Launcher / War3Bot 源码；不提交、不推送任何仓库。
- 只结束你自己启动的 war3 进程（核对 pid 和路径）；不要关 Launcher、Bot、bnetd。不锁窗口、不锁鼠标。
- 改注册表前备份，结束后恢复原值。
- 只连 `127.0.0.1` / 本机地址；不连外网 Battle.net，不下载任何文件。
- 不打印、不记录任何账号密码或密钥。

## 交付

- 新文档 `analyses/legacy-bnet-connect-analysis.md`（导图 `analyses/legacy-bnet-connect-analysis-mindmap.md`）。文档头注明模型、目的、命名、时间，正文包括：
  - 失败的确切位置与原因，带 spintrace / 反汇编证据；
  - 全部 11 个版本的相关 RVA 表；
  - 修复方案：改哪里、为什么、对 1.22–1.27 有无影响；
  - 尚未确认的部分。
- 在本任务文件末尾追加「完成说明」：结论一句话和文档路径。

## 完成说明（Claude Opus 4.8，2026-12-12）

结论：根因是 1.21 及更早客户端的 **Battle.net 服务器签名校验**（RSA 解密 bnetd 发来的 128 字节签名，与按服务器 IP 算出的期望值比较；bnetd 无私钥只能发全 0，必然不符→断开）；1.22 起暴雪移除该校验。修复：load.dll 把该校验的 `je`(74) 改成 `jmp`(EB)，签名恒通过。1.20 / 1.21 已从「连不上」推进到建房（phase=InRoom）。开局阶段（progress=130/307）另有独立阻塞，属后续。

文档：`analyses/legacy-bnet-connect-analysis.md`。
