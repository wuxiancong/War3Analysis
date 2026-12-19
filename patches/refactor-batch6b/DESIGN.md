# Refactor Batch 6b — 架构设计与验证说明 (`DESIGN.md`)

- **批次**：Refactor Batch 6b（Launcher 设置页剩余 5 页 + War3Bot `main.qml` 4 个子页，零可见行为变化）
- **基线**：
  - `War3Launcher`：`main@4a45368`（`S1` → `S5` 按序叠加）
  - `War3Bot`：`main@31c2813`（`P1` → `P4` 按序叠加）

---

## 1. 翻译上下文方案（为什么选方案 1：`qsTranslate`）

在开工前核对了两个仓库的翻译现状：
1. **`War3Launcher`**：`translations_new/*.ts`（共多语种 `.ts`）中，S1–S5 原本的全部 359 处 `qsTr("...")` 译文全部归档在 `<context><name>SettingsComponent</name>` 下。若在新文件中直接沿用 `qsTr(...)`，Qt 运行时会按新文件名（如 `SettingsDisplayTab`）查找上下文，导致现有 `.qm` 中 359 条翻译全部回退为中文原文，直到人工运行 `lupdate` 并逐语种迁移所有 `.ts`。
2. **采用方案 1**：在 5 个新拆出的 Launcher 设置页中统一将 `qsTr(...)` 改为 `qsTranslate("SettingsComponent", ...)`（原文一字不改），在 4 个新拆出的 War3Bot 页面中统一改为 `qsTranslate("main", ...)`。
   - **优势**：
     - 不修改任何 `.ts` 文件（严格遵守约束）；
     - 现有 `.qm` 译文在合入后**零回归即时生效**；
     - 后续 `lupdate` 扫描时仍自动识别 `qsTranslate("SettingsComponent", ...)` 并保持原上下文，零人工迁移成本。

---

## 2. 接口设计与关键技术决策

### 2.1 War3Launcher（`SettingsComponent.qml` 10,046 → 532 行，减幅 94.7%）
- 延续 4a F1（`SettingsPathTab` / `SettingsAboutTab`）的接入约定：`SettingsComponent.qml` 原位置保留 `Component { id: xxxSettingsComponent; SettingsXxxTab { ... } }`，`contentLoader.getCurrentTabComponent()` 切页动画与加载机制零改动。
- **单一根 id 守则（吸收 4a F1 教训）**：
  - `SettingsReplayTab.qml` 原 `Column` 已有 `id: replayColumn`，保留 `id: replayColumn` 作为唯一根 id，不额外添加 `id: root`。
  - 其余 4 页原 `Column` 无 id，统一添加唯一 `id: root`。
- **状态生命周期保全**：
  - `SettingsControlTab.qml` 读写 `globalSafeMode` / `pressedKeys` / `releasedKeys`，由于 `Loader` 切页会销毁重建子页，经 `settingsHost: settingsComponent` 继续读写宿主的这三个属性，保持与原文件 100% 一致的跨切页生命周期。
  - 特别注意 `getKeyText(key, isKeypad, pressedKeys)` 的第 3 个形参 `pressedKeys` 为局部参数名，保持局部未替换（实测 `qmllint` 捕获并验证通过）。

### 2.2 War3Bot（`main.qml` 9,285 → 2,906 行，减幅 68.7%）
- 延续现有 `DbAdminPage` / `TestProjectsPage` 的接口风格：通过 `rootWindow: root` + 主题 `clr*` 属性注入依赖，并保留原有页面 `id`（`botLibraryPage`、`portPage`、`statsPage`）与新增 `logPage`。
- **专属 inline `component` 随页迁移**：
  - `MyMenuItem` + `LogTabBtn`（仅 `LogPage` 使用，且 `LogTabBtn` 内部直接访问 `customLogFilterCombo` 与 `logController`）整体迁入 `LogPage.qml`，消除跨文件 id 耦合。
  - `HeroSkillEquipPanel` + `PacketStreamPanel` + `TrajMap`（1,770 行，仅 `StatsPage` 使用）整体迁入 `StatsPage.qml`。
