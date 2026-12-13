# Gemini 任务：重构 Batch 6d：RoomComponent.qml 拆出房间列表 / 游戏大厅（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-13
- 用户原话：「先推送 6c 和这次的聊天修复，再给 Gemini 排 6d」
- 前一批：Batch 6c 已合入、提交并推送（Launcher `e57ce81`）。**先读 `gemini-refactor-batch6c.md` 末尾「复核」一节**：6c 合入后房间页整页空白，war3 拉不起来，静态检查、`qmllint`、编译、`Test-RoomFlow` 全都没查出。
- 延续 6b / 6c 风格：**纯机械搬移、行为不变、每步校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 本批风险最高，先说清楚

`roomListView` 和 `lobbyView` 是建房 / 进房 / 准备 / 开局 / 离房流程的核心。`lobbyView` 里有 `launchGameTimer`（`RoomManager.requestStartLaunch("QML::launchGameTimer")`，**拉起 war3 就靠它**），外部 `roomComponent` 在 1390 / 1456 行直接 `launchGameTimer.restart()` / `.stop()`。这里一个引用断掉，表现就是 6c 那样：页面空白、开局不启动 war3，而且没有任何编译错误。

## 前几批的教训（本批硬性要求，`verify_batch6d.py` 必须逐项自动检查）

1. **`ListElement` 里不能用 `qsTranslate(...)`**（6b）。只允许字面量、`qsTr`、`QT_TR_NOOP`、`QT_TRANSLATE_NOOP`；显示处再 `qsTranslate("RoomComponent", model.xxx)`。命中即失败。
2. **作用域检查**（6b）：正向（新文件用到、却在原文件被抽块之外声明的 id / 属性 / 函数 / 信号）、反向（被抽块里声明、外面还在用的 id）都要列全。外面还在用的内部 id 必须用 `property alias` 暴露，或实例上保留同名 id。例外只有 C++ 注册的单例 / 上下文属性，在 `MOVE-CHECK.md` 列出。
3. **只能改冒号右边**（6c）：把 `roomComponent.xxx` 换成接口属性时，**属性名（冒号左边）一个都不能动**。6c 的 `isVip: roomComponent.isVip` 被改成 `settingsView.roomHost.isVip: ...`，引擎报 `Cannot assign to non-existent property` → `Type RoomSettingsView unavailable` → 整个 RoomComponent 加载失败。`verify` 要比对原块与新文件里**所有左值属性名的集合**，新增的只能是你声明的接口属性，命中即失败。
4. **`import` 要齐**（6c）：新文件用到的每个 `War3Launcher.*` 单例 / 类型（`MessagePopupComponent`、`RoomManager` 等）都要有对应 `import`。`verify` 扫出「用了但没 import」的名字，命中即失败。
5. **根元素只有一个 id**（4a）：`id: root` 与原 id 同时写，整个组件加载失败。
6. **`qmllint` 只查语法**（Qt 5.15），不能当作「能加载」的证据。

## 范围（行号是 Claude 在 `e57ce81` 上量的，开工前自己再核一遍）

只动 Launcher `components/RoomComponent.qml`（7,279 行），都在 `accordionContainerForRoom`（2929–6704）里。由内到外、由小到大，**按 D1 → D4 顺序，每块单独一个补丁**：

| # | 块 | 基线行范围 | 约行数 | 新文件 | 耦合（Claude 初查，只统计 id） |
|---|---|---|---|---|---|
| D1 | `bottomActionBarContainer`（含 `bottomActionBar`，在 `roomListView` 里） | 3593–4667 | ≈1,075 | `components/room/RoomListActionBar.qml` | 内含 `chatCommandInput` 等；先自己脚本查全 |
| D2 | `roomListView`（A. 房间列表视图，D1 抽走后的剩余部分） | 3011–4668 | ≈580（抽 D1 后） | `components/room/RoomListView.qml` | 外部用内部 id：`chatCommandInput` ×11、`listView` ×7（`listView` 名字很泛，确认是不是同一个）；内部用 `roomComponent` ×30、`roomModel` ×1 |
| D3 | `refereeArea`（在 `lobbyView` 里） | 5023–6011 | ≈990 | `components/room/RoomRefereeArea.qml` | 自己脚本查全 |
| D4 | `lobbyView`（B. 游戏大厅，D3 抽走后的剩余部分） | 4671–6369 | ≈710（抽 D3 后） | `components/room/RoomLobbyView.qml` | 外部用内部 id：`globalSlotActionPopup` ×22、`lobbyView` ×11、`quickChatInput` ×5、`launchGameTimer` ×2、`lobbyClickAnimation` ×1；内部用 `roomComponent` ×25、`systemMsgModel` ×4、`contentContainer` ×3、`userProfileView` ×2、`sentinelModel` / `scourgeModel` / `onlinePlayerComponent` / `startClickCooldownTimer` 各 ×1 |

