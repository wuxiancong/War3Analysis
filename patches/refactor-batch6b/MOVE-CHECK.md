# Refactor Batch 6b — 逐块搬移等价与外部引用核对表 (`MOVE-CHECK.md`)

每块均通过 [`tools/verify_batch6b.py`](tools/verify_batch6b.py) 逐行比对与 `qmllint`（Qt 5.15.2 MSVC 32-bit）检查，确认**0 意外差异行、100% 翻译串保留、0 新增 `qmllint` 告警**。

---

## 一、War3Launcher（基线 `main@4a45368`，`components/SettingsComponent.qml` 10,046 → 532 行）

> **C++ 单例 / 上下文属性（通过 `import War3Launcher.* 1.0` 直接可用）**：
> `ThemeManager`、`SettingsManager`、`MessageType`、`GlobalConfig`、`ProcessHelper`、`VersionManager`、`LanguageManager`、`AnimationManager`、`TranslateManager`、`ReplayManager`、`Base64Images`、`KeyboardHelper`。

### S1：`advancedSettingsComponent` → `components/settings/SettingsAdvancedTab.qml`
- **原行范围**：`components/SettingsComponent.qml:6801-7394`（594 行）→ 新文件 608 行
- **根元素 id**：`id: root`（原 `Column` 无 id，单一根 id）
- **外部引用清单**：
  | 原隐式引用 | 新接口（`SettingsAdvancedTab.qml`） | 主文件传参（`SettingsComponent.qml`） |
  |---|---|---|
  | `settingsComponent.compactMode` / `compactMode` | `property bool compactMode: false`（`root.compactMode`） | `compactMode: settingsComponent.compactMode` |
  | `settingsComponent.windowOverlay` | `property var windowOverlay: null`（`root.windowOverlay`） | `windowOverlay: settingsComponent.windowOverlay` |
  | `advancedSettings` | `property var advancedSettings: null` | `advancedSettings: settingsComponent.advancedSettings` |
  | `mainWindow` (`switchToSettingsTab(0)`) | `property var mainWindowRef: null`（`root.mainWindowRef`） | `mainWindowRef: mainWindow` |
  | C++ 单例 | `MessageType`, `GlobalConfig`, `ThemeManager`, `ProcessHelper`, `VersionManager`, `LanguageManager`, `AnimationManager` | `import War3Launcher.* 1.0` |
- **等价比对结果**：`Translated strings: 12/12 (12 unique)`；`Non-empty lines: before=537, after=537, tr_lines=12, ref_lines=14, unexpected_diff_lines=0`；`qmllint` 新/主均 exit 0。

### S2：`chatSettingsComponent` → `components/settings/SettingsChatTab.qml`
- **原行范围**：`components/SettingsComponent.qml:7397-8334`（938 行，含 `4a45368` 发送翻译重构）→ 新文件 949 行
- **根元素 id**：`id: root`（原 `Column` 无 id，单一根 id）
- **外部引用清单**：
  | 原隐式引用 | 新接口（`SettingsChatTab.qml`） | 主文件传参（`SettingsComponent.qml`） |
  |---|---|---|
  | `settingsComponent.compactMode` / `compactMode` | `property bool compactMode: false`（`root.compactMode`） | `compactMode: settingsComponent.compactMode` |
  | `settingsComponent.windowOverlay` | `property var windowOverlay: null`（`root.windowOverlay`） | `windowOverlay: settingsComponent.windowOverlay` |
  | `chatSettings` | `property var chatSettings: null` | `chatSettings: settingsComponent.chatSettings` |
  | C++ 单例 | `GlobalConfig`, `ThemeManager`, `SettingsManager`, `TranslateManager` | `import War3Launcher.* 1.0` |
- **等价比对结果**：`Translated strings: 29/29 (29 unique)`；`Non-empty lines: before=820, after=820, tr_lines=27, ref_lines=5, unexpected_diff_lines=0`；`qmllint` 新/主均 exit 0。

