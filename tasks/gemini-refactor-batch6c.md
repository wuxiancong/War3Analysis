# Gemini 任务：重构 Batch 6c：RoomComponent.qml 拆出 4 个视图 + War3Bot main.qml 收尾（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-13
- 用户原话：「接下来继续让 Gemini 重构吗？」→「Commit, then 6c」
- 前一批：Batch 6b 已合入并提交（Launcher `933405d`、War3Bot `cd5fe62`），复核记录见 `gemini-refactor-batch6b.md` 末尾，**先读那一节**，尤其是下面「6b 的两个教训」。
- 延续 6b 风格：**纯机械搬移、行为不变、每步校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 6b 的两个教训（本批硬性要求）

1. **`ListElement` 里不能用 `qsTranslate(...)`**。Qt 5.15 的 `ListElement` 属性值必须是常量，只认 `qsTr` / `QT_TR_NOOP` / `QT_TRANSLATE_NOOP`；用了 `qsTranslate` 会报 `ListElement: cannot use script for property value`，**整个组件加载失败**（6b 里 War3Bot 界面直接起不来，Launcher 设置页会整页空白）。静态检查、`qmllint`、编译**都查不出**。
   - 做法：`ListElement` 里用 `QT_TRANSLATE_NOOP("<原上下文>", "...")`，在**显示处**用 `qsTranslate("<原上下文>", model.xxx)`；War3Bot 没有翻译文件，`ListElement` 里直接保留 `qsTr`。
   - `verify_batch6c.py` 必须扫出所有 `ListElement { ... }` 块里的 `qsTranslate(`，命中即失败。同理扫 `ListElement` 里任何函数调用 / 表达式（只允许字面量、`qsTr`、`QT_TR_NOOP`、`QT_TRANSLATE_NOOP`）。
2. **Qt 5.15 的 `qmllint` 只查语法**，查不出未解析的引用。6b 的 `SettingsReplayTab` 留了一个隐式 `settingsComponent` 引用，`qmllint` 照样 0。
   - `verify_batch6c.py` 必须做作用域检查：原文件里在被抽块**之外**声明的 id / 属性 / 函数 / 信号，新文件里仍在用却没声明的，逐个列出（Claude 6b 复核用的方法，见 6b 复核节）。允许的例外只有 C++ 注册的单例 / 上下文属性，要在 `MOVE-CHECK.md` 里列出来。
   - 反向也要查：被抽块**里面**声明的 id，原文件剩余部分或其他新文件还在用的，必须改成 `property alias` 暴露，或在实例上保留同名 id，并逐个列出。

## 范围（行号是 Claude 在基线上量的，开工前自己再核一遍）

### Launcher：`components/RoomComponent.qml`（11,877 行）

本批只抽 4 个相对独立的视图（`accordionContainerForRoom` 里的子项）。**`roomListView`（2985–4642）和 `lobbyView`（4645–6343）不在本批**：它们是建房 / 进房 / 离房流程的核心，留给 6d。

| # | 视图 id | 基线行范围 | 约行数 | 新文件 | 耦合（Claude 初查） |
|---|---|---|---|---|---|
| R1 | `chatPopupView`（// 5. 聊天窗口） | 8334–8679 | ≈346 | `components/room/RoomChatPopup.qml` | 外部用内部 id `modalChatInput` ×4；内部用 `roomComponent` ×5、`settingsInput` ×1 |
| R2 | `settingsView`（// 4. 修改房间） | 7674–8331 | ≈658 | `components/room/RoomSettingsView.qml` | 外部用内部 id `settingsPasswordInput` ×6、`settingsView` ×4、`settingsInput` ×4、`roomSettingsSaveTimer` ×2；内部用 `roomComponent` ×52 |
| R3 | `heroPickView`（D. 英雄选择视图） | 6612–7632 | ≈1,021 | `components/room/RoomHeroPickView.qml` | 外部用 `heroPickView` ×53；内部用 `sentinelModel` ×13、`scourgeModel` ×13、`roomComponent` ×3 |
| R4 | `scoreboardPopupView`（游戏数据） | 8682–10418 | ≈1,737 | `components/room/RoomScoreboardPopup.qml` | 内部用 `roomComponent` ×2、`sentinelModel` / `scourgeModel` 各 ×1 |

以上计数只统计 id，**不含** `roomComponent` 上属性 / 函数的不加前缀调用，那部分自己用脚本查全。顺序从 R1 到 R4（由小到大）。实例化时保留原 `id`（`chatPopupView`、`settingsView`、`heroPickView`、`scoreboardPopupView`），保证外部 `heroPickView.xxx` 这类引用不改。

`components/room/` 下已有 `CreateRoomDialog.qml`、`FloatingPulseButton.qml`，`RoomComponent.qml` 开头已有 `import "room"`。新文件加进 `qml.qrc`（照 `room/CreateRoomDialog.qml` 的登记方式）。

