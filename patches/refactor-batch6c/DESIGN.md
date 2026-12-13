# Refactor Batch 6c — 架构设计、`property alias` 清单与实机验证指南 (`DESIGN.md`)

- **批次**：Refactor Batch 6c（`RoomComponent.qml` 4 视图拆出 + `War3Bot/main.qml` 收尾，零可见行为变化）
- **基线**：
  - `War3Launcher`：`main@b28fb3d`（`R1` → `R4` 按序叠加）
  - `War3Bot`：`main@6d5aa81`（`W1` → `W3` 按序叠加）

---

## 1. 吸收 6b 教训后的硬性防护

1. **`ListElement` 零违规**：`tools/verify_batch6c.py` 扫描每个新文件与改后主文件中所有 `ListElement { ... }` 块，禁止任何 `qsTranslate(` 或非常量表达式；R1–R4 与 W1–W3 全部 `violations=0`。
2. **正反向作用域自动检查**：`verify_batch6c.py` 静态提取原文件块外所有 `id` / 顶层 `property` / `function` / `signal`，并对新文件做正向未声明检查、对主文件做反向裸 `id` 检查；实际开发期间即在 R1 首次运行时自动捕获 1 处裸 `target: roomComponent` 并即时改为 `chatPopupView.roomHost`，最终 6 个页面全部 `forward_undeclared=0`、`reverse_bare_ids=0`。
3. **单一根 id**：所有 6 个新页面与 2 个新公共组件根元素均只有唯一一个 `id`（保留原 id：`chatPopupView`、`settingsView`、`heroPickView`、`scoreboardPopupView`；新增：`settingsPage`、`overviewPage`）。

---

## 2. 接口设计与 `property alias` 清单

### 2.1 War3Launcher `RoomComponent.qml`（11,877 → 7,253 行，-38.9%）

| 文件 | 根 `id` | 传入接口 | 暴露的 `property alias` |
|---|---|---|---|
| `components/room/RoomChatPopup.qml` | `chatPopupView` | `roomHost: roomComponent`, `settingsInputRef: settingsView.settingsInput` | `modalChatInput`（供 `RoomComponent` L1480/1484/1560/1561 读写清空） |
| `components/room/RoomSettingsView.qml` | `settingsView` | `roomHost: roomComponent` | `settingsPasswordInput`（4 处外部读写/聚焦）、`settingsInput`（3 处外部读取及 `chatPopupView` 传参）、`roomSettingsSaveTimer`（2 处外部 `stop()`） |
| `components/room/RoomHeroPickView.qml` | `heroPickView` | `roomHost: roomComponent`, `sentinelModel`, `scourgeModel` | 无（5 个专属 inline component `GamePlayerPickSlot` / `CmDraftHeroSlot` / `CmDraftTeamPanel` / `AttributeTabButton` / `HeroAttributeColumn` 随页迁入，消除了对 `heroPoolArea` 的跨文件引用） |
| `components/room/RoomScoreboardPopup.qml` | `scoreboardPopupView` | `roomHost: roomComponent`, `sentinelModel`, `scourgeModel` | 无 |

- **翻译上下文**：Launcher 4 个新文件统一使用 `qsTranslate("RoomComponent", ...)`，与 `translations_new/*.ts` 中的 `<name>RoomComponent</name>` 一致，零 `.ts` 修改、零译文丢失。

### 2.2 War3Bot `main.qml`（2,906 → 1,808 行，-37.8%；较 6b 前 9,285 行累计 -80.5%）

- **`components/SettingsPage.qml`（W1）**：承载 `StackLayout` Tab 3（系统参数）及专属 `ConfigCard`。
- **`components/OverviewPage.qml`（W2）**：承载 `StackLayout` Tab 0（实时概览）及专属 `StatusCard` / `DetailLine`。
- **`components/CusButton.qml` & `components/StyledField.qml`（W3）**：通过 Qt 标准附加属性 `Window.window` 绑定宿主窗口的 `scaledFontSize` / `dialogFontSize` / `clrPrimary` / `clrBorder`，无需改动任何 40+ 处调用点，同时彻底消除 6b 遗留的 6 份 `CusButton` 与 3 份 `StyledField` 内联副本。
- **其余 inline component 归属**：
  - `NavBtn`：仅在 `main.qml` 顶栏 `TabBar` 使用，留在 `main.qml`。
  - `MiniStat`、`Legend`：全仓 0 调用（疑似历史残留死组件），按零行为变化原则暂留 `main.qml`。

---

## 3. 未合并项与疑似 Bug 记录（不顺手修复）

### 未合并项
1. **War3Bot `gameListPage`（`main.qml` 基线 L1600–1950，351 行）**：
   - 原任务表将 `852–1951` 合并记为「设置页（含 `gameListPage`）」，但核对 `StackLayout` 直接子项后发现：`853–1598` 是 **Tab 3（系统参数）**，`1600–1950` 是独立的 **Tab 4（游戏列表）**。若并入单个 `SettingsPage.qml` 会导致 `StackLayout` 子项从 9 个变成 8 个，使 Tab 4–8 全部错位。
   - 因本批文件白名单不含 `GameListPage.qml`，故本批只抽出 Tab 3 到 `SettingsPage.qml`，保留 `gameListPage` 作为 `StackLayout` Tab 4 留在 `main.qml`；如需独立可随时单出 `components/GameListPage.qml`。

### 疑似 Bug（原样保留）
1. **`War3Launcher/components/RoomComponent.qml:8352`（现 `RoomChatPopup.qml`）**：
   - 打开聊天弹窗时执行 `modalChatInput.cursorPosition = settingsInput.text.length;`（现通过 `chatPopupView.settingsInputRef.text.length` 保持等价），明显为复制粘贴 `settingsView` 代码所致，本意应为 `modalChatInput.text.length`。
2. **`War3Bot/main.qml:2101, 2250`（`MiniStat`、`Legend`）**：
   - 两个 inline component 在全仓库无任何调用方，后续清理批次可确认后删除。

---

## 4. 需要 Claude 执行的实机验证清单

1. **War3Launcher 房间 4 视图（R1–R4）**：
   - **R1 聊天弹窗**：在房间内打开/关闭聊天弹窗，发送一句话，确认 `modalChatInput` 清空、焦点恢复与回复目标正常。
   - **R2 修改房间**：房主打开修改房间视图，修改密码并保存，确认 `settingsPasswordInput` / `settingsInput` / `roomSettingsSaveTimer` 时序与保存回包正常。
   - **R3 选英雄界面**：跑 `Scripts\Start-AiGame.ps1 -Hero cm` 进入选英雄界面，确认阵营列表、英雄池、CM 禁用面板与倒计时正常渲染且 `main.log` 无 QML 报错。
   - **R4 游戏数据面板**：打开/关闭游戏数据弹窗，确认近卫/天灾数据表格与 Esc 快捷键关闭正常。
   - 跑房间流程回归 `Test-RoomFlow.ps1`。
2. **War3Bot 主界面（W1–W3）**：
   - 跑 `War3Bot\test\scripts\Test-BotPages.ps1`（9 页加载 + 无 QML 报错）。
   - **W1 系统参数页**：修改一个参数保存后再改回，确认 `StyledField` 与 `CusButton` 样式及配置落盘正常。
   - **W2 实时概览页**：确认卡片数值刷新与停止确认弹窗（`stopConfirmDialog`）正常。
   - **W3 共用小组件**：切换字体大小档位，确认 `CusButton` / `StyledField` 在所有页面和弹窗里随 `Window.window.scaledFontSize` 同步缩放。
