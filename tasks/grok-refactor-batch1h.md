# Grok 任务：重构 Grok Batch 1h：War3Launcher `managers/SettingsManager.cpp` 按职责拆分（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Gemini 做 Batch 6i（War3Launcher `hooker/war3hook_engine.cpp` 拆文件，见 `gemini-refactor-batch6i.md`）。**同一个仓库**，文件不重叠：你只动 `managers/`，Gemini 只动 `hooker/`；`CMakeLists.txt` 各改各的块，补丁上下文 3 行，互不冲突。
- 前一批：你的 Grok Batch 1g（`RoomManager.cpp` 拆 6 个文件）已合入 `bfb0875`；Claude 独立复核 155 个方法逐字节一致，5 个房间 / 聊天测试全过。
- 编号：Grok 单独编号，本批是 **Grok Batch 1h**，提交标题会写「重构 Grok Batch 1h：…」。见 `refactor-batch-numbering.md`。
- 风格同 1g：**纯机械搬移、零可见行为变化、每步编译与脚本校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`managers/SettingsManager.cpp`（5,120 行，197 个 `SettingsManager::` 定义）是 Launcher 设置的全部实现：读写 GameConfig.ini、显示模式、上百个属性 setter、游戏设置与注册表 / AppData 同步、改键方案、语言与游戏路径、录像设置、存储与迁移、共享内存同步、喊话方案、启动期静态读写入口。方法按职责成片排列，可以照 1g 的办法按方法名切。

## 基线

- War3Launcher `main@bfb0875`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai_*.inl`、`tester/...`），不要带进补丁。从基线取干净文件（`git archive bfb0875` 只解编译需要的目录到 `C:\War3Build\g1h`），**别从主工作区复制**。C: 只剩约 3 GB，结束删除临时目录。
- `SettingsManager.cpp` 最近 14 天 9 次提交（最近一次 `afbbff1` 发送翻译重构），所以照旧交付**按方法名切分**的生成脚本。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁（1g 就是这样做的，`git apply --cached` 可用）。

## 要做的

### H1：`SettingsManager.cpp` 拆成 8 个文件

下表是 Claude 在基线上按方法量的分法（首尾方法名是切点锚点，行号仅参考；可按实际依赖微调，调整写进 `DESIGN.md`）：

| 文件 | 从哪个方法到哪个方法（基线行号约） | 内容 |
|---|---|---|
| `managers/SettingsManager.cpp`（保留） | 文件头 include … `instance`（31）… `getPrimaryScreenInfo`（1447–1468） | 生命周期、保存 / 读取全部设置、恢复默认、显示模式（分辨率、刷新率、屏幕信息） |
| `managers/SettingsManager_Setters.cpp` | `getKey`（1469）… `setAdvancedShoutEffectsEnabled`（2167–2173） | 属性 setter（显示、画质、过滤、改键开关、鼠标、版本、语言、翻译、喊话方案等） |
| `managers/SettingsManager_GameSync.cpp` | `settingValueTable`（2174）… `applyCameraDistanceFromGame`（2479–2491）；`applyAllGameSettingsToAppData`（2800–2866）；`loadKeySetting`（3802）… `syncKeySetting`（3842–3857） | 设置值表与按名查询（含 `#ifdef ENABLE_TEST_HOOKS` 2324–2336）、游戏设置同步到注册表 / AppData、单项改键读取与同步 |
| `managers/SettingsManager_KeySchemes.cpp` | `keySchemeGroupName`（2492）… `switchKeySchemeInternal`（2757–2799） | 改键方案：匿名命名空间 `kKeyFieldDefs`（2497–2516）、方案缓存、磁盘刷写、切换 |
| `managers/SettingsManager_Paths.cpp` | `languageCode`（2867）… `preloadMapCRCs`（3753–3801） | 语言与翻译器、游戏路径（配置 / 注册表 / AppData 三处）、录像设置（含 `[REPLAY-SPEED-UNLOCK]` 3020–3042 标记块）、异步加载、存储状态、备份与迁移、地图 CRC 预载 |
| `managers/SettingsManager_SharedMemory.cpp` | `updateSharedMemoryKey`（3858）… `notifyEnabledChanged`（4118–4189）；`updateDisplaySettingsToSharedMemory`（4696）… `updateReplaySettingsToSharedMemory`（含 4854–4873 的 `[REPLAY-SPEED-UNLOCK]` 标记块） | 改键与开关写共享内存并通知、显示 / 喊话 / 翻译语种 / 录像设置写共享内存 |
| `managers/SettingsManager_Shout.cpp` | `initShoutTemplate`（4190）… `reloadChatSettingsFromIni`（4665–4695） | 喊话模板与方案增删改、损坏修复、读写（含文件内 `static unwrapUtf8MisreadAsLatin1`，4411） |
| `managers/SettingsManager_Storage.cpp` | 段落标记「跨线程/启动期 GameConfig.ini 静态读写入口」（4875）… 文件末尾（`saveCustomBotServerAcrossStorages`，5095–5120） | 启动期 / 跨线程静态读写：启动语言、游戏语言、Bot 服务器与名字 |

