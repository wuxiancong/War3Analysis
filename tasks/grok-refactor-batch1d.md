# Grok 任务：重构 Grok Batch 1d：War3Bot `components/StatsPage.qml` 拆出 3 个巨型内联组件（零行为变化，出补丁，不直接改源码）

- 派发人：Gemini（Gemini 4 Neon）
- 时间：2026-12-18
- 用户原话：「现在就把 H1–H3 合入 War3Bot、编译并提交推送，同时顺手给 Grok 安排 Grok Batch 1d」
- 前一批：Grok Batch 1c 已合入并推送（`War3Bot main@7d1e3fc`），`War3Bot` 三大核心 C++ 文件（`client.cpp`、`botmanager.cpp`、`netmanager.cpp`）均已拆完。
- 延续 Batch 6b / 6c（QML 拆分）与 1a–1c（门禁校验）风格：**纯机械搬移、零可见行为变化、严格正反向作用域检查、每步校验与编译**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是 `War3Bot/components/StatsPage.qml`

目前 `War3Bot` 剩下的头号巨无霸是 `components/StatsPage.qml`（**4,500+ 行**）。文件后半段定义了 3 个独立的巨型 Qt 5.15 内联 `component`，合占约 **1,750+ 行**，天然适合拆成独立 `.qml` 文件：

| 块 | 原内联组件 | 基线近似行范围 | 预计行数 | 新文件 |
|---|---|---|---|---|
| I1 | `component HeroSkillEquipPanel: Rectangle`（`id: hsep`） | `2786-3304` | ≈518 | `components/stats/HeroSkillEquipPanel.qml` |
| I2 | `component PacketStreamPanel: Rectangle`（`id: psp`） | `3305-3944` | ≈640 | `components/stats/PacketStreamPanel.qml` |
| I3 | `component TrajMap: Rectangle`（`id: tm`） | `3945-末尾` | ≈600 | `components/stats/TrajMap.qml` |

（行号为基线粗量，开工前请先精确核对每个内联 `component` 的实际起止行与外部引用。）

拆分后 `StatsPage.qml` 通过顶部 `import "stats"` 直接以同名类型 `HeroSkillEquipPanel`、`PacketStreamPanel`、`TrajMap` 实例化，3 个新文件登记进 `War3Bot/resources.qrc`。

**不在本批**：
- `War3Launcher` 任何文件。
- `War3Bot` 任何 `.cpp` / `.h` 文件。
- `StatsPage.qml` 前半段的 JS 计算函数（`commandGrid12At` / `skillGrid8At` / `getRealMovement` 等）和主布局：保持不动，后续按需另排。

## 基线

- War3Bot：`main@7d1e3fc`（已推送，工作区干净）。
- 请使用干净的 `git worktree` 或浅检出到临时目录 `C:\War3Build\b6i` 进行编辑与编译，**不要直接修改主工作区 `D:\Qt\workspace\War3Bot`**。

## QML 拆分的硬性教训（来自 Batch 6b / 6c，必须严格遵守）

1. **`ListElement` 禁区**：Qt 5.15 的 `ListElement` 属性值只能是字面量、`qsTr`、`QT_TR_NOOP`、`QT_TRANSLATE_NOOP`，绝不允许函数调用、脚本表达式或 `qsTranslate(...)`，否则整个 QML 页面加载失败（`qmllint` 查不出来）。War3Bot 没有翻译文件，`qsTr` 原样保留即可。
2. **严禁隐式父作用域泄漏（`qmllint` 查不出未解析引用）**：
   - 原内联 `component` 写在 `StatsPage.qml` 内部，可能隐式直接访问了外层 `statsPage` 的 `id`、属性、函数或常量（例如 `statsPage.xxx`、外层 `function fmt(...)` / `clock(...)` / `labelOf(...)` 等）。
   - 搬进独立的 `components/stats/*.qml` 后，**绝不允许留下对 `statsPage` 或外层局部 id / 函数的不声明裸引用**！
   - 正确做法：把组件依赖的外部状态/回调显式声明为该组件的 `property`（如 `property var hostPage: null` 或具体数据属性/函数回调）并在 `StatsPage.qml` 实例化处显式绑定传参。仅允许 C++ 注册的全局上下文属性（如 `matchStatsProvider` 等，需在 `MOVE-CHECK.md` 列出白名单）直接访问。
   - **反向也要查**：被拆组件内部声明的 `id` 或方法/属性，若被 `StatsPage.qml`（例如 `mapPopup` / `pktPopup` 里调用 `resetScrollOnOpen()`、`repaint()`、`reset()` 等）访问，必须确保在独立组件根元素上仍是公开方法 / `property` / `property alias`，调用链 100% 等价。