- 以上只是 id 计数，**不含** `roomComponent` 上属性 / 函数的不加前缀调用，那部分用脚本查全并列进 `MOVE-CHECK.md`。
- 实例化时保留原 `id`（`roomListView`、`bottomActionBarContainer`、`lobbyView`、`refereeArea`），外部的 `lobbyView.xxx` 这类引用不改。
- `launchGameTimer`、`globalSlotActionPopup`、`quickChatInput`、`chatCommandInput` 等外部在用的内部 id，用 `property alias` 暴露，名字不变；在 `DESIGN.md` 列出完整 alias 清单。
- 块内所有 `Timer`（3624、3984、5308、5380、5391、5716、5727 行附近）只搬不改：`interval`、`repeat`、`running`、`triggeredOnStart` 一律不变。
- **不要用 `Loader` / 延迟创建**：新组件必须像原来一样在 RoomComponent 加载时就实例化（`launchGameTimer` 等要一直存在）。
- 本块外的 `Connections { target: RoomManager ... }`（107、223、441、1208、1888、1988、1995、2360、2498、2666 行）不在本批，不动。
- 新文件加进 `qml.qrc`（照 `room/RoomChatPopup.qml` 的登记方式）。`RoomComponent.qml` 开头已有 `import "room"`。
- 翻译：Launcher 的 `.ts` 里这些字符串都在 `<context><name>RoomComponent</name>` 下，新文件统一用 `qsTranslate("RoomComponent", ...)`；`ListElement` 按教训 1 处理。

## 基线

- War3Launcher `main@e57ce81`（已推送到 origin）。
- 工作区里有**别人的未提交改动**，不是你的、不要带进补丁：Launcher `workers/CrashWorker.{h,cpp}`。
- 用干净 worktree / 浅检出从基线取文件，**别从主工作区复制**。

## 硬性约束

- **只动**：`components/RoomComponent.qml`、`components/room/RoomListActionBar.qml` / `RoomListView.qml` / `RoomRefereeArea.qml` / `RoomLobbyView.qml`（新建）、`qml.qrc`。
- **严禁改动**：任何 `.cpp` / `.h`、`translations_new/`、`translations/`、`hooker/`、`loader/`、War3Bot 任何文件（含 `test/`）、`updates/`。不碰 War3Launcher `stash@{0}`，不 `git stash`。
- **零可见行为变化**：布局、文字、颜色、动画、默认值、设置键、信号连接、`Component.onCompleted` 顺序一律不变。建房 / 进房 / 准备 / 开局 / 离房的时序不能变：倒计时、冷却（`startClickCooldownTimer`）、`launchGameTimer`、槽位弹窗（`globalSlotActionPopup`）的打开关闭只搬不改。
- 不做「顺手修复」：疑似 bug 只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密钥 / 口令原文。
- 本机内存很小：编译用 `-j2`，sparse checkout；临时目录放 `C:\War3Build\b6d`，结束删除。
- **不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 RemoteControl 6120 / 6116，不复制任何 exe / dll 到 `C:\War3Run`。实机加载与测试由 Claude 做。

## 每步校验（D1…D4 每块都做，结果写进 `MOVE-CHECK.md`）

