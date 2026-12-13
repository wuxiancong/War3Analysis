# Refactor Batch 6b — 补丁应用与校验说明 (`README.md`)

本目录包含 Refactor Batch 6b 的 9 份 QML 拆页补丁（Launcher 5 份 + War3Bot 4 份，零可见行为变化）、逐行等价比对脚本与核对文档。

## 交付清单

| 顺序 | 补丁文件 | 适用仓库与基线 | 说明 |
|---|---|---|---|
| 1 | `S1-settings-advanced.diff` | `War3Launcher` (`main@afbbff1`) | 抽出 `advancedSettingsComponent` → `components/settings/SettingsAdvancedTab.qml` |
| 2 | `S2-settings-chat.diff` | `War3Launcher`（叠在 S1 上） | 抽出 `chatSettingsComponent` → `components/settings/SettingsChatTab.qml` |
| 3 | `S3-settings-replay.diff` | `War3Launcher`（叠在 S2 上） | 抽出 `replaySettingsComponent` → `components/settings/SettingsReplayTab.qml` |
| 4 | `S4-settings-display.diff` | `War3Launcher`（叠在 S3 上） | 抽出 `displaySettingsComponent` → `components/settings/SettingsDisplayTab.qml` |
| 5 | `S5-settings-control.diff` | `War3Launcher`（叠在 S4 上） | 抽出 `controlSettingsComponent` → `components/settings/SettingsControlTab.qml` |
| 6 | `P1-bot-library.diff` | `War3Bot` (`main@aa4e69d`) | 抽出 `botLibraryPage` → `components/BotLibraryPage.qml` |
| 7 | `P2-port.diff` | `War3Bot`（叠在 P1 上） | 抽出 `portPage` → `components/PortPage.qml` |
| 8 | `P3-log.diff` | `War3Bot`（叠在 P2 上） | 抽出日志页 + `MyMenuItem`/`LogTabBtn` → `components/LogPage.qml` |
| 9 | `P4-bot-stats.diff` | `War3Bot`（叠在 P3 上） | 抽出 `statsPage` + 3 个统计专属子组件 → `components/StatsPage.qml` |
| — | `tools/verify_batch6b.py` | 通用 | 逐行搬移等价与翻译串校验脚本 |
| — | `MOVE-CHECK.md` | — | 9 块原行范围、外部引用清单与等价比对结果 |
| — | `DESIGN.md` | — | 翻译上下文方案、接口设计、离线加载说明与实机截图核对清单 |

---

## 应用顺序

### 1. War3Launcher（基于 `main@afbbff1`）

```powershell
cd D:\Qt\workspace\War3Launcher
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6b\S1-settings-advanced.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6b\S2-settings-chat.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6b\S3-settings-replay.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6b\S4-settings-display.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6b\S5-settings-control.diff
```

### 2. War3Bot（基于 `main@aa4e69d`）

```powershell
cd D:\Qt\workspace\War3Bot
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6b\P1-bot-library.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6b\P2-port.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6b\P3-log.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6b\P4-bot-stats.diff
```

---

## 干净基线顺序 `git apply` 原样输出

### War3Launcher（`afbbff1`）

```text
HEAD is now at afbbff1 发送翻译重构：多语种同时翻译、按勾选顺序与间隔发出，不再吞话
S1-settings-advanced.diff apply exit: 0
S2-settings-chat.diff apply exit: 0
S3-settings-replay.diff apply exit: 0
S4-settings-display.diff apply exit: 0
S5-settings-control.diff apply exit: 0
qmllint S5 after clean apply exit: 0
 M components/SettingsComponent.qml
 M qml.qrc
?? components/settings/SettingsAdvancedTab.qml
?? components/settings/SettingsChatTab.qml
?? components/settings/SettingsControlTab.qml
?? components/settings/SettingsDisplayTab.qml
?? components/settings/SettingsReplayTab.qml
```

### War3Bot（`aa4e69d`）

```text
HEAD is now at aa4e69d 新增准备状态颜色、发送翻译两项实机测试；调试模式可运行时临时切换
P1-bot-library.diff apply --check exit: 0
P1-bot-library.diff apply exit: 0
P2-port.diff apply --check exit: 0
P2-port.diff apply exit: 0
P3-log.diff apply --check exit: 0
P3-log.diff apply exit: 0
P4-bot-stats.diff apply --check exit: 0
P4-bot-stats.diff apply exit: 0
 M main.qml
 M resources.qrc
?? components/BotLibraryPage.qml
?? components/LogPage.qml
?? components/PortPage.qml
?? components/StatsPage.qml
```

---

## 编译与 `qmllint` 校验汇总

- **War3Launcher**（MSVC 32-bit Release / Ninja `-j2`，目标 `War3Launcher`）：S1 全量编译（3m0s）及 S2/S3/S4/S5 增量 `rcc` + 链接全部通过，0 error、0 新增 warning；全部 5 个新文件 + `SettingsComponent.qml` `qmllint` 均退出 0。
- **War3Bot**（MSVC 32-bit Release / Ninja `-j2`，目标 `War3Bot`）：P1 全量编译（1m32s）及 P2/P3/P4 增量 `rcc` + 链接全部通过，0 error、0 新增 warning；全部 4 个新文件 + `main.qml` `qmllint` 均退出 0。

---

## 回滚方式

```powershell
# War3Launcher（逆序）
git apply -R S5-settings-control.diff S4-settings-display.diff S3-settings-replay.diff S2-settings-chat.diff S1-settings-advanced.diff

# War3Bot（逆序）
git apply -R P4-bot-stats.diff P3-log.diff P2-port.diff P1-bot-library.diff
```
