# Refactor Grok Batch 1d — 搬移核对 (`MOVE-CHECK.md`)

- **基线**：`War3Bot main@7d1e3fc`（`components/StatsPage.qml` 4556 行）
- **校验脚本**：`tools/verify_batch1d.py`
- **结果**：搬移等价、正反向作用域、`ListElement`、根 id、资源路径、UTF-8 无 BOM、`qmllint` 全部通过

## 1. 行数

| 文件 | 行数 |
|---|---:|
| 基线 `components/StatsPage.qml` | 4556 |
| 拆分后 `components/StatsPage.qml` | 2787 |
| `components/stats/HeroSkillEquipPanel.qml` | 529 |
| `components/stats/PacketStreamPanel.qml` | 653 |
| `components/stats/TrajMap.qml` | 626 |

行数按生成时的逻辑行计，含文件末尾空行。三个新文件比内联原文多出来的行，是头部 `import`、两行职责注释，以及绑到 `page` 的颜色 / `rootWindow` 属性。

## 2. 原行号

行号是基线 `components/StatsPage.qml` 的 1-based 行号。整段搬走，缩进整体减少 4 格，并去掉 `component 类型名:` 这层包装。

| 补丁 | 新文件 | 基线行号 | 原文行数 |
|---|---|---|---:|
| I1 | `components/stats/HeroSkillEquipPanel.qml` | 2786–3303 | 518 |
| I2 | `components/stats/PacketStreamPanel.qml` | 3305–3943 | 639 |
| I3 | `components/stats/TrajMap.qml` | 3945–4555 | 611 |

`StatsPage.qml` 在第一行 Qt 导入之后增加 `import "stats"`。`resources.qrc` 在 `components/StatsPage.qml` 条目后按 I1、I2、I3 各加一行。

## 3. 正向作用域

外层名字来自基线根元素的属性、函数、信号，以及三个内联组件之外的全部 `id`。新文件里若还出现这些名字的不带点引用，且新文件没有自己的同名声明、也不在 C++ 白名单里，校验失败。

白名单：`war3bot`、`logger`、`matchStats`、`dbAdmin`、`testResults`。三个新文件都没有直接使用它们。

实际裸引用只有颜色和 `rootWindow`，已经改成根属性。`TrajMap` 里的 `getRealMovement(...)` 指向同一绘制函数内部的本地函数，不计入外层引用。

## 4. 反向作用域

拆分后的 `StatsPage.qml` 有 5 处实例化。带 id 的是 `popupPsp`（`PacketStreamPanel`）和 `mapBox`（`TrajMap`）。

核对过的外部成员：

- `popupPsp.resetScrollOnOpen()`
- `mapBox.height`、`mapBox.topBarH`、`mapBox.botBarH`
- 五处实例上的 `page`、`maxi`、`visible`、`onMaximizeRequested`

这些成员在对应新文件的根元素上都有声明，或属于 `Rectangle` 自带属性。

## 5. 资源路径

三个新文件里唯一的图片字符串是 `qrc:/images/dota683_minimap.png`，`resources.qrc` 里已有 `images/dota683_minimap.png`。没有 `../images` 或裸的 `images/` 相对路径。`CusButton` 和 `CustomComboBoxComponent` 通过 `import ".."` 解析到 `components/`。

四个 QML 文件都没有 `ListElement`。

## 6. 门禁输出

```text
[Gate 1] body equivalence
  HeroSkillEquipPanel: identical after allowed header/property lines (5 injected)
  PacketStreamPanel: identical after allowed header/property lines (6 injected)
  TrajMap: identical after allowed header/property lines (7 injected)
[Gate 1] PASS
[Gate 2] forward scope
  HeroSkillEquipPanel: no bare outer names
  PacketStreamPanel: no bare outer names
  TrajMap: no bare outer names
[Gate 2] PASS
[Gate 3] reverse scope
  instantiations=5
  instance ids={'popupPsp': 'PacketStreamPanel', 'mapBox': 'TrajMap'}
[Gate 3] PASS
[Gate 4] ListElement
  StatsPage.qml: problems=0
  HeroSkillEquipPanel.qml: problems=0
  PacketStreamPanel.qml: problems=0
  TrajMap.qml: problems=0
[Gate 4] PASS
[Gate 5] root id, paths, qrc
  HeroSkillEquipPanel: root id hsep
  PacketStreamPanel: root id psp
  TrajMap: root id tm
[Gate 5] PASS
[Gate 6] UTF-8 BOM
  StatsPage.qml: bom=False bytes=131653
  HeroSkillEquipPanel.qml: bom=False bytes=28673
  PacketStreamPanel.qml: bom=False bytes=31602
  TrajMap.qml: bom=False bytes=28173
  resources.qrc: bom=False bytes=11636
[Gate 6] PASS
[Gate 7] qmllint
  StatsPage.qml: exit=0
  HeroSkillEquipPanel.qml: exit=0
  PacketStreamPanel.qml: exit=0
  TrajMap.qml: exit=0
[Gate 7] PASS
[Gate 8] baseline C:\War3Build\logs6i\baseline-off.log: errors~0 warnings=0
[Gate 8] baseline C:\War3Build\logs6i\baseline-on.log: errors~0 warnings=0
[Gate 8] split C:\War3Build\logs6i\stages.log: errors~0 warnings=0
[Gate 8] error_hits=0 new_warning_kinds=0 new_warning_count=0
[Gate 8] PASS
RESULT: PASS
```

编译门禁对比的是基线 OFF、基线 ON，以及 I1、I1+I2、I1–I3（OFF）和最终树（ON）的成功日志。这些日志都是 0 error、0 条 `warning C`。每一阶段都重新编译了 `qrc_resources.cpp`。

I1、I2 的中间树也各自跑过 `qmllint`，`StatsPage.qml` 和当时已经拆出的新文件退出码都是 0，没有输出。