翻译：Launcher 的 `.ts` 里这些字符串都在 `<context><name>RoomComponent</name>` 下，新文件统一用 `qsTranslate("RoomComponent", ...)`；`ListElement` 按上面教训 1 处理。

### War3Bot：`main.qml`（2,906 行）

| # | 内容 | 基线行范围 | 约行数 | 新文件 |
|---|---|---|---|---|
| W1 | `// === 设置页 ===`（系统参数，含 `gameListPage`） | 852–1951 | ≈1,100 | `components/SettingsPage.qml` |
| W2 | `// === 状态页 ===`（实时概览） | 590–829 | ≈240 | `components/OverviewPage.qml` |
| W3 | 共用小组件 `CusButton`（2194 起）、`StyledField`（2084 起） | — | ≈40 | `components/CusButton.qml`、`components/StyledField.qml` |

- W3：把 6b 里内联进 `BotLibraryPage` / `PortPage` / `StatsPage` 的 `CusButton` / `StyledField` 副本删掉，改用新文件；`main.qml` 里的 inline `component` 定义也删掉，改用新文件。外观、属性默认值一律不变（逐字段比对，写进 `MOVE-CHECK.md`）。
- 其余 inline component（`NavBtn`、`MiniStat`、`StatusCard`、`DetailLine`、`ConfigCard`、`Legend`）：只被 W1 / W2 用到的随页搬走；跨页用的按 W3 同样方式单独成文件，并在 `DESIGN.md` 说明。
- 实例化时保留原 id。War3Bot 没有翻译文件，`qsTr` 原样保留即可（不用 `qsTranslate`）。
- 新文件加进 `resources.qrc`。

## 基线

- War3Launcher `main@933405d`（未推送，本地仓库）。
- War3Bot `main@cd5fe62`（未推送，本地仓库）。
- 工作区里有**别人的未提交改动**，不是你的、不要带进补丁：Launcher `workers/CrashWorker.{h,cpp}`；War3Bot `src/client.cpp`。
- 用干净 worktree / 浅检出从基线取文件（从本地仓库 clone，基线还没推到远端），**别从主工作区复制**。

## 硬性约束

- **只动**：Launcher `components/RoomComponent.qml`、`components/room/Room*.qml`（新建 4 个）、`qml.qrc`；War3Bot `main.qml`、`components/SettingsPage.qml` / `OverviewPage.qml` / `CusButton.qml` / `StyledField.qml`（新建）及按上文需要新建的共用小组件文件、`components/BotLibraryPage.qml` / `PortPage.qml` / `StatsPage.qml`（只删 W3 的内联副本、改用新文件）、`resources.qrc`。
- **严禁改动**：任何 `.cpp` / `.h`、`translations_new/`、`translations/`、`hooker/`、`loader/`、War3Bot `test/`、`updates/`。不碰 War3Launcher `stash@{0}`，不 `git stash`。
- **零可见行为变化**：布局、文字、颜色、动画、默认值、设置键、信号连接、`Component.onCompleted` 顺序一律不变。RoomComponent 的房间流程（建房 / 进房 / 准备 / 开局 / 离房）不能有任何时序变化：对话框打开关闭、`roomSettingsSaveTimer`、选英雄倒计时等逻辑只搬不改。
- 根元素只有一个 id（4a F1 教训：`id: root` 与原 id 同时写会让整个组件加载失败）。
- 不做「顺手修复」：疑似 bug 只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密钥 / 口令原文。
- 本机内存很小：编译用 `-j2`，sparse checkout；临时目录放 `C:\War3Build\b6c`，结束删除。
- **不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 RemoteControl 6120 / 6116，不复制任何 exe / dll 到 `C:\War3Run`。实机加载与截图由 Claude 做。

## 每步校验

每抽一块（R1…R4、W1…W3）都做：

