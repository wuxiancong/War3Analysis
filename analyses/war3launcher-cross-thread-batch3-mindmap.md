# War3Launcher 跨线程与 QML 收尾三项（第三批）导图

- **元信息**
  - 模型：Gemini 4 Neon (Medium)
  - 日期：2026-12-07
  - 补丁目录：`D:\Qt\workspace\War3Analysis\patches\launcher-cross-thread-batch3\`
  - 校验：`3a`、`3b` 单打及叠打 `git apply --check -p2` 全部 `exit=0`

## 3a. `3a-roomstate-reads.diff`（RoomManager 跨线程读）
- **方案选择**：(A) `RoomManager` 新增 `mutable QReadWriteLock m_stateLock`（覆盖 60+ 非主线程读点，零陈旧快照）
- **读锁保护**：`m_gameSlots`（`getGameSlots` / `getPlayerSlot` / `getLocalPlayerSlot`）+ `roomName` / `lastRoomName` / `hostName` / `userName` / `sendPassword` / `selectedMode` / `runtimeMode` / `effectiveMode` / `selectedServer` / `roomActiveSince`
- **写锁与死锁规避**：
  - 全部 16 处写点仅持短时代码块写锁（含 8 个第二批 setter 补短时写锁）
  - 与 `m_playerNamesMutex` **零嵌套**（`cleanup` / `requestPreJoin` / `handlePlayerSlotInfo` / `getLocalPlayerSlot` 均先释放后加锁）
  - 锁内零 `emit`、零外部函数调用

## 3b. `3b-xlbanteam.diff`（QML ReferenceError）
- **根因**：`RoomComponent.qml:12227` `SequentialAnimation on xlBanPulse { running: xlBanTeam > 0 }` 作为子对象无限定访问中间父项 `heroContainer` 的 `xlBanTeam` → `:0` 刷屏报错
- **修复**：改为 `running: heroContainer.xlBanTeam > 0`（1 行）
- **效果变化**：非 XL 模式零视觉变化且消除报错；XL 模式恢复原设计的红色禁用脉冲闪烁动画；顺查 `isXlBanPending` / `xlBanPulse` 无同类问题

## 3c. 本地测试方案
- **`MSG_ROOM_SETTINGS_CHANGED`（✅ 单人可直接复现）**
  - 依据：`War3Bot/src/botmanager.cpp:2560-2570` `/roomset` 会发给包含房主本人在内的所有 `memberIds`
  - 步骤：建房停留在等待页 → 编辑房间设置弹窗保存或 `chat /roomset RD83 RenameTest|123` → 核对 `tcp_recv.log` / `room_info.log`
- **`MSG_ROOM_HOST_CHANGE`（❌ 单实例无法直接复现）**
  - 原因：`SingleApplication` 硬编码无多开参数；`War3Bot` 只选真人 `m_players` 继承且跳过离开的原房主
  - 绕过路径：轻量 Python 脚本以 `TestUser02` 建房占 PID 1 → 本机 Launcher 加入 → 脚本退房移交房主（或双机/VM）