### S3：`replaySettingsComponent` → `components/settings/SettingsReplayTab.qml`
- **原行范围**：`components/SettingsComponent.qml:8336-10033`（1,698 行）→ 新文件 1,709 行
- **根元素 id**：保留原有 `id: replayColumn` 作为唯一根 id（未新增 `id: root`，规避 4a F1 重复 id 缺陷）
- **外部引用清单**：
  | 原隐式引用 | 新接口（`SettingsReplayTab.qml`） | 主文件传参（`SettingsComponent.qml`） |
  |---|---|---|
  | `settingsComponent.compactMode` / `compactMode` | `property bool compactMode: false`（`replayColumn.compactMode`） | `compactMode: settingsComponent.compactMode` |
  | `settingsComponent.windowOverlay` | `property var windowOverlay: null`（`replayColumn.windowOverlay`） | `windowOverlay: settingsComponent.windowOverlay` |
  | `replaySettings` | `property var replaySettings: null` | `replaySettings: settingsComponent.replaySettings` |
  | C++ 单例 / 模块 | `MessageType`, `ThemeManager`, `SettingsManager`, `ReplayManager`, `Qt.labs.platform as Platform` | `import` 声明 |
- **等价比对结果**：`Translated strings: 85/85 (73 unique)`；`Non-empty lines: before=1569, after=1569, tr_lines=68, ref_lines=14, unexpected_diff_lines=0`；`qmllint` 新/主均 exit 0。

### S4：`displaySettingsComponent` → `components/settings/SettingsDisplayTab.qml`
- **原行范围**：`components/SettingsComponent.qml:461-3287`（2,827 行）→ 新文件 2,841 行
- **根元素 id**：`id: root`（原 `Column` 无 id，单一根 id）
- **外部引用清单**：
  | 原隐式引用 | 新接口（`SettingsDisplayTab.qml`） | 主文件传参（`SettingsComponent.qml`） |
  |---|---|---|
  | `settingsComponent.compactMode` / `compactMode` | `property bool compactMode: false`（`root.compactMode`） | `compactMode: settingsComponent.compactMode` |
  | `settingsComponent.windowOverlay` | `property var windowOverlay: null`（`root.windowOverlay`） | `windowOverlay: settingsComponent.windowOverlay` |
  | `settings` / `indexSettings` / `displaySettings` | `property var settings / indexSettings / displaySettings: null` | 分别传入 `settingsComponent.*` |
  | `accurateScreenInfo` | `property var accurateScreenInfo: ({})` | `accurateScreenInfo: settingsComponent.accurateScreenInfo` |
  | `getDefaultResolutionIndex()` / `getDefaultRefreshRateIndex()` | `property var settingsHost: null`（`root.settingsHost.getDefault*()`） | `settingsHost: settingsComponent` |
  | C++ 单例 / 动画 | `ThemeManager`, `SettingsManager`, `ClickAnimation` | `import War3Launcher.* 1.0`, `import "../../animations"` |
- **等价比对结果**：`Translated strings: 166/166 (142 unique)`；`Non-empty lines: before=2481, after=2481, tr_lines=140, ref_lines=36, unexpected_diff_lines=0`；`qmllint` 新/主均 exit 0。