规则：

1. 切点只能落在两个顶层定义之间（方法前紧贴的说明注释跟着方法走）；每个方法**整段原样**搬走，在新文件里保持原相对顺序。
2. **`managers/SettingsManager.h` 零改动**。
3. 文件内辅助：匿名命名空间 `kKeyFieldDefs`（只在 2612–2681 用）整块跟改键方案走；`static unwrapUtf8MisreadAsLatin1`（只在 4445 用）跟喊话走，都保持原样。若你发现别的文件级辅助被多个新文件使用，放进内部头 `managers/SettingsManager_p.h`，逐个列进 `DESIGN.md`；没有就不建。
4. `// --- AI 修改开始 [...] ---` / `// --- AI 修改结束 [...] ---` 成对标记必须和它们中间的方法在同一个文件里，原样保留；段落标记「跨线程/启动期 …」作为 `SettingsManager_Storage.cpp` 的第一段内容。
5. 每个新文件的 `#include` 只能是原文件已有 include（29 个）的子集，第一个 include 照原文件写法；不得加原文件没有的头。
6. 函数名、成员名、ini 键名、注册表路径、日志字符串（含 emoji、`├─ │ └─`）、信号发射顺序、定时器间隔一律不变。
7. `CMakeLists.txt`：新文件登记在 `managers/SettingsManager.cpp` 下面（主程序 `PROJECT_SOURCES` 块），只改这一块。
8. 编码与换行：UTF-8 无 BOM + CRLF（工作区）。

### 生成脚本

交付 `tools/split_batch1h.py`：输入干净的 War3Launcher 根目录与 diff 输出路径，按**方法签名**（`SettingsManager::<名字>(` 所在的定义行；重载要连参数一起匹配）和段落标记文本定位切点，写出全部新文件和 diff；任一锚点找不到或出现两次就报错退出，不要猜。

## 硬性约束

- **只动**：`managers/SettingsManager.cpp`、上面 7 个新 `.cpp`、（如需要）`managers/SettingsManager_p.h`、`CMakeLists.txt`（只改主程序块）。
- **严禁改动**：`hooker/`（Gemini 的范围）、`managers/SettingsManager.h`、其他 manager（含 `RoomManager*`、`NetworkManager*`）、`components/`、任何 `.qml`、`tester/`、`translations*/`、`shared/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑似 bug 只记进 `DESIGN.md`。
- Bot 服务器地址、自定义 IP、账号相关代码只搬不改；补丁与文档里不得出现任何密码 / 密钥 / 账号原文，也不要从本机 GameConfig.ini、注册表或 AppData 读真实配置写进文档。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch1h.py`（参考 1g 的 `verify_batch1g.py`），任何一项失败退出码非 0：