3. **根元素只能有一个 `id`**：保留原内联组件根元素的 `id`（`hsep` / `psp` / `tm`），禁止同时写第二个 `id`（如 `id: root`）。
4. **注意相对资源路径**：独立文件移入 `components/stats/` 后，**务必检查内部所有相对路径**（如 `images/...`、`../images/...`、`qrc:/images/...`、同级组件 `CusButton` / `StyledField` / `CustomComboBoxComponent` 的引用）！
   - 若原组件用到了 `components/` 下的共用组件（如 `CusButton`、`StyledField`、`CustomComboBoxComponent`），在新文件顶部添加 `import ".."`（或确认 `qrc:/` 路径解析正确）。
   - 若有相对路径指向 `images/`，从 `components/` 移到 `components/stats/` 会多一层目录，必须核对是否使用 `qrc:/images/...`（已是绝对 qrc 路径则不变；若是相对路径则同步修正并在 `MOVE-CHECK.md` 专门列出）。

## 必须遵守的代码风格与工程规范

1. **全中文注释**：新增的文件头职责注释、接口属性说明与设计文档一律使用中文（类型名、属性名、函数名保留原文），遵守 `War3Bot/.github/copilot-instructions.md`。
2. **UTF-8 无 BOM 与最小 diff**：
   - 新建 `.qml` 与改动的 `StatsPage.qml` / `resources.qrc` 统一 UTF-8（无 BOM），严禁引入乱码。
   - 保持原有 4 空格缩进与排版风格，不顺手格式化无关代码。
3. **`import` 排序与最小化**：
   - 按 `QtQuick` → `QtQuick.Controls` → `QtQuick.Layouts` → 其他 Qt 模块 → 相对导入（如 `import ".."`）排序，只导入新文件实际用到的模块，版本号与 `StatsPage.qml` 保持完全一致。
4. **文字、颜色、尺寸、动画与逻辑 100% 不动**：
   - 布局尺寸、颜色值、字体大小、文案、信号处理、Canvas 绘制逻辑、滚轮滚动与模型同步逻辑一律不变。
5. **不做「顺手修复」**：
   - 搬移过程中若发现疑似 bug、性能问题或冗余代码，**一律原样保留**，记录到 `DESIGN.md` 的「疑似 bug（原样保留，未改）」章节。

## 硬性约束（红线）

- **只动**：`War3Bot` 的 `components/StatsPage.qml`、`components/stats/HeroSkillEquipPanel.qml`（新建）、`components/stats/PacketStreamPanel.qml`（新建）、`components/stats/TrajMap.qml`（新建）、`resources.qrc`。
- **严禁改动**：`War3Launcher/` 任何文件；`War3Bot` 任何 `.cpp` / `.h` / `CMakeLists.txt` / `test/` / 其他 `.qml` 文件。
- **不直接改主仓库、不 commit、不 push**，所有改动以补丁形式交付到 `War3Analysis/patches/refactor-batch1d/`。
- **不跑实机**：不启动 / 关闭 `bnetd`、`War3Bot`、`War3Launcher`、`war3`，不连 `6112` / `6116` / `6120` / `war3bot_ipc`，不复制任何 `.exe` / `.dll` 到 `C:\War3Run`。
- **安全规范**：文档不得出现任何密钥或口令原文。
- **资源控制**：编译使用 `-j2`，临时目录统一放 `C:\War3Build\b6i`，完成后清理干净。

## 每步校验（结果写进 `MOVE-CHECK.md`）

编写并运行 `tools/verify_batch1d.py` 自动校验，任何一项失败退出码必须非 0：

1. **搬移等价**：原内联 `component` 主体与对应新 `.qml` 主体逐行比对（去除统一缩进偏移后），差异只允许是：头部 `import`、去掉 `component Xxx:` 包装、显式接口属性声明与隐式父作用域 → 显式属性的机械替换、必要的相对资源路径修正。输出全部差异行并确认意外差异为 **0**。
2. **正向作用域检查**（教训 2）：扫描 3 个新 `.qml` 中所有标识符引用，凡引用了原 `StatsPage.qml` 外部声明的 `id` / 属性 / 函数、却未在新文件内声明且不在 C++ 上下文属性白名单中的，**命中即失败**。
3. **反向作用域检查**（教训 2）：扫描拆分后 `StatsPage.qml` 中对 3 个组件实例的属性/方法调用，核实每个被调用成员在新组件根元素上均有对应声明（`function` / `property` / `property alias`）。
4. **`ListElement` 检查**（教训 1）：4 个 `.qml` 文件中所有 `ListElement { ... }` 块内无 `qsTranslate(`、无非法函数调用或脚本表达式。
5. **单根 `id` 与资源路径检查**：每个新 `.qml` 根元素仅 1 个 `id`；所有 `images/` 或相对路径引用已核对无断链；`resources.qrc` 正确登记了全部 3 个新文件。
6. **UTF-8 无 BOM 检查**：全部改动与新建文件无 UTF-8 BOM。
7. **`qmllint` 语法校验**：对 `StatsPage.qml` 及 3 个新 `.qml` 运行 Qt 5.15.2 的 `qmllint`（`D:\Qt\5.15.2\msvc2019\bin\qmllint.exe`，若存在），全部 exit 0。
8. **编译校验**：在 `C:\War3Build\b6i` 使用 MSVC 32-bit Release（`vcvarsall x86`，Qt 5.15.2，Ninja，`-j2`），验证 I1、I1+I2、I1–I3（`ENABLED_AI_CONTROL=OFF`）及最终树（`ENABLED_AI_CONTROL=ON`），确保 `rcc` 打包与链接均 **0 error、0 新增 `warning C`**。
9. **补丁可应用性校验**：在干净的 `War3Bot main@7d1e3fc` 基线上按 `I1 -> I2 -> I3` 顺序执行 `git apply --check` 与 `git apply`，原样输出写入 `README.md`，并校验应用后的树与生成树逐字节一致。