### S5：`controlSettingsComponent` → `components/settings/SettingsControlTab.qml`
- **原行范围**：`components/SettingsComponent.qml:3290-6798`（3,509 行）→ 新文件 3,524 行
- **根元素 id**：`id: root`（原 `Column` 无 id，单一根 id）
- **外部引用清单**：
  | 原隐式引用 | 新接口（`SettingsControlTab.qml`） | 主文件传参（`SettingsComponent.qml`） |
  |---|---|---|
  | `settingsComponent.compactMode` / `compactMode` | `property bool compactMode: false`（`root.compactMode`） | `compactMode: settingsComponent.compactMode` |
  | `settingsComponent.windowOverlay` | `property var windowOverlay: null`（`root.windowOverlay`） | `windowOverlay: settingsComponent.windowOverlay` |
  | `keySettings` / `controlSettings` | `property var keySettings / controlSettings: null` | `settingsComponent.keySettings` / `controlSettings` |
  | `globalSafeMode` / `pressedKeys` / `releasedKeys` | `property var settingsHost: null`（`root.settingsHost.*`，保持跨切页生命周期不变；`getKeyText` 局部形参 `pressedKeys` 保持局部） | `settingsHost: settingsComponent` |
  | C++ 单例 / JS / 动画 | `ThemeManager`, `Base64Images`, `KeyboardHelper`, `SettingsManager`, `KeyUtil`, `ClickAnimation` | `import` 声明 |
- **等价比对结果**：`Translated strings: 67/67 (53 unique)`；`Non-empty lines: before=3109, after=3109, tr_lines=65, ref_lines=86`（除 `getKeyText` 局部形参 `pressedKeys` 原样保留外 0 意外差异）；`qmllint` 新/主均 exit 0。

---

## 二、War3Bot（基线 `main@31c2813`，`main.qml` 9,285 → 2,906 行）

> **C++ 上下文属性（`setContextProperty` 注册，全局可直接访问）**：
> `war3bot`、`botListModel`、`portListModel`、`logger`、`matchStats`、`dbAdmin`、`testResults`。

### P1：`botLibraryPage` → `components/BotLibraryPage.qml`
- **原行范围**：`main.qml:831-1529`（699 行）→ 新文件 729 行（含 21 行文件内 `component CusButton`）
- **根元素 id**：保留 `id: botLibraryPage`（主文件实例化亦保留 `id: botLibraryPage`）
- **外部引用清单**：
  | 原隐式引用 | 新接口（`BotLibraryPage.qml`） | 主文件传参（`main.qml`） |
  |---|---|---|
  | `root.fontSizeLevel` / `root.scaledFontSize` / `root.showNotification` | `property var rootWindow: null`（`rootWindow.*`） | `rootWindow: root` |
  | `clrPrimary` / `clrDanger` / `clrBorder` / `clrTextDim` | 同名 `property color` | `root.clrPrimary` 等 |
  | `CusButton`（原 `main.qml:8573-8592` 跨页共用 inline component） | 文件内自包含 `component CusButton` | — |
  | C++ 上下文对象 | `war3bot`, `botListModel` | `setContextProperty` |
- **等价比对结果**：`Translated strings: 33/33 (33 unique)`；`Non-empty lines: before=630, after=630, tr_lines=27, ref_lines=39, unexpected_diff_lines=0`；`qmllint` 新/主均 exit 0。

### P2：`portPage` → `components/PortPage.qml`
- **原行范围**：`main.qml:1532-1849`（318 行）→ 新文件 350 行（含 21 行文件内 `component CusButton`）
- **根元素 id**：保留 `id: portPage`（主文件实例化亦保留 `id: portPage`）
- **外部引用清单**：
  | 原隐式引用 | 新接口（`PortPage.qml`） | 主文件传参（`main.qml`） |
  |---|---|---|
  | `root.scaledFontSize` / `root.showNotification` / 裸 `showNotification(` | `property var rootWindow: null`（`rootWindow.*`） | `rootWindow: root` |
  | `clrBorder` / `clrSuccess` / `clrTextDim` | 同名 `property color` | `root.clrBorder` 等 |
  | `botLibraryPage.botInfoMap`（兄弟页跨引用） | `property var botLibraryPageRef: null`（`portPage.botLibraryPageRef.*`） | `botLibraryPageRef: botLibraryPage` |
  | `botDisconnectDialog` / `massDisconnectDialog` | `property var botDisconnectDialog / massDisconnectDialog: null` | 传入主文件弹窗 id |
  | `CusButton` | 文件内自包含 `component CusButton` | — |
  | C++ 上下文对象 | `war3bot`, `portListModel` | `setContextProperty` |
