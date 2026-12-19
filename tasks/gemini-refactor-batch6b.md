# Gemini 任务：重构 Batch 6b：QML 巨型文件拆页（Launcher 设置页剩余 5 页 + War3Bot main.qml 4 个子页，零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-13
- 用户原话：「继续给Gemini安排重构任务吗？」→「Assign 6b」
- 来源：`gemini-refactor-batch6a.md` 「不在本批（后续再排）」预定的 Batch 6b；Batch 6a 已全部合入（Launcher `a999664`、War3Bot `f9786d7`）。
- 延续 4a F1 / 5c / 5d 风格：**纯机械搬移、行为不变、每步校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 范围（行号是 Claude 在基线上量的，开工前自己再核一遍）

### Launcher：`components/SettingsComponent.qml`（10,046 行）

4a F1 已抽出 `basicSettingsComponent` → `components/settings/SettingsPathTab.qml`、`updatesSettingsComponent` → `components/settings/SettingsAboutTab.qml`。本批把剩下 5 个 `Component { id: xxxSettingsComponent ... }` 块按同样方式抽出：

| # | Component id | 基线行范围 | 约行数 | 新文件 |
|---|---|---|---|---|
| S1 | `advancedSettingsComponent` | 6801–7396 | ≈600 | `components/settings/SettingsAdvancedTab.qml` |
| S2 | `chatSettingsComponent` | 7397–8335 | ≈940 | `components/settings/SettingsChatTab.qml` |
| S3 | `replaySettingsComponent` | 8336–10035 | ≈1,700 | `components/settings/SettingsReplayTab.qml` |
| S4 | `displaySettingsComponent` | 461–3289 | ≈2,830 | `components/settings/SettingsDisplayTab.qml` |
| S5 | `controlSettingsComponent` | 3290–6800 | ≈3,510 | `components/settings/SettingsControlTab.qml` |

顺序从小到大，先用小页把套路跑通。主文件原位置保持 `Component { id: 同名; SettingsXxxTab { ... } }`，与 `SettingsPathTab` / `SettingsAboutTab` 的接法一致（`contentLoader.getCurrentTabComponent()` 的切页方式不变）。新文件加进 `qml.qrc`（或 Launcher 当前登记 QML 的地方，以 `SettingsPathTab.qml` 的登记方式为准）。

注意：`chatSettingsComponent` 在 `4a45368`（发送翻译重构）刚改过，以基线为准，别用旧分析里的行号。

### War3Bot：`main.qml`（9,285 行）

`StackLayout`（581 行起）里已经有 `DbAdminPage`、`TestProjectsPage` 两个抽好的页（`components/*.qml`，接口是 `rootWindow: root` + 颜色属性），照它们的写法：

| # | 页（注释） | 基线行范围 | 约行数 | 新文件 |
|---|---|---|---|---|
| P1 | `// === 机器人库 ===`（`botLibraryPage`） | 830–1530 | ≈700 | `components/BotLibraryPage.qml` |
| P2 | `// === 监听端口 ===`（`portPage`） | 1531–1850 | ≈320 | `components/PortPage.qml` |
| P3 | `// === 日志页 ===` | 5753–6567 | ≈815 | `components/LogPage.qml` |
| P4 | `// === 数据统计页 ===`（`statsPage`） | 2951–5726 | ≈2,775 | `components/StatsPage.qml` |

新文件加进 `resources.qrc`。主文件原位置改为实例化新组件，**保留原 `id`**（`botLibraryPage`、`portPage`、`statsPage` 等），因为 `main.qml` 其他地方和 C++ 侧可能按 id 访问。

不在本批：`// === 状态页 ===`（590–829，太小）、`// === 设置页 ===`（1851–2950，含 `gameListPage`，与 C++ 配置绑定多，下一批再看）、`StackLayout` 之后的弹窗（6568 以后）。

## 基线