1. **方法表**：原文件全部 `SettingsManager::` 定义（Claude 粗数 197 个，以实际为准）拆分后恰好定义一次，输出「方法 → 新文件」表。
2. **块逐字节**：每个顶层定义（方法、匿名命名空间、`static` 函数，含紧贴的前置注释与 AI 修改标记）拆分前后逐字节相同。
3. **行多重集**：原文件全部行 ⊆ 拆分后全部行；多出的只允许新文件 `#include` / 头注释，逐行列出。
4. **预处理守卫**：`#ifdef ENABLE_TEST_HOOKS` 块（2324–2336）在新文件里守卫不变。
5. **字符串字面量多重集**：完全相同。
6. **include 子集**：每个新文件的 include 都在原文件出现过。
7. **编译**：MSVC 32-bit Release 编整个 `War3Launcher`；MinGW 32-bit Release 把动过的 `.cpp` 单独编成 `.obj`。0 error、0 新增警告，原样输出写进 `README.md`（1g 的 README 158 KB，大多是编译输出；这次只贴命令、退出码和与本批文件有关的行即可）。
8. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch1h.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1h\`：

- `H1-launcher-settingsmanager-split.diff`
- `tools/split_batch1h.py`、`tools/verify_batch1h.py`
- `MOVE-CHECK.md`、`DESIGN.md`（分组理由、include 清单、未合并项、实机清单）、`README.md`（命令与原样输出）

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 启动器冷启动一次：设置从 GameConfig.ini 正常读入（`Scripts\Show-LauncherPage.ps1 -Tab settings` 各设置子页截图，`-SettingsTab 0…` 依次）。
- 改一项显示设置与一项改键再改回（通过 RemoteControl / IPC，不点界面），确认保存后重启仍在、共享内存同步（`Start-AiGame` 进局后 hook 日志里读到）。
- 切一次改键方案再切回。
- `War3Bot\test\scripts\Test-ChatTranslateSend`（翻译语种与发送间隔设置）、`Test-RoomFlow`。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局，确认显示 / 录像设置写进共享内存。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1h-launcher-settingsmanager-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- `loadAllSettingsFromIni`（约 470 行）、`saveAllSettings`（约 155 行）函数内部拆分：先拆文件，函数内部另排。
- 上百个 setter 改成宏或模板：属于结构改动，另排。
- `war3hook_*`：Gemini 的范围。
- War3Bot：本批不动。

## 完成说明

已完成。基线 War3Launcher `main@bfb0875`。主仓库未改、未提交、未推送。用户原有的 `hooker/`、`tester/` 未提交改动没有带进补丁。

交付目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1h\`：

- `H1-launcher-settingsmanager-split.diff` 322758
- `tools/split_batch1h.py` 13334
- `tools/verify_batch1h.py` 14907
- `MOVE-CHECK.md` 3497
- `DESIGN.md` 4171
- `README.md` 6020

分析文档：`analyses/refactor-batch1h-launcher-settingsmanager-split.md` 1287，`analyses/refactor-batch1h-launcher-settingsmanager-split-mindmap.md` 1189。

校验摘要：基线实际 203 个 `SettingsManager::` 定义，拆分后仍是 203 个，函数体差异 0，字符串字面量 1781 条不变。`SettingsManager.h` 未改。MSVC 32-bit Release 编出 `War3Launcher.exe`，本批文件新增警告 0。八个动过的 `.cpp` 用 MinGW 编成 `.obj`，退出码 0。干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 都成功，重跑 `split_batch1h.py` 得到同一份 diff。实机清单在 `DESIGN.md`，留给审核人。

## Claude 复核与合入（2026-12-18）

- 复核：干净基线 `bfb0875` 上 `git apply --cached --check` 与 `git apply` 都通过，与 Gemini 6i 依次应用不冲突。205 个顶层块逐字节各在一个文件，原文件没有丢行，1784 条字符串不变，`ENABLE_TEST_HOOKS` 守卫不变，三对 `[REPLAY-SPEED-UNLOCK]` 标记各自成对；8 个文件用真实 MSVC 参数单编 0 警告；`split_batch1h.py` 重放与交付 diff 逐字节相同。
- 编译：MSVC 全量 0 警告；MinGW 8 个文件单编 0 警告。
- 实机：新增 RemoteControl `setting get/set`（War3Launcher `d22b8b9`）代替点界面。设置页 7 个子页读入正常；`lockHeroCamera`、`inventory_Enabled` 改动立即写进 GameConfig.ini；`keySchemeIndex` 0→1→0 后 `[KeyModify]` 段与之前一致；改过的值重启后读回，之后恢复；`Start-AiGame` 进局；Test-RoomFlow 6/6、Test-ChatTranslateSend 10/10。测试后 GameConfig.ini 与测试前备份一致（登录时密码密文会重写，属正常）。
- 未覆盖：hook 读共享内存设置不写日志，没法从日志确认；单个改键是只读属性，界面走 QML 自己的保存流程，没测到。
- 另发现（与本批无关）：Launcher 退出时偶发崩溃，`NetworkManager::resetConnectionState` 写已被 IPC 线程释放的共享内存（线程间竞争），另开任务处理。
- 合入：War3Launcher `2251e4e`。
