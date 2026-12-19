# Refactor Batch 6c — 逐块搬移等价、正反向作用域与 ListElement 核对表 (`MOVE-CHECK.md`)

每块均通过 [`tools/verify_batch6c.py`](tools/verify_batch6c.py) 的四项自动校验（逐行搬移等价、翻译串多重集、`ListElement` 常量校验、正反向作用域检查）及 `qmllint`（Qt 5.15.2 MSVC 32-bit）。

---

## 一、War3Launcher（基线 `main@933405d`，`components/RoomComponent.qml` 11,877 → 7,253 行）

> **C++ 注册单例（通过 `import War3Launcher.* 1.0` 直接可用）**：
> `ThemeManager`、`SettingsManager`、`RoomManager`、`GameManager`、`ChatManager`、`NetworkManager`、`GlobalConfig`、`MessageType`。

### R1：`chatPopupView` → `components/room/RoomChatPopup.qml`
- **原行范围**：`components/RoomComponent.qml:8334-8679`（346 行）→ 新文件 360 行
- **根元素 id**：保留唯一根 `id: chatPopupView`（主文件实例化保留 `id: chatPopupView`）
- **正向外部引用清单**：
  | 原隐式引用 | 新接口（`RoomChatPopup.qml`） | 主文件传参（`RoomComponent.qml`） |
  |---|---|---|
  | `roomComponent`（含 `target: roomComponent` 与 `.pushFocus` / `.popAndRestoreFocus` / `.replyTarget`） | `property var roomHost: null`（`chatPopupView.roomHost`） | `roomHost: roomComponent` |
  | `debugFocus()` / `sendRoomMessage()` | `chatPopupView.roomHost.debugFocus()` / `sendRoomMessage()` | 同上 |
  | `settingsInput.text.length`（L8352，疑似复制粘贴 bug，原样保留） | `property var settingsInputRef: null` | R1 传 `settingsInput`，R2 改为 `settingsView.settingsInput` |
- **反向引用清单（内部 id 被外部使用）**：
  - `modalChatInput`（外部 4 处：L1480/1484/1560/1561）→ 在 `RoomChatPopup` 暴露 `property alias modalChatInput: modalChatInput`，主文件改为 `chatPopupView.modalChatInput`。
- **校验结果**：
  - 翻译串：`8/8 (8 unique)`（`qsTranslate("RoomComponent", ...)`）
  - 逐行等价：`before=314, after=314, tr_lines=7, ref_lines=10, unexpected_diff_lines=0`
  - `ListElement` 检查：`violations=0`
  - 作用域检查：`forward_undeclared=0 []`, `reverse_bare_ids=0 []`
  - `qmllint`：新/主均 exit 0

### R2：`settingsView` → `components/room/RoomSettingsView.qml`
- **原行范围**：`components/RoomComponent.qml:7674-8331`（658 行）→ 新文件 673 行
- **根元素 id**：保留唯一根 `id: settingsView`（主文件实例化保留 `id: settingsView`）
- **正向外部引用清单**：
  | 原隐式引用 | 新接口（`RoomSettingsView.qml`） | 主文件传参（`RoomComponent.qml`） |
  |---|---|---|
  | `roomComponent.*`（18 个成员） | `property var roomHost: null`（`settingsView.roomHost.*`） | `roomHost: roomComponent` |
  | 裸 `isVip` / 裸 `debugFocus()` | `settingsView.roomHost.isVip` / `settingsView.roomHost.debugFocus()` | 同上 |
- **反向引用清单（内部 id 被外部使用）**：
  - `settingsView` → 实例化保留同名 `id: settingsView`
  - `settingsPasswordInput`（外部 4 处：L958/961/962/1703）→ `property alias settingsPasswordInput: settingsPasswordInput`，主文件改为 `settingsView.settingsPasswordInput`
  - `settingsInput`（外部 3 处：L934/1701 及 `chatPopupView.settingsInputRef`）→ `property alias settingsInput: settingsInput`，主文件改为 `settingsView.settingsInput`
  - `roomSettingsSaveTimer`（外部 2 处：L2155/2166）→ `property alias roomSettingsSaveTimer: roomSettingsSaveTimer`，主文件改为 `settingsView.roomSettingsSaveTimer`
