# Batch 2 重构补丁集（README）：War3Bot 跨线程根治

本目录交付 Batch 2 的 4 份统一 git 格式（`-p1`）补丁与完整文档：
- 全量访问清单：[ACCESS-MAP.md](file:///D:/Qt/workspace/War3Analysis/patches/refactor-batch2/ACCESS-MAP.md)
- 架构设计说明：[DESIGN.md](file:///D:/Qt/workspace/War3Analysis/patches/refactor-batch2/DESIGN.md)

---

## 一、补丁清单与叠加顺序

| 序号 | 补丁文件 | 目标仓库 | 基线提交 | 改动摘要 |
|---:|---|---|---|---|
| 1 | `c1-bot-crossthread-io.diff` | `D:\Qt\workspace\War3Bot` | `main@957c878` | 主线程有副作用直调（`relayPlayerMessage`、`onClientUpdateGameList`、`getListenAddr(false)`、`main.cpp` `setCredentials`/`connectToHost`/`cancelGame`）全部改为 `Qt::QueuedConnection` |
| 2 | `c2-bot-mirror-writes.diff` | `D:\Qt\workspace\War3Bot` | 叠在 #1 之上 | 引入主线程独占 `BotMirror` 骨架；将 `authenticatedStartTime`/`lastBnetKeepAliveTime`/`finishingStartTime` 从 `Bot` 迁至 `BotMirror`；`/roomset` 改为写 `BotMirror` + 经 `updateBotRoomSettings` 信号由工作线程写 `Bot::gameCreateInfo` |
| 3 | `c3-bot-mirror-reads.diff` | `D:\Qt\workspace\War3Bot` | 叠在 #2 之上 | 新增 `BotSnapshot`（值拷贝 + 事件循环去重合并 + 5s RAM 节流）与完整 `BotMirror`（含 `PendingCommand` 过渡态与主线程意图优先规则）；迁移全部主线程只读访问消除 7 类逻辑竞态；修正 UI 在线/离线统计；新增只读 IPC 命令 `mirrordump` |
| 4 | `c4-workspace-concurrency-test.diff` | `D:\Qt\workspace` | `main@c1b9f2e` | 新增 `Scripts/Test-Batch2Concurrency.ps1`（UTF-8 带 BOM，PS 5.1 兼容）并发压测脚本 |

### 应用命令
```powershell
# 1. War3Bot 仓库按序应用 C1 -> C2 -> C3
git -C D:\Qt\workspace\War3Bot apply D:\Qt\workspace\War3Analysis\patches\refactor-batch2\c1-bot-crossthread-io.diff
git -C D:\Qt\workspace\War3Bot apply D:\Qt\workspace\War3Analysis\patches\refactor-batch2\c2-bot-mirror-writes.diff
git -C D:\Qt\workspace\War3Bot apply D:\Qt\workspace\War3Analysis\patches\refactor-batch2\c3-bot-mirror-reads.diff

# 2. workspace 仓库应用 C4 并发压测脚本
git -C D:\Qt\workspace apply D:\Qt\workspace\War3Analysis\patches\refactor-batch2\c4-workspace-concurrency-test.diff
```

---

## 二、Worktree 分步编译验证记录（MSVC x86 Release + Ninja）

- **临时 Worktree 路径**（任务结束前已通过 `git worktree remove` 彻底清理）：`C:\War3Build\b2\War3Bot` → `C:\War3Build\b2\build-bot`
- **环境与构建命令**：
  ```bat
  call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86
  cmake -S C:\War3Build\b2\War3Bot -B C:\War3Build\b2\build-bot -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLED_AI_CONTROL=OFF
  cmake --build C:\War3Build\b2\build-bot --parallel
  ```
- **逐步编译结果**：

| 阶段 | 应用补丁 | MSVC Warning | MSVC Error | 结果 |
|---|---|---:|---:|---|
| C1 | `c1` | 0 | 0 | 通过 |
| C1+C2 | `c1` → `c2` | 0 | 0 | 通过（主线程 `bot->xxx =` 赋值仅剩 2 处构造期白名单） |
| C1+C2+C3 | `c1` → `c2` → `c3` | 0 | 0 | 通过（含 F2/F3/F4 与二次返工 F6 全量重编；主线程跨线程读写仅剩既有 `BlockingQueuedConnection` 白名单） |
| C4 | `c4`（PS 5.1 AST 语法解析） | 0 | 0 | 通过（`ParseErrors=0`，含 S5 `CreateFailRecovery` 共 6 场景，UTF-8 BOM + CRLF 435/435 行，`git apply --check` 退出码 `0`） |

---

## 三、实机验证步骤（由 Claude 应用补丁并同步至 `C:\War3Run` 后执行）

1. **构建并同步至 `C:\War3Run`**：
   ```powershell
   D:\Qt\workspace\Scripts\Sync-War3Run.ps1 -Build -StopRunning
   ```
2. **启动本地三件套**（先等 `bnetd :6112` 就绪，再启 `War3Bot :6116` 并等 ≥10s 机器人入池，再启 `War3Launcher :6120`）。
3. **回归已有状态重构与 Batch 1 套件**：
   ```powershell
   powershell -ExecutionPolicy Bypass -File D:\Qt\workspace\Scripts\Test-StateRefactor.ps1
   powershell -ExecutionPolicy Bypass -File D:\Qt\workspace\Scripts\Test-Batch1Refactor.ps1
   ```
   - **预期**：全部 PASS（0 FAIL），与 Batch 1 基线持平。
4. **执行 Batch 2 并发压测**：
   ```powershell
   powershell -ExecutionPolicy Bypass -File D:\Qt\workspace\Scripts\Test-Batch2Concurrency.ps1 -Rounds 20 -Workers 3
   ```
   - **预期输出**：
     - `S1` 前置断言建房成功数 `>= 70%`（`MSG_HOST_CREATED_GAME` 与 Bot 日志 `onBotGameCreateSuccess` 双核）；
     - `S2` 解析全部 `[RECV] S_C_PREJOINROOM`：正确密码预入房 `>= 50%` 返回 `status=1 errorCode=0`（0 异常错误码），空密码/错密码预入房 **0 次**误放行（全部 `status=0`）；
     - `S3` `/start` 后紧跟 `/unhost` 与 `/roomset` 均被拒绝（Bot 日志出现 `拒绝执行解散命令` + `拒绝热更新`，且客户端收到 `ERR_GAME_STARTED (code=21)`）；
     - `S4` 并发 `botlogout`/`reconnectdropped`/`botlogin` 下建房成功且目标账号回归 `Idle`；
     - `S5` (`CreateFailRecovery`) 双假玩家并发 `/host` 同名房间触发 `bnetd` 建房失败（`[创建失败]`/`S_C_ERROR`），20s 内 `mirrordump mismatch=0` 且无残留重名房间、后续新房创建成功、且 `cleanupGhostBots-IdleDirtyData` 为 0；
     - `S6` (`MirrorConsistency`) `mirrordump mismatch=0`；
     - `Global War3Bot PID unchanged`、`Global zero Qt cross-thread warnings`、`Global zero ghost false-teardown logs` 全部 `PASS`；
     - 末尾输出 `ALL PASS` 并以退出码 `0` 结束。

---

## 四、回滚方法

若应用后需要回滚（未提交状态下）：
```powershell
# 逆序撤回 War3Bot 补丁
git -C D:\Qt\workspace\War3Bot apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch2\c3-bot-mirror-reads.diff
git -C D:\Qt\workspace\War3Bot apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch2\c2-bot-mirror-writes.diff
git -C D:\Qt\workspace\War3Bot apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch2\c1-bot-crossthread-io.diff

# 撤回 workspace 测试脚本
git -C D:\Qt\workspace apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch2\c4-workspace-concurrency-test.diff
```