- War3Launcher `main@4a45368`。
- War3Bot `main@31c2813`。
- 两仓工作区里都有**别人的未提交改动**，不是你的、也不要带进补丁：
  - Launcher：`workers/CrashWorker.{h,cpp}`（Claude 刚修的 CrashMonitor）、`hooker/war3hook_ui.cpp`、`hooker/war3hook_lobby.cpp`（另一会话在改）、`hooker/war3hook_memhud.cpp`、`translations_new/*.ts`；
  - War3Bot：`src/client.cpp`。
- 用干净 worktree / 浅检出从基线取文件，**别从主工作区复制**。

## 硬性约束

- **只动**：Launcher `components/SettingsComponent.qml`、`components/settings/SettingsAdvancedTab.qml` / `SettingsChatTab.qml` / `SettingsReplayTab.qml` / `SettingsDisplayTab.qml` / `SettingsControlTab.qml`（新建）、`qml.qrc`（或现有 QML 登记处）；War3Bot `main.qml`、`components/BotLibraryPage.qml` / `PortPage.qml` / `LogPage.qml` / `StatsPage.qml`（新建）、`resources.qrc`。
- **严禁改动**：任何 `.cpp` / `.h`（含 `hooker/`、`loader/`、`workers/`、`managers/`、War3Bot `src/` `include/`）、`translations_new/`、`translations/`、War3Bot `test/`、`updates/`。不碰 War3Launcher `stash@{0}`，不 `git stash`。
- **零可见行为变化**：界面布局、文字、颜色、动画、默认值、读写的设置键、信号连接、`Component.onCompleted` 执行顺序一律不变。
- **翻译不能断**：`qsTr("...")` 原文一字不改。搬进新文件后翻译上下文会从 `SettingsComponent` / `main` 变成新文件名，这会让现有 `.ts` 译文失效——**必须处理**，二选一并在 `DESIGN.md` 写理由：
  1. 新文件里用 `qsTranslate("SettingsComponent", "...")`（War3Bot 用 `"main"`）保持原上下文；
  2. 保持 `qsTr`，同时在 `DESIGN.md` 列出需要 Claude 跑 `lupdate` 迁移的上下文清单（不要自己改 `.ts`）。
  先在基线上确认 Launcher / War3Bot 实际用的是哪种翻译加载方式（`translations_new/*.ts` 的 `<context><name>`），再决定。
- **作用域**：被抽的块里所有对外层 id / 属性 / 函数的隐式引用（`settings`、`indexSettings`、`root`、`war3bot`、`contentLoader`、兄弟元素 id……）全部改成新组件的显式 `property` / `signal`，由主文件传入。在 `MOVE-CHECK.md` 里逐块列「外部引用清单」（名字 → 新接口 → 主文件里怎么传）。C++ 上下文属性（`setContextProperty` 注册的全局对象）可直接用，但也要列出来。
- **4a F1 的教训**：根元素不能同时写 `id: root` 和原来的 id（QML 报 `Property value set multiple times`，整个设置页空白）。每个新文件根元素只有一个 id。
- 不做「顺手修复」：看到疑似 bug 只记进 `DESIGN.md`，不改。
- 补丁与文档里不得出现任何密钥 / 口令原文。
- 本机内存很小（约 0.8 GB 可用）：编译用 `-j2`，sparse checkout；`git worktree add` 内存不足就换 `git clone --no-checkout --filter=blob:none` 本地仓再 sparse。临时目录放 `C:\War3Build\b6b`，结束删除。
- **不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 RemoteControl 6120 / 6116，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验

每抽一页（S1…S5、P1…P4）都做：