- **校验结果**：
  - 翻译串：`37/37 (25 unique)`
  - 逐行等价：`before=602, after=602, tr_lines=29, ref_lines=52, unexpected_diff_lines=0`
  - `ListElement` 检查：`violations=0`
  - 作用域检查：`forward_undeclared=0 []`, `reverse_bare_ids=0 []`
  - `qmllint`：新/主均 exit 0

### R3：`heroPickView` → `components/room/RoomHeroPickView.qml`
- **原行范围**：`components/RoomComponent.qml:6612-7632`（1,021 行）+ 仅选英雄视图使用的 5 个 inline component `GamePlayerPickSlot` / `CmDraftHeroSlot` / `CmDraftTeamPanel` / `AttributeTabButton` / `HeroAttributeColumn`（`10994-11876`，883 行）→ 新文件 1,921 行
- **根元素 id**：保留唯一根 `id: heroPickView`（主文件实例化保留 `id: heroPickView`，保留外部 53 处 `heroPickView.*` 引用零改动）
- **正向外部引用清单**：
  | 原隐式引用 | 新接口（`RoomHeroPickView.qml`） | 主文件传参（`RoomComponent.qml`） |
  |---|---|---|
  | `roomComponent.*`（`anyModalOpen`、`recordHeroPickVisibilityLog`、`visible`、`showOpponentSdRandomHeroes`） | `property var roomHost: null`（`heroPickView.roomHost.*`） | `roomHost: roomComponent` |
  | `sentinelModel` / `scourgeModel`（各 ×13） | `property var sentinelModel: null` / `property var scourgeModel: null` | 分别传入 `sentinelModel` / `scourgeModel` |
- **反向引用清单**：`heroPoolArea` 原本被 `GamePlayerPickSlot` 和 `HeroAttributeColumn` 引用；该 5 个专属 inline component 整块随 R3 迁入后，外部反向裸引用降为 **0**。
- **校验结果**：
  - 翻译串：`55/55 (41 unique)`
  - 逐行等价：`before=1762, after=1762, tr_lines=45, ref_lines=5, unexpected_diff_lines=0`
  - `ListElement` 检查：`violations=0`
  - 作用域检查：`forward_undeclared=0 []`, `reverse_bare_ids=0 []`
  - `qmllint`：新/主均 exit 0

### R4：`scoreboardPopupView` → `components/room/RoomScoreboardPopup.qml`
- **原行范围**：`components/RoomComponent.qml:8682-10418`（1,737 行）→ 新文件 1,750 行
- **根元素 id**：保留唯一根 `id: scoreboardPopupView`（主文件实例化保留 `id: scoreboardPopupView`）
- **正向外部引用清单**：
  | 原隐式引用 | 新接口（`RoomScoreboardPopup.qml`） | 主文件传参（`RoomComponent.qml`） |
  |---|---|---|
  | `roomComponent.*` / 裸 `debugFocus()` | `property var roomHost: null`（`scoreboardPopupView.roomHost.*`） | `roomHost: roomComponent` |
  | `sentinelModel` / `scourgeModel` | `property var sentinelModel: null` / `property var scourgeModel: null` | 分别传入 `sentinelModel` / `scourgeModel` |
- **反向引用清单**：0 命中。
- **校验结果**：
  - 翻译串：`55/55 (29 unique)`
  - 逐行等价：`before=1636, after=1636, tr_lines=53, ref_lines=4, unexpected_diff_lines=0`
  - `ListElement` 检查：`violations=0`
  - 作用域检查：`forward_undeclared=0 []`, `reverse_bare_ids=0 []`
  - `qmllint`：新/主均 exit 0

---

## 二、War3Bot（基线 `main@cd5fe62`，`main.qml` 2,906 → 1,808 行）

> **C++ 上下文属性（`setContextProperty` 注册）**：`war3bot`、`botListModel`、`portListModel`、`logger`、`matchStats`、`dbAdmin`、`testResults`。
> **翻译策略**：War3Bot 无 `.ts`/`.qm` 文件，全部 `qsTr` 原样保留。

