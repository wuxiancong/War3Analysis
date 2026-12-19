# Refactor Batch 6d — 架构设计、`property alias` 清单与实机验证清单 (`DESIGN.md`)

- **批次**：Refactor Batch 6d（`RoomComponent.qml` 拆出房间列表与游戏大厅 4 个核心组件，零可见行为变化）
- **基线**：`War3Launcher main@5da50ff`（`D1` → `D4` 按序叠加）

---

## 1. 架构与六重防回归机制

本批拆分的是建房 / 进房 / 准备 / 开局 / 离房的最核心路径（含拉起 `war3.exe` 的 `launchGameTimer` 与槽位操作菜单 `globalSlotActionPopup`）。吸收 4a / 6b / 6c 的全部教训后，[`tools/verify_batch6d.py`](tools/verify_batch6d.py) 对 D1–D4 强制执行 6 道自动门禁（全数 0 失败）：
1. **冒号右侧限定替换 + 逐行搬移等价**：提取脚本与校验脚本均通过 `LHS_BIND_RE` 锁定冒号左侧属性名，仅改冒号右侧表达式与 `qsTr` → `qsTranslate("RoomComponent", ...)`；
2. **左值属性名多重集比对**：D1（572）、D2（298）、D3（397）、D4（494）左值属性名 100% 一致，杜绝 6c 的 `Cannot assign to non-existent property` 问题；
3. **正反向作用域自动检查**：正向未声明 0、反向裸 id 0；
4. **`War3Launcher.*` import 完整性检查**：自动核对原 `RoomComponent.qml` 全部 22 个 `War3Launcher.*` 模块，D4 使用的 `MessagePopupComponent`、`AiControlManager` 等全部显式导入，missing 0；
5. **`ListElement` 常量检查**：4 块及修改后的 `RoomComponent.qml` 均 `violations=0`；
6. **单一根 id 检查**：4 个新文件根元素均恰好 1 个 `id`，无 `Loader` 延迟创建（随 `RoomComponent` 启动即实例化，确保 `launchGameTimer` 等始终常驻）。

---

## 2. `property alias` 完整清单与组件层次

```text
RoomComponent (id: roomComponent)
├── RoomListView (id: roomListView)                  [D2]
│   ├── alias listView                               ← RoomComponent 7 处读写 currentIndex
│   ├── alias chatCommandInput -> bottomActionBarContainer.chatCommandInput  ← RoomComponent 9 处
│   ├── alias bottomActionBarContainer
│   └── RoomListActionBar (id: bottomActionBarContainer)  [D1]
│       └── alias chatCommandInput
└── RoomLobbyView (id: lobbyView)                    [D4] (+ 迁入专属 component PlayerSlot)
    ├── alias globalSlotActionPopup                  ← RoomComponent 20 处打开/定位/关闭槽位弹窗
    ├── alias launchGameTimer -> refereeArea.launchGameTimer          ← RoomComponent L1390/L1456 restart()/stop()
    ├── alias lobbyClickAnimation -> refereeArea.lobbyClickAnimation  ← RoomComponent 1 处
    ├── alias quickChatInput -> refereeArea.quickChatInput            ← RoomComponent 5 处
    └── RoomRefereeArea (id: refereeArea)            [D3]
        ├── alias launchGameTimer                    (RoomManager.requestStartLaunch("QML::launchGameTimer"))
        ├── alias lobbyClickAnimation
        ├── alias quickChatInput
        └── alias quickSystemMsgWrapper              ← RoomLobbyView 内部使用
```

- **Timer 零改动保证**：D1–D4 内所有 `Timer`（含 `launchGameTimer` 及冷却/轮询定时器）的 `interval`、`repeat`、`running`、`triggeredOnStart` 与触发逻辑一字未改；所有块外 `Connections { target: RoomManager ... }` 未动。

---

## 3. 未合并项与疑似 Bug 记录

- **未合并项**：无。D1–D4 全部按计划完成；`RoomComponent.qml` 从 7,279 行降至 3,560 行（保留顶层状态、公共函数、外层 `Connections`、以及 `GamePlayerLiveSlot` 实时对局条）。
- **疑似 Bug**：本批机械搬移过程未发现需记录的新增疑似 bug。

---

## 4. 需要 Claude 执行的实机验证清单（任一项不通过则整批不合入）

1. **QML 零警告检查**：合入编译并同步至 `C:\War3Run` 启动 Launcher 后，核对 `C:\War3Run\War3Launcher\logs\qml_warnings.log` 无新增警告，尤其不得出现 `Type ... unavailable`、`ReferenceError`、`non-existent property`。
2. **房间列表页（D1 + D2）**：`Scripts\Show-LauncherPage.ps1` 截图房间列表页，验证列表渲染、底部操作栏（`RoomListActionBar`）与聊天命令输入框（`roomListView.chatCommandInput`）及列表选中同步（`roomListView.listView`）。
3. **游戏大厅核心流程（D3 + D4）**：依次运行回归测试：
   - `Test-RoomFlow.ps1`（建房 / 进房 / 准备 / 取消准备 / 离房）
   - `Test-RoomCommands.ps1`
   - `Test-HoldSlot.ps1`
   - `Test-ReadyColor.ps1`
   - `Test-RoomViews.ps1`（验证槽位操作弹窗 `lobbyView.globalSlotActionPopup` 及其他房间弹窗）
4. **开局拉起 war3（核心验证 `lobbyView.launchGameTimer`）**：运行 `Scripts\Start-AiGame.ps1 -Hero cm`，确认 `launchGameTimer` 正常触发 `RoomManager.requestStartLaunch("QML::launchGameTimer")`、拉起 `war3.exe` 并走到英雄就位。
5. **大厅聊天与翻译**：运行 `Test-ChatTranslate.ps1`、`Test-ChatTranslateSend.ps1`（验证 `lobbyView.quickChatInput` 与 `RoomRefereeArea` 聊天发送链路）。
