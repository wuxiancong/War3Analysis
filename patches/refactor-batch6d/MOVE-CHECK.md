# Refactor Batch 6d — 逐块六重门禁核对表 (`MOVE-CHECK.md`)

- **仓库与基线**：`War3Launcher main@5da50ff`（`components/RoomComponent.qml` 7,279 → 3,560 行，-51.1%；较 6c 前 11,877 行累计 -70.0%）
- **自动化验证工具**：[`tools/verify_batch6d.py`](tools/verify_batch6d.py)（全部 6 项门禁一次性通过；任何 1 项失败即非零退出）
- **C++ 注册单例（通过 `import War3Launcher.* 1.0` 显式导入）**：`AnimationManager`、`AiControlManager`、`ChatManager`、`ClientManager`、`GlobalConfig`、`MessagePopupComponent`、`MessageType`、`NetworkManager`、`RoomManager`、`SettingsManager`、`ThemeManager`。

---

## D1：`bottomActionBarContainer` → `components/room/RoomListActionBar.qml`

- **原行范围**：`components/RoomComponent.qml:3593-4667`（1,075 行）→ 新文件 1,089 行
- **根元素 id（Gate 6）**：`count=1 ['bottomActionBarContainer']`（主文件实例化保留 `id: bottomActionBarContainer`）
- **左值属性名集合（Gate 2）**：`before=572, after=572, missing={}, extra={}`（仅冒号右边替换，0 左值篡改；新增接口属性均以 `property var` / `property alias` 声明）
- **正向外部引用清单（Gate 3）**：
  | 原隐式引用 | 新接口（`RoomListActionBar.qml`） | 主文件传参 |
  |---|---|---|
  | `roomComponent.*` / 裸 `globalSafeMode` / 裸 `joinRoomAction(` | `property var roomHost: null`（`bottomActionBarContainer.roomHost.*`） | `roomHost: roomComponent` |
- **反向引用清单（Gate 3）**：
  - `chatCommandInput`（外部 11 处）→ 暴露 `property alias chatCommandInput: chatCommandInput`，主文件改为 `bottomActionBarContainer.chatCommandInput`（D2 中进一步通过 `roomListView.chatCommandInput` 转发）。
  - 结果：`forward_undeclared=0 []`, `reverse_bare_ids=0 []`
- **Import 检查（Gate 4）**：`AnimationManager`, `ChatManager`, `GlobalConfig`, `RoomManager`, `SettingsManager`, `ThemeManager` 全部已 import，`missing_war3launcher_imports=0 []`。
- **ListElement 检查（Gate 5）**：`violations=0`。
- **等价比对（Gate 1）**：`Tr strings: 51/51 (46 unique)`；`Non-empty lines: before=966, after=966, tr_lines=43, ref_lines=16, unexpected_diff_lines=0`；`qmllint` 新/主均 exit 0。

---

## D2：`roomListView` → `components/room/RoomListView.qml`

- **原行范围**：D1 后 `components/RoomComponent.qml:3011-3597`（587 行，基线 `3011-4668` 抽 D1 后剩余部分）→ 新文件 601 行
- **根元素 id（Gate 6）**：`count=1 ['roomListView']`（主文件实例化保留 `id: roomListView`）
- **左值属性名集合（Gate 2）**：`before=298, after=298, missing={}, extra={}`
- **正向外部引用清单（Gate 3）**：
  | 原隐式引用 | 新接口（`RoomListView.qml`） | 主文件传参 |
  |---|---|---|
  | `roomComponent.*` / 裸 `getMapCleanName(` / 裸 `getRealFileName(` | `property var roomHost: null`（`roomListView.roomHost.*`） | `roomHost: roomComponent` |
  | `roomModel` | `property var roomModel: null` | `roomModel: roomModel` |
- **反向引用清单（Gate 3）**：
  - `listView`（主文件 7 处：L1011/1024/1109/1227/1908/1971/1974，已逐条核对均指向房间列表 `ListView`）→ 暴露 `property alias listView: listView`，主文件改为 `roomListView.listView`。
  - `chatCommandInput`（主文件 9 处 `bottomActionBarContainer.chatCommandInput`）→ 暴露 `property alias chatCommandInput: bottomActionBarContainer.chatCommandInput`，主文件改为 `roomListView.chatCommandInput`。
  - `bottomActionBarContainer` → 暴露 `property alias bottomActionBarContainer: bottomActionBarContainer`。
  - 结果：`forward_undeclared=0 []`, `reverse_bare_ids=0 []`
- **Import 检查（Gate 4）**：`ClientManager`, `RoomManager`, `ThemeManager` 全部已 import，`missing_war3launcher_imports=0 []`。
- **ListElement 检查（Gate 5）**：`violations=0`。
- **等价比对（Gate 1）**：`Tr strings: 19/19 (17 unique)`；`Non-empty lines: before=533, after=533, tr_lines=19, ref_lines=17, unexpected_diff_lines=0`；`qmllint` 新/主均 exit 0。

---

## D3：`refereeArea` → `components/room/RoomRefereeArea.qml`