- **跨页共用 inline `component` 的白名单兼容处理**：
  - `CusButton`（21 行）与 `StyledField`（16 行）同时被已拆页和留在 `main.qml` 的状态/设置/弹窗页使用。
  - 因本批硬性约束禁止新建除 4 个目标页之外的 QML 文件，故将 21 行 `CusButton` 内联进 `BotLibraryPage` / `PortPage` / `StatsPage`，将 16 行 `StyledField` 内联进 `StatsPage`。
  - **后续优化建议（未合并项）**：待 Claude 安排下一批（拆分设置页/状态页）时，可将 `CusButton` 与 `StyledField` 提升为独立文件 `components/CusButton.qml` 与 `components/StyledField.qml` 以消除这 4 处共 ~80 行重复。

---

## 3. 离线加载检查说明（为何未用 `qml.exe` 独立加载）

- **War3Launcher**：5 个新设置页均通过 `import War3Launcher.ThemeManager 1.0`、`War3Launcher.SettingsManager 1.0` 等导入由 `War3Launcher.exe` 在 C++ `main.cpp` 运行时注册的单例类型；离线 `qml.exe` / `qmlscene.exe` 进程内未注册这些 C++ 模块，独立加载会立即因 `module "War3Launcher.ThemeManager" is not installed` 退出。
- **War3Bot**：4 个新页面依赖 C++ `setContextProperty` 注入的 `war3bot`、`botListModel`、`portListModel`、`logger`、`matchStats` 以及 `War3Bot.Logger 1.0` 模块，离线 `qml.exe` 同样无法提供这些 C++ 运行时上下文。
- **已完成的离线静态校验**：
  - 9 个新文件 + 2 个改后主文件全部通过 `D:\Qt\5.15.2\msvc2019\bin\qmllint.exe`（退出码均为 0，0 新增告警）；
  - 全部 9 步均完成 MSVC 32-bit Release 全量/增量编译（包含 `rcc` 打包 `qml.qrc` / `resources.qrc` 与最终链接）；
  - 全部 9 步均通过 `tools/verify_batch6b.py` 逐行等价检查（0 意外差异行）。

---

## 4. 疑似 Bug 与未合并项

- **未合并项**：
  1. `CusButton`（21 行）与 `StyledField`（16 行）因文件白名单限制暂内联于用到的页面，未单独建文件。
- **疑似 Bug**：本批为纯 QML 搬移，未发现需顺手修复的新增或阻断性 bug。

---

## 5. 需要 Claude 实机验证的清单（前后截图对比）

建议 Claude 合入后通过 RemoteControl `ui tab` + `screenshot` 对以下 9 页做前后截图与交互核对：

1. **War3Launcher 设置页（5 页）**：
   - `基本` → `显示`（S4）：分辨率/刷新率下拉、屏幕信息文本、重置默认按钮；
   - `控制`（S5）：物品栏/技能/单位改键框按键捕获、`globalSafeMode` 安全模式切换、小键盘识别（`getKeyText`）；
   - `高级`（S1）：游戏版本下拉、日志与跳转基本设置页按钮（`mainWindowRef.switchToSettingsTab(0)`）；
   - `聊天`（S2）：发送翻译语种勾选与间隔滑条、快捷喊话编辑；
   - `录像`（S3）：录像目录选择、右键菜单、快捷键。
   - 同时切换一次非中文语言，确认 5 页 `qsTranslate("SettingsComponent", ...)` 译文正常显示。
2. **War3Bot 主界面（4 页）**：
   - `机器人库`（P1）：列表展示、信息刷新、操作按钮；
   - `监听端口`（P2）：系统/游戏端口分页、单机器人/批量断线弹窗触发（`botDisconnectDialog` / `massDisconnectDialog`）、同步刷新 `botLibraryPage.botInfoMap`；
   - `数据统计`（P4）：对局列表筛选、实时房间跳转（`statsPage.openLiveRoom`）、英雄技能装备面板、原始动作包流、小地图轨迹回放；
   - `运行日志`（P3）：日志文件切换、自定义过滤下拉（`mapToItem(mainRect, ...)` 定位）、右键菜单（`MyMenuItem`）与分级 Tab 切换（`LogTabBtn`）。