1. **搬移等价**：`tools/verify_batch6c.py` 逐行比对新文件主体与原块，差异只允许是隐式引用 → 显式接口、`qsTr` → `qsTranslate`（仅 Launcher）的替换；输出差异行数。
2. **作用域检查**（教训 2）：正向、反向两项，结果写进 `MOVE-CHECK.md`，非 0 必须逐条说明。
3. **ListElement 检查**（教训 1）：新文件和改后的主文件里 `ListElement` 内没有任何函数调用 / 表达式（字面量、`qsTr`、`QT_TR_NOOP`、`QT_TRANSLATE_NOOP` 除外）。
4. **`qmllint`** 退出 0（只当语法检查）。
5. **编译**：Launcher MSVC 32-bit Release（`vcvarsall x86`，Ninja，`-j2`）编 `War3Launcher`；War3Bot 编 `War3Bot`。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6c\`：

- `R1-room-chat-popup.diff` … `R4-room-scoreboard.diff`（Launcher，按序叠加）
- `W1-bot-settings-page.diff`、`W2-bot-overview-page.diff`、`W3-bot-shared-components.diff`（War3Bot，按序叠加）
- `tools/verify_batch6c.py`
- `MOVE-CHECK.md`（每块：原行范围、新文件、正反向外部引用清单、ListElement 检查、等价比对结果）
- `DESIGN.md`（接口设计、`property alias` 清单、未合并项、需要 Claude 实机验证的点）
- `README.md`（应用顺序；在基线上顺序 `git apply --check` 的原样输出）

**实机验证清单**（写进 `DESIGN.md`，Claude 会照做）：至少覆盖——R1 房间里打开 / 关闭聊天弹窗并发一句话；R2 房主打开修改房间、改密码并保存；R3 开局进入选英雄界面（`Scripts\Start-AiGame.ps1 -Hero cm` 会走到）；R4 打开游戏数据面板；War3Bot 系统参数页改一个值再改回、实时概览页数据刷新。Claude 另会跑 `War3Bot\test\scripts\Test-BotPages.ps1`（9 页加载 + 无 QML 报错）和房间流程回归 `Test-RoomFlow.ps1`。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6c-room-split.md` + `refactor-batch6c-room-split-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 交付文件名与大小」。

## 不在本批（后续再排）

- `RoomComponent.qml` 的 `roomListView`、`lobbyView`（含 `refereeArea`、`bottomActionBar`）：6d。
- War3Bot `main.qml` 底部弹窗。
- `war3hook_lobby.cpp`、`war3hook_ui.cpp` 拆分：启动阶段弹窗过滤（Grok `analyses/war3-startup-popup-dialogs.md`）要改这里，先做完再排。
- 打野 / 对线 AI 文件（`war3hook_ai*`）：不排。

## 完成说明

已完成（零行为变化；`RoomComponent.qml` 11,877 → 7,253 行、`War3Bot/main.qml` 2,906 → 1,808 行；全部通过 `verify_batch6c.py` 的逐行等价 / `ListElement` 0 违规 / 正反向作用域 0 泄漏检查、`qmllint` exit 0、MSVC 32-bit Release 编译与干净基线顺序 `git apply --check` / `git apply`；`C:\War3Build\b6c` 已删除；敏感串扫描 0 命中；主仓库工作区与 `stash@{0}` 未动）。

- **已核对基线**：`War3Launcher main@933405d`（R1→R4）、`War3Bot main@cd5fe62`（W1→W3）
- **交付清单**（`D:\Qt\workspace\War3Analysis\patches\refactor-batch6c\`）：
  - `R1-room-chat-popup.diff`（28,924 B）
  - `R2-room-settings.diff`（69,726 B）
  - `R3-room-hero-pick.diff`（225,710 B）
  - `R4-room-scoreboard.diff`（208,193 B）
  - `W1-bot-settings-page.diff`（81,598 B）
  - `W2-bot-overview-page.diff`（28,310 B）
  - `W3-bot-shared-components.diff`（11,012 B）
  - `tools/verify_batch6c.py`（14,063 B）
  - `MOVE-CHECK.md`（10,229 B）
  - `DESIGN.md`（6,313 B）
  - `README.md`（4,971 B）
- **分析文档**（`D:\Qt\workspace\War3Analysis\analyses\`）：
  - `refactor-batch6c-room-split.md`（3,152 B）
  - `refactor-batch6c-room-split-mindmap.md`（1,653 B）

## 复核（Claude，2026-12-13）

合入后实机发现**房间页整页空白**（进房后「房间」Tab 只有背景；房间里的 war3 拉起处理器随之不存在，开局不会启动 war3）。静态检查、`qmllint`、编译、`Test-RoomFlow`（走 C++ / RemoteControl）都没查出。

- **根因**：`RoomSettingsView.qml` 469 / 487 / 575 / 620 四处，`roomComponent.` → `settingsView.roomHost.` 的替换把**冒号左边的属性名**也改了：原 `isVip: roomComponent.isVip` 变成 `settingsView.roomHost.isVip: settingsView.roomHost.isVip`，引擎报 `Cannot assign to non-existent property "settingsView"` → `Type RoomSettingsView unavailable` → RoomComponent 加载失败。已改回 `isVip: settingsView.roomHost.isVip`。
- **另一处**：`RoomHeroPickView.qml`、`RoomSettingsView.qml` 用了 `MessagePopupComponent` 但没 `import War3Launcher.MessagePopupComponent 1.0`（只在弹提示时报 ReferenceError）。已补。
- **以后的批次必须加的检查**：
  1. 替换只能改表达式（冒号右边），不能改属性名；`verify` 要比对原文件与新文件**左值属性名**的集合，新增的只能是接口属性（`roomHost` 等）。
  2. 新文件用到的 `War3Launcher.*` 单例都要有对应 `import`。
  3. 「能加载」以实机为准：Launcher 现在把 QML 引擎警告写进 `logs\qml_warnings.log`（Release 版以前不落盘），出现 `Type ... unavailable` 即失败。
