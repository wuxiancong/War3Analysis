# Refactor Batch 6c — 补丁应用与校验说明 (`README.md`)

本目录包含 Refactor Batch 6c 的 7 份 QML 拆分与公共组件去重补丁（Launcher 4 份 + War3Bot 3 份，零可见行为变化）、自动化校验脚本与核对文档。

## 交付清单

| 顺序 | 补丁文件 | 适用仓库与基线 | 说明 |
|---|---|---|---|
| 1 | `R1-room-chat-popup.diff` | `War3Launcher` (`main@933405d`) | 抽出 `chatPopupView` → `components/room/RoomChatPopup.qml` |
| 2 | `R2-room-settings.diff` | `War3Launcher`（叠在 R1 上） | 抽出 `settingsView` → `components/room/RoomSettingsView.qml` |
| 3 | `R3-room-hero-pick.diff` | `War3Launcher`（叠在 R2 上） | 抽出 `heroPickView` + 5 个专属子组件 → `components/room/RoomHeroPickView.qml` |
| 4 | `R4-room-scoreboard.diff` | `War3Launcher`（叠在 R3 上） | 抽出 `scoreboardPopupView` → `components/room/RoomScoreboardPopup.qml` |
| 5 | `W1-bot-settings-page.diff` | `War3Bot` (`main@cd5fe62`) | 抽出 Tab 3 系统参数页 + `ConfigCard` → `components/SettingsPage.qml` |
| 6 | `W2-bot-overview-page.diff` | `War3Bot`（叠在 W1 上） | 抽出 Tab 0 实时概览页 + `StatusCard`/`DetailLine` → `components/OverviewPage.qml` |
| 7 | `W3-bot-shared-components.diff` | `War3Bot`（叠在 W2 上） | 独立 `components/CusButton.qml` & `components/StyledField.qml`，清除 6 份内联副本 |
| — | `tools/verify_batch6c.py` | 通用 | 逐行等价 + `ListElement` 常量校验 + 正反向作用域检查脚本 |
| — | `MOVE-CHECK.md` | — | 7 块原行范围、正反向外部引用清单、`ListElement` 与等价核对 |
| — | `DESIGN.md` | — | 接口设计、`property alias` 清单、未合并项、疑似 bug 与实机验证清单 |

---

## 应用顺序

### 1. War3Launcher（基于 `main@933405d`）

```powershell
cd D:\Qt\workspace\War3Launcher
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6c\R1-room-chat-popup.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6c\R2-room-settings.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6c\R3-room-hero-pick.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6c\R4-room-scoreboard.diff
```

### 2. War3Bot（基于 `main@cd5fe62`）

```powershell
cd D:\Qt\workspace\War3Bot
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6c\W1-bot-settings-page.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6c\W2-bot-overview-page.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6c\W3-bot-shared-components.diff
```

---

## 干净基线顺序 `git apply --check` / `git apply` 原样输出

### War3Launcher（`933405d`）

```text
HEAD is now at 933405d 重构 Batch 6b：设置页剩余 5 页拆成独立文件（零行为变化）
R1-room-chat-popup.diff apply --check exit: 0
R1-room-chat-popup.diff apply exit: 0
R2-room-settings.diff apply --check exit: 0
R2-room-settings.diff apply exit: 0
R3-room-hero-pick.diff apply --check exit: 0
R3-room-hero-pick.diff apply exit: 0
R4-room-scoreboard.diff apply --check exit: 0
R4-room-scoreboard.diff apply exit: 0
 M components/RoomComponent.qml
 M qml.qrc
?? components/room/RoomChatPopup.qml
?? components/room/RoomHeroPickView.qml
?? components/room/RoomScoreboardPopup.qml
?? components/room/RoomSettingsView.qml
```

### War3Bot（`cd5fe62`）

```text
HEAD is now at cd5fe62 重构 Batch 6b：main.qml 拆出 4 个子页；机器人库「登录」账号让位与扩容修复；新增 War3Bot 页面测试
W1-bot-settings-page.diff apply --check exit: 0
W1-bot-settings-page.diff apply exit: 0
W2-bot-overview-page.diff apply --check exit: 0
W2-bot-overview-page.diff apply exit: 0
W3-bot-shared-components.diff apply --check exit: 0
W3-bot-shared-components.diff apply exit: 0
 M components/BotLibraryPage.qml
 M components/PortPage.qml
 M components/StatsPage.qml
 M main.qml
 M resources.qrc
?? components/CusButton.qml
?? components/OverviewPage.qml
?? components/SettingsPage.qml
?? components/StyledField.qml
```

---

## 编译与校验汇总

- **War3Launcher**（MSVC 32-bit Release / Ninja `-j2`，目标 `War3Launcher`）：R1 全量编译（2m40s）及 R2/R3/R4 增量 `rcc` + 链接全部通过，0 error、0 新增 warning；全部 4 个新文件 + `RoomComponent.qml` 通过 `verify_batch6c.py`（0 意外差异、0 `ListElement` 违规、0 正反向作用域泄漏）与 `qmllint`（exit 0）。
- **War3Bot**（MSVC 32-bit Release / Ninja `-j2`，目标 `War3Bot`）：W1 全量编译（1m38s）及 W2/W3 增量 `rcc` + 链接全部通过，0 error、0 新增 warning；全部涉及文件通过 `verify_batch6c.py` 与 `qmllint`（exit 0）。

---

## 回滚方式

```powershell
# War3Launcher（逆序）
git apply -R R4-room-scoreboard.diff R3-room-hero-pick.diff R2-room-settings.diff R1-room-chat-popup.diff

# War3Bot（逆序）
git apply -R W3-bot-shared-components.diff W2-bot-overview-page.diff W1-bot-settings-page.diff
```