- **原行范围**：D2 后 `components/RoomComponent.qml:3370-4358`（989 行，对应基线 `5023-6011`）→ 新文件 1,011 行
- **根元素 id（Gate 6）**：`count=1 ['refereeArea']`（实例化保留 `id: refereeArea`）
- **左值属性名集合（Gate 2）**：`before=397, after=397, missing={}, extra={}`
- **正向外部引用清单（Gate 3）**：
  | 原隐式引用 | 新接口（`RoomRefereeArea.qml`） | 传入方（D3 为 `RoomComponent`，D4 为 `RoomLobbyView`） |
  |---|---|---|
  | `roomComponent.*` / 裸 `globalSafeMode` | `property var roomHost: null`（`refereeArea.roomHost.*`） | `roomHost: roomComponent`（D4 改为 `lobbyView.roomHost`） |
  | `lobbyView.*` | `property var lobbyViewRef: null`（`refereeArea.lobbyViewRef.*`） | `lobbyViewRef: lobbyView` |
  | `lobbyScrollingBackBtn`（2 处 `forceActiveFocus()`） | `property var backBtnRef: null`（`refereeArea.backBtnRef`） | `backBtnRef: lobbyScrollingBackBtn` |
  | `systemMsgModel` / `startClickCooldownTimer` | 同名 `property var` | 同名传入 |
- **反向引用清单（Gate 3）**：
  - **`launchGameTimer`**（外部 2 处：L1390 `restart()`、L1456 `stop()`，拉起 war3 关键定时器）→ `property alias launchGameTimer: launchGameTimer`
  - `lobbyClickAnimation`（外部 1 处）→ `property alias lobbyClickAnimation: lobbyClickAnimation`
  - `quickChatInput`（外部 6 处）→ `property alias quickChatInput: quickChatInput`
  - `quickSystemMsgWrapper`（`lobbyView` 内 1 处）→ `property alias quickSystemMsgWrapper: quickSystemMsgWrapper`
  - 结果：`forward_undeclared=0 []`, `reverse_bare_ids=0 []`
- **Import 检查（Gate 4）**：`ChatManager`, `GlobalConfig`, `NetworkManager`, `RoomManager`, `SettingsManager`, `ThemeManager` 全部已 import（外加 `import "../../animations"` 提供 `BackGroundAnimation`），`missing_war3launcher_imports=0 []`。
- **ListElement 检查（Gate 5）**：`violations=0`。
- **等价比对（Gate 1）**：`Tr strings: 28/28 (21 unique)`；`Non-empty lines: before=881, after=881, tr_lines=26, ref_lines=18, unexpected_diff_lines=0`；`qmllint` 新/主均 exit 0。

---

## D4：`lobbyView` → `components/room/RoomLobbyView.qml`

- **原行范围**：D3 后 `components/RoomComponent.qml:3018-3735`（718 行，对应基线 `4671-6369` 抽 D3 后剩余部分）+ 仅大厅使用的 `component PlayerSlot`（D3 后 `4073-4449`，377 行，对应基线 `6707-7083`）→ 新文件 1,122 行
- **根元素 id（Gate 6）**：`count=1 ['lobbyView']`（主文件实例化保留 `id: lobbyView`，外部 11 处 `lobbyView.*` 零改动）
- **左值属性名集合（Gate 2）**：`before=494, after=494, missing={}, extra={}`
- **正向外部引用清单（Gate 3）**：
  | 原隐式引用 | 新接口（`RoomLobbyView.qml`） | 主文件传参 |
  |---|---|---|
  | `roomComponent.*` / 裸 `debugFocus(` / 裸 `exitRoomAction(` | `property var roomHost: null`（`lobbyView.roomHost.*`） | `roomHost: roomComponent` |
  | `sentinelModel` / `scourgeModel` / `systemMsgModel` / `startClickCooldownTimer` / `contentContainer` / `userProfileView` / `onlinePlayerComponent` | 7 个同名 `property var` | 同名传入 |
- **反向引用清单（Gate 3）**：
  - `globalSlotActionPopup`（外部 20 处）→ `property alias globalSlotActionPopup: globalSlotActionPopup`，主文件改为 `lobbyView.globalSlotActionPopup`
  - `launchGameTimer`（外部 2 处）→ 透传 `property alias launchGameTimer: refereeArea.launchGameTimer`，主文件改为 `lobbyView.launchGameTimer`
  - `lobbyClickAnimation`（外部 1 处）→ 透传 `property alias lobbyClickAnimation: refereeArea.lobbyClickAnimation`，主文件改为 `lobbyView.lobbyClickAnimation`
  - `quickChatInput`（外部 5 处）→ 透传 `property alias quickChatInput: refereeArea.quickChatInput`，主文件改为 `lobbyView.quickChatInput`
  - 结果：`forward_undeclared=0 []`, `reverse_bare_ids=0 []`
- **Import 检查（Gate 4）**：`AiControlManager`, `GlobalConfig`, `MessagePopupComponent`, `MessageType`, `NetworkManager`, `RoomManager`, `SettingsManager`, `ThemeManager` 全部已 import，`missing_war3launcher_imports=0 []`。
- **ListElement 检查（Gate 5）**：`violations=0`。
- **等价比对（Gate 1）**：`Tr strings: 41/41 (38 unique)`；`Non-empty lines: before=1003, after=1003, tr_lines=31, ref_lines=14, unexpected_diff_lines=0`；`qmllint` 新/主均 exit 0。