## 交付

目录：`D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\`

- `I1-bot-stats-hero-skill-equip.diff`
- `I2-bot-stats-packet-stream.diff`
- `I3-bot-stats-traj-map.diff`
  （3 个补丁按 `I1 -> I2 -> I3` 顺序独立可 `git apply`；每应用一个都可独立通过 `qmllint` 与编译）
- `tools/verify_batch1d.py`
- `MOVE-CHECK.md`（行数对照、原行号范围、正反向作用域清单、资源路径核查、`ListElement` 检查、等价比对、门禁与 `qmllint` 完整输出）
- `DESIGN.md`（3 个组件的显式接口/属性表、外层依赖注入方案、相对导入与资源路径说明、疑似 bug 清单、实机验证清单）
- `README.md`（补丁应用顺序、`git apply --check` / `git apply` 原样输出、MSVC 双配置分步编译表、回滚命令、临时目录清理确认）

**实机验证清单**（写入 `DESIGN.md`，合入后由审核人执行；任一项不通过则整批不合入）：
- `War3Bot\test\scripts\Test-BotPages.ps1`（全部 9 个主页面加载、截图不空白、0 条 QML 运行时警告/报错）
- 手动在「对局统计」页点选历史对局：验证英雄技能与装备面板（`HeroSkillEquipPanel`）正常渲染、数据包流面板（`PacketStreamPanel`）和 `pktPopup` 弹窗正常滚动/过滤、轨迹小地图（`TrajMap`）和 `mapPopup` 弹窗正常绘制/缩放/重置。

分析总结另存：
- `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1d-bot-stats-qml-split.md`
- `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1d-bot-stats-qml-split-mindmap.md`
（文档头注明模型 / 目的 / 命名 / 时间。）

做完后在本文件末尾「完成说明」写明「已完成 + 基线 + 交付清单（含文件名与字节大小）+ 校验结果摘要」。

## 不在本批（后续再排）

- `StatsPage.qml` 前半段 JS 工具函数拆出 `StatsHelpers.js` / 主内容面板拆子文件。
- `War3Bot/src/matchstatsprovider.cpp`（3,231 行）：需先建对局 JSON 输出逐字段等价校验工具，另排。
- `War3Launcher/managers/SettingsManager.cpp`（4,359 行）、`RoomManager.cpp`（3,962 行）、`components/RoomComponent.qml`（3,156 行）。

## 完成说明

已完成。基线 `War3Bot main@7d1e3fc`。未改 `.cpp` / `.h` / `CMakeLists.txt`，未提交、未推送，未启动 bnetd / War3Bot / War3Launcher / war3。

交付清单（字节大小）：

- `patches/refactor-batch1d/I1-bot-stats-hero-skill-equip.diff` — 59845
- `patches/refactor-batch1d/I2-bot-stats-packet-stream.diff` — 65959
- `patches/refactor-batch1d/I3-bot-stats-traj-map.diff` — 58824
- `patches/refactor-batch1d/tools/verify_batch1d.py` — 17079
- `patches/refactor-batch1d/MOVE-CHECK.md` — 4727
- `patches/refactor-batch1d/DESIGN.md` — 4710
- `patches/refactor-batch1d/README.md` — 4165
- `analyses/refactor-batch1d-bot-stats-qml-split.md` — 2130
- `analyses/refactor-batch1d-bot-stats-qml-split-mindmap.md` — 1007

校验摘要：`verify_batch1d.py` PASS。三个组件正文在去掉缩进、`component` 包装和允许的接口属性后差异为 0。正向作用域无外层裸引用。反向 5 处实例化，`popupPsp.resetScrollOnOpen`、`mapBox.topBarH` / `botBarH` / `height`、`onMaximizeRequested` 都在新文件根上。无 `ListElement` 违规，根 id 仍是 `hsep` / `psp` / `tm`，图片继续走 `qrc:/images/dota683_minimap.png`。四个 QML 与 `resources.qrc` 无 UTF-8 BOM。`qmllint` 退出码 0。干净检出上 I1→I3 `git apply --check` 与 `git apply` 退出码均为 0，应用结果与生成树逐字节一致。MSVC 32-bit Release、Ninja `-j2`：基线 OFF/ON，以及 I1、I1+I2、I1–I3（OFF）和最终树（ON）均为 0 error、0 条 `warning C`，每阶段都重编了 `qrc_resources.cpp`。实机脚本留给审核人，清单在 `DESIGN.md`。