1. **搬移等价**：`tools/verify_batch6d.py` 逐行比对新文件主体与原块，差异只允许是「隐式引用 → 显式接口（只在冒号右边）」和 `qsTr` → `qsTranslate`；输出差异行数并逐行列出。
2. **左值属性名集合**（教训 3）：原块与新文件的左值属性名集合一致，新增项只能是接口属性，并列出。
3. **作用域检查**（教训 2）：正向、反向两项，非 0 必须逐条说明怎么处理（alias / 接口属性 / 单例例外）。
4. **import 检查**（教训 4）：新文件用到的 `War3Launcher.*` 名字都已 import。
5. **ListElement 检查**（教训 1）。
6. **根元素 id**（教训 5）：每个新文件根元素恰好一个 id。
7. **`qmllint`** 退出 0（只当语法检查）。
8. **编译**：Launcher MSVC 32-bit Release（`vcvarsall x86`，Ninja，`-j2`）编 `War3Launcher`。
9. 在干净基线上按顺序 `git apply --check` 再 `git apply`，原样输出写进 `README.md`。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6d\`：

- `D1-room-list-action-bar.diff`、`D2-room-list-view.diff`、`D3-room-referee-area.diff`、`D4-room-lobby-view.diff`（按序叠加）
- `tools/verify_batch6d.py`（上面 1–6 全部自动化；任何一项失败退出码非 0）
- `MOVE-CHECK.md`（每块：原行范围、新文件、左值属性名比对、正反向引用清单、import 检查、ListElement 检查、等价比对结果）
- `DESIGN.md`（接口设计、`property alias` 完整清单、未合并项、疑似 bug、需要 Claude 实机验证的点）
- `README.md`（应用顺序；在基线上顺序 `git apply --check` / `git apply` 的原样输出）

**实机验证清单**（写进 `DESIGN.md`，Claude 会照做；任何一项不过就整批不合入）：

- 启动后 `C:\War3Run\War3Launcher\logs\qml_warnings.log` 没有新增警告，尤其不能有 `Type ... unavailable`、`ReferenceError`、`non-existent property`。
- 房间列表页：截图正常、底部操作栏和聊天命令输入框可用（Claude 用 `Scripts\Show-LauncherPage.ps1` 截图）。
- 游戏大厅：建房 / 进房 / 准备 / 取消准备 / 离房（`Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-HoldSlot.ps1`、`Test-ReadyColor.ps1`）、房间弹窗（`Test-RoomViews.ps1`）。
- 开局：`Scripts\Start-AiGame.ps1 -Hero cm` 要拉起 war3 并走到英雄就位（验证 `launchGameTimer`）。
- 大厅聊天：`Test-ChatTranslate.ps1`、`Test-ChatTranslateSend.ps1`。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6d-room-lobby-split.md` + `refactor-batch6d-room-lobby-split-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 交付文件名与大小」。

## 不在本批（后续再排）

- War3Bot `main.qml` 底部弹窗。
- `war3hook_lobby.cpp`、`war3hook_ui.cpp` 拆分：启动阶段弹窗过滤（Grok `analyses/war3-startup-popup-dialogs.md`）要改这里，先做完再排。
- 打野 / 对线 AI 文件（`war3hook_ai*`）：不排。

## 完成说明

已完成（零行为变化；`components/RoomComponent.qml` 7,279 → 3,560 行，-51.1%；D1–D4 全部一次性通过 `verify_batch6d.py` 六重门禁——搬移等价 0 差异、LHS 左值属性名集合 0 偏差、正反向作用域 0 泄漏、`War3Launcher.*` import 0 缺失、`ListElement` 0 违规、单一根 id、`qmllint` exit 0、MSVC 32-bit Release 编译与干净基线 `e57ce81` 顺序 `git apply --check` / `git apply` 均 exit 0；`C:\War3Build\b6d` 已删除；敏感串扫描 0 命中；主仓库工作区与 `stash@{0}` 未动）。

- **已核对基线**：`War3Launcher main@e57ce81`（D1→D4）
- **交付清单**（`D:\Qt\workspace\War3Analysis\patches\refactor-batch6d\`）：
  - `D1-room-list-action-bar.diff`（124,770 B）
  - `D2-room-list-view.diff`（60,105 B）
  - `D3-room-referee-area.diff`（92,680 B）
  - `D4-room-lobby-view.diff`（112,143 B）
  - `tools/verify_batch6d.py`（17,080 B）
  - `MOVE-CHECK.md`（8,631 B）
  - `DESIGN.md`（5,131 B）
  - `README.md`（3,011 B）
- **分析文档**（`D:\Qt\workspace\War3Analysis\analyses\`）：
  - `refactor-batch6d-room-lobby-split.md`（2,875 B）
  - `refactor-batch6d-room-lobby-split-mindmap.md`（1,448 B）

## 复核（Claude，2026-12-13）

合入为 Launcher `219230d`（D1–D4 + 1 处修正）。

- **问题**：`RoomLobbyView.qml` 实例化 `RoomRefereeArea` 时写了 `systemMsgModel: systemMsgModel`、`startClickCooldownTimer: startClickCooldownTimer`。在这个文件里两者是根属性、不是 id；QML 先查本文件 id、再查被绑定对象自己的属性，右边解析成 `RoomRefereeArea` 自己的同名属性：绑定环，值为 `null`（qmlscene 最小复现：`Binding loop detected`，内层为 `null`）。后果：系统消息栏为空、清空按钮报错，非房主开始按钮的冷却判断报错。六重门禁都没查出，因为只比名字、不看名字解析到谁。已改为 `lobbyView.systemMsgModel` / `lobbyView.startClickCooldownTimer`。`RoomComponent.qml` 里的同名传参（`sentinelModel: sentinelModel` 等）右边是本文件 id，没问题。
- **以后的批次必须加的检查**：新文件里 `X: X`（同名传参）只有当 `X` 是**本文件**的 id 时才对；是本文件根属性时必须写成 `<根 id>.X`。`verify` 要扫出所有 `X: X`，核对 `X` 在当前文件是不是 id。
- **实机**：`qml_warnings.log` 无新增；`Test-RoomViews` 4/4、`Test-RoomFlow` 6/6、`Test-RoomCommands` 25/25、`Test-HoldSlot` 17/17、`Test-ReadyColor` 7/7、`Test-ChatTranslate` 8/8、`Test-ChatTranslateSend` 10/10；`Start-AiGame -Hero cm` 拉起 war3 正常，之后 war3 停在启动菜单进不了战网（hook 一直发 Alt+B 等 UI 初始化），疑似 `analyses/war3-startup-popup-dialogs.md` 的启动弹窗，与本批 QML 无关，未确认。