- **等价比对结果**：`Translated strings: 17/17 (15 unique)`；`Non-empty lines: before=288, after=288, tr_lines=15, ref_lines=12, unexpected_diff_lines=0`；`qmllint` 新/主均 exit 0。

### P3：`// === 日志页 ===` → `components/LogPage.qml`
- **原行范围**：`main.qml:5754-6566`（813 行）+ 仅日志页使用的 `MyMenuItem` / `LogTabBtn`（`main.qml:6650-6688`，39 行）→ 新文件 866 行
- **根元素 id**：`id: logPage`（原 `ColumnLayout` 无 id；主文件实例化 `id: logPage`）
- **外部引用清单**：
  | 原隐式引用 | 新接口（`LogPage.qml`） | 主文件传参（`main.qml`） |
  |---|---|---|
  | `root.height` / `root.scaledFontSize` / `root.showNotification` | `property var rootWindow: null`（`rootWindow.*`） | `rootWindow: root` |
  | `mainRect`（`mapToItem(mainRect, ...)`） | `property Item mainRect: null` | `mainRect: mainRect` |
  | `clrPrimary` / `clrBorder` / `clrTextMain` / `clrTextDim` | 同名 `property color` | `root.clrPrimary` 等 |
  | `MyMenuItem` / `LogTabBtn`（原 `main.qml:6650-6688`，仅日志页调用且 `LogTabBtn` 直接访问 `customLogFilterCombo` / `logController`） | 整块迁入 `LogPage.qml` 内部，零外部别名泄露 | 从 `main.qml` 移除 |
  | C++ 上下文对象 / 模块 | `logger`, `War3Bot.Logger 1.0`, `Qt.labs.platform as Platform` | `setContextProperty` / `import` |
- **等价比对结果**：`Translated strings: 58/58 (58 unique)`；`Non-empty lines: before=745, after=745, tr_lines=57, ref_lines=16, unexpected_diff_lines=0`；`qmllint` 新/主均 exit 0。

### P4：`statsPage` → `components/StatsPage.qml`
- **原行范围**：`main.qml:2952-5725`（2,774 行）+ 仅统计页使用的 `HeroSkillEquipPanel` / `PacketStreamPanel` / `TrajMap`（`main.qml:6709-8478`，1,770 行）→ 新文件 4,594 行（含 16 行 `StyledField` + 21 行 `CusButton`）
- **根元素 id**：保留 `id: statsPage`（主文件实例化亦保留 `id: statsPage`，`main.qml` L538 `statsPage.refresh()` 与 L2811/L2916 `statsPage.openLiveRoom(...)` 零改动保持兼容）
- **外部引用清单**：
  | 原隐式引用 | 新接口（`StatsPage.qml`） | 主文件传参（`main.qml`） |
  |---|---|---|
  | `root.scaledFontSize` / `root.showNotification` / `root.width` | `property var rootWindow: null`（`rootWindow.*`） | `rootWindow: root` |
  | `clrPrimary` / `clrCard` / `clrBorder` / `clrTextMain` / `clrTextDim` | 同名 `property color` | `root.clrPrimary` 等 |
  | `HeroSkillEquipPanel` / `PacketStreamPanel` / `TrajMap`（原 `main.qml:6709-8478`，仅统计页调用） | 整块迁入 `StatsPage.qml` 内部 | 从 `main.qml` 移除 |
  | `StyledField` / `CusButton`（跨页共用 inline component） | 文件内自包含（16 行 + 21 行） | — |
  | C++ 上下文对象 | `war3bot`, `matchStats` | `setContextProperty` |
- **等价比对结果**：`Translated strings: 215/215 (183 unique)`；`Non-empty lines: before=4231, after=4231, tr_lines=175, ref_lines=90, unexpected_diff_lines=0`；`qmllint` 新/主均 exit 0。