### W1：`// === 设置页 ===`（Tab 3 系统参数）→ `components/SettingsPage.qml`
- **原行范围**：`main.qml:853-1598`（746 行）+ 专属 `ConfigCard`（`2215-2248`，34 行）→ 新文件 833 行（W3 去重 `StyledField`/`CusButton` 后 795 行）
  - 注：`gameListPage`（基线 `1600-1950`）实为 `StackLayout` 中独立于 Tab 3 的 **Tab 4（游戏列表）**，未并入 `SettingsPage.qml` 以保 9 个 Tab 索引不变（详见 `DESIGN.md`）。
- **根元素 id**：`id: settingsPage`（唯一根 id）
- **正向外部引用清单**：`rootWindow: root`（替代 `root.*` 与裸 `showNotification(`）、7 个 `clr*` 颜色属性；专属 `ConfigCard` 随页迁入。
- **反向引用清单**：0 命中。
- **校验结果**：
  - 翻译串：`46/46 (46 unique)`（`qsTr` 原样）
  - 逐行等价：`before=735, after=735, tr_lines=0, ref_lines=42, unexpected_diff_lines=0`
  - `ListElement` 检查：`violations=0`
  - 作用域检查：`forward_undeclared=0 []`, `reverse_bare_ids=0 []`
  - `qmllint`：新/主均 exit 0

### W2：`// === 状态页 ===`（Tab 0 实时概览）→ `components/OverviewPage.qml`
- **原行范围**：`main.qml:591-828`（238 行）+ 专属 `StatusCard` / `DetailLine`（`2130-2192`，63 行）→ 新文件 337 行（W3 去重 `CusButton` 后 316 行）
- **根元素 id**：`id: overviewPage`（唯一根 id）
- **正向外部引用清单**：`rootWindow: root`、`stopConfirmDialog: stopConfirmDialog`、7 个 `clr*` 颜色属性；专属 `StatusCard` / `DetailLine` 随页迁入。
- **反向引用清单**：0 命中。
- **校验结果**：
  - 翻译串：`22/22 (22 unique)`（`qsTr` 原样）
  - 逐行等价：`before=283, after=283, tr_lines=0, ref_lines=14, unexpected_diff_lines=0`
  - `ListElement` 检查：`violations=0`
  - 作用域检查：`forward_undeclared=0 []`, `reverse_bare_ids=0 []`
  - `qmllint`：新/主均 exit 0

### W3：共用小组件去重 → `components/CusButton.qml`、`components/StyledField.qml`
- **逐字段等价核对**：
  | 组件 | 原内联属性与默认值 | 新独立文件属性与默认值 |
  |---|---|---|
  | `CusButton` | `overrideColor: "#2A2A2A"`, `scaleFont: true`, `opacity: enabled ? 1.0 : 0.6`, `font.bold: true`, `font.pixelSize: btn.scaleFont ? root.scaledFontSize(13) : root.dialogFontSize(13)`, `implicitHeight: 42`, `radius: 6`, `color`/`border.color` 逻辑 | 全部外观与默认值逐字段一致；通过 `property var rootWindow: Window.window` 自动绑定窗口（保底 16px） |
  | `StyledField` | `color: "white"`, `padding: 10`, `font.pixelSize: root.scaledFontSize(13)`, `verticalAlignment: TextInput.AlignVCenter`, `Layout.fillWidth: true`, `selectByMouse: true`, `selectionColor: clrPrimary`, `selectedTextColor: "#000000"`, `background` (`#222`/`#1A1A1A`, `radius: 5`, `border.color`) | 全部外观与默认值逐字段一致；通过 `property var rootWindow: Window.window` 自动读取 `clrPrimary`/`clrBorder`/`scaledFontSize`（保底 `#4CAF50`/`#2D2D2D`/16px） |
- **清理副本**：从 `main.qml`、`BotLibraryPage.qml`、`PortPage.qml`、`StatsPage.qml`、`SettingsPage.qml`、`OverviewPage.qml` 共移除 6 份 `CusButton` 与 3 份 `StyledField` 内联定义（`53 insertions(+), 177 deletions(-)`）。
- **校验结果**：全部 8 个涉及文件 `qmllint` 均 exit 0，`War3Bot` 编译与 `resources.qrc` 打包通过。