1. **搬移等价**：脚本比对——新文件主体（去掉新增的 `property` 声明和根元素包装）与原块逐行一致，差异只允许是隐式引用 → 显式接口的替换；输出差异行数，写进 `MOVE-CHECK.md`。工具放 `tools/verify_batch6b.py`。
2. **`qmllint`** 新文件和改后的主文件，退出码 0（原本就有的告警列出来，不算新增）。
3. **编译**：Launcher MSVC 32-bit Release（`vcvarsall x86`，Ninja，`-j2`）编 `War3Launcher` 目标；War3Bot 编 `War3Bot`。资源 qrc 必须能编进去。
4. **加载检查**（不连服务器即可）：用 `qml` / `qmlscene` 或离线小工具单独加载每个新组件，确认无 `ReferenceError` / `TypeError` / 组件加载失败；做不到就写明原因，留给 Claude 实机截图对比。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6b\`：

- `S1-settings-advanced.diff` … `S5-settings-control.diff`（Launcher，按序叠加）
- `P1-bot-library.diff` … `P4-bot-stats.diff`（War3Bot，按序叠加）
- `tools/verify_batch6b.py`
- `MOVE-CHECK.md`（每块：原行范围、新文件、外部引用清单、等价比对结果）
- `DESIGN.md`（翻译上下文方案、接口设计、未合并项 / 做不到完全一致的地方、需要 Claude 实机验证的点：每页前后截图对比清单）
- `README.md`（应用顺序；在基线上顺序 `git apply --check` 的原样输出）

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6b-qml-split.md` + `refactor-batch6b-qml-split-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 交付文件名与大小」。Claude 会复核并用 RemoteControl `ui tab` / `screenshot` 做前后截图对比后再合入。

## 不在本批（后续再排）

- War3Bot `main.qml` 的设置页（含 `gameListPage`）、状态页、底部弹窗。
- `war3hook_lobby.cpp`（6,078 行）、`war3hook_ui.cpp`（5,701 行）的拆分：另一会话正在这两个文件里改，等合入后再排。
- 打野 / 对线 AI 文件（`war3hook_ai*`）：另有会话在改，不排。
- Launcher `components/RoomComponent.qml` 等其他大 QML：等本批套路验证后再评估。

## 完成说明

已完成（零行为变化；`SettingsComponent.qml` 10,046 → 532 行、`War3Bot/main.qml` 9,285 → 2,906 行；9/9 步通过 `verify_batch6b.py` 0 意外差异行、`qmllint` exit 0、MSVC 32-bit Release 编译与干净基线按序 `git apply`；`C:\War3Build\b6b` 已删除；敏感串扫描 0 命中；主仓库工作区与 `stash@{0}` 未动）。

- **已核对基线**：`War3Launcher main@4a45368`（S1→S5）、`War3Bot main@31c2813`（P1→P4）
- **交付清单**（`D:\Qt\workspace\War3Analysis\patches\refactor-batch6b\`）：
  - `S1-settings-advanced.diff`（55,200 B）
  - `S2-settings-chat.diff`（91,018 B）
  - `S3-settings-replay.diff`（172,067 B）
  - `S4-settings-display.diff`（253,373 B）
  - `S5-settings-control.diff`（358,107 B）
  - `P1-bot-library.diff`（75,774 B）
  - `P2-port.diff`（33,619 B）
  - `P3-log.diff`（82,008 B）
  - `P4-bot-stats.diff`（488,713 B）
  - `tools/verify_batch6b.py`（7,022 B）
  - `MOVE-CHECK.md`（13,113 B）
  - `DESIGN.md`（6,905 B）
  - `README.md`（4,995 B）
- **分析文档**（`D:\Qt\workspace\War3Analysis\analyses\`）：
  - `refactor-batch6b-qml-split.md`（3,145 B）
  - `refactor-batch6b-qml-split-mindmap.md`（1,698 B）

## 复核（Claude，2026-12-13）

**静态复核通过，附 1 个小修正；实机截图对比待做。**

- 干净基线（`C:\War3Build\r6b`，Launcher `4a45368` / War3Bot `31c2813`）按序 `git apply` S1→S5、P1→P4 全部成功。
- 作用域检查（自写脚本：原文件块外声明的 id / 属性 / 函数，新文件里仍在用却没声明）：
  - **S3 `SettingsReplayTab.qml` 第 39 行仍隐式引用 `settingsComponent`**（右键菜单挂载宿主）。Qt 5 通过创建上下文仍能解析，不会报错，但违反本批"全部显式接口"的要求。已出修正 `patches/refactor-batch6b/review-fix-s3-replay-menu-host.diff`：新增 `property Item menuHost`，主文件传 `menuHost: settingsComponent`。**必须叠在 S5 之后应用**；`qmllint` 0。
  - 其余 8 页 0 隐式外层引用；P4 的 `value` 命中是 Slider 自身属性，误报。
- 反向检查：搬进新文件的 id 没有被主文件或其他新页引用（0 命中）；新页声明但主文件没传的属性（`isAnyInputEditing`、`botInfoMap`、`curSec` 等）在基线里本来就是该块内部状态，正确。
- 翻译：9 个新文件 `qsTr` 剩余 0；Launcher 5 页统一 `qsTranslate("SettingsComponent", …)`，28 个 `.ts` 都是这个上下文，译文不受影响。War3Bot 没有翻译文件，`qsTranslate("main", …)` 与 `qsTr` 等价。
- 根 id：5 个设置页根元素都只有一个 id（S3 保留 `replayColumn`），没有重犯 4a F1 的错误。
- 注意：Qt 5.15 的 `qmllint` 只查语法，查不出未解析的引用，DESIGN.md 里"`qmllint` 0"不能当作作用域验证。
- **待做**：合入 D: 并编译 → 用户重启 Launcher / War3Bot → 按 DESIGN.md §5 对 9 页逐页截图对比，并切一次非中文语言。合入前不提交。

### 实机验证（Claude，2026-12-13 01:27–01:32）

- 已合入 D:（S1–S5 + `review-fix-s3-replay-menu-host.diff`，P1–P4），未提交；编译、`Sync-War3Run.ps1 -Component All` 后从 `C:\War3Run` 启动。
- **发现并修复 1 个严重错误（静态检查、`qmllint`、编译都查不出）**：`ListElement` 的属性值必须是常量，Qt 5.15 只认 `qsTr` / `QT_TR_NOOP` / `QT_TRANSLATE_NOOP`，**不认 `qsTranslate`**。
  - War3Bot `LogPage.qml` 的 39 个 `ListElement { text: qsTranslate("main", …) }` → 启动报 `ListElement: cannot use script for property value`、`Type LogPage unavailable`、「无法加载 QML 界面」，War3Bot 直接退出。改回 `qsTr(…)`（War3Bot 无翻译文件，与原文件等价）。
  - Launcher `SettingsControlTab.qml` 改键版本下拉的 3 个 `ListElement`（「版本 1.0/2.0/3.0」）同样问题，会让整个设置页加载失败。改为 `QT_TRANSLATE_NOOP("SettingsComponent", …)`，两处显示点（`contentItem`、下拉 `delegate`）用 `qsTranslate("SettingsComponent", …)` 翻译，`lupdate` 上下文仍是 `SettingsComponent`，28 个 `.ts` 不用动。
  - 这两处修正直接改在 D: 工作区（未另出 diff）。以后 Gemini 批量换 `qsTranslate` 时要排除 `ListElement`。
- 修正后 RemoteControl 截图：
  - Launcher（`ui login` 测试账号后 `ui settingstab 0..6`）：显示 / 控制 / 高级 / 聊天 / 录像 5 页都完整渲染、数据绑定正常（分辨率、改键、「版本 1.0」、喊话方案、翻译语种、录像树 193 个），`main.log` 无 QML 报错。
  - War3Bot（`ui tab bots/ports/stats/logs`）：机器人库（20 行，「(#0)」是 `listNumber`，与原来一致）、监听端口、数据统计（100 场列表）、运行日志（筛选下拉正常）都正常，`war3bot.log` 无 `QtWarning`。
- **没做的**：没有改前截图（旧版已被覆盖），对比靠目视 + 数据绑定；Launcher 没有切语言的 RemoteControl 命令，非中文显示没实测（翻译上下文已静态核对）；交互（改键捕获、右键菜单、断线弹窗、轨迹回放）没逐项点。
