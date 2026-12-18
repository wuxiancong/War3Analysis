# Refactor Grok Batch 1d：War3Bot `StatsPage.qml` 拆出三个内联组件

- **分析模型**：Grok 4.7
- **分析目的**：把 `War3Bot/components/StatsPage.qml` 后半段三个独立内联组件拆成 `components/stats/` 下的 QML 文件，保持可见行为不变，并以可 `git apply` 的补丁交付。
- **命名**：`refactor-batch1d-bot-stats-qml-split.md`（导图：`refactor-batch1d-bot-stats-qml-split-mindmap.md`）
- **分析时间**：2026-12-18

## 结论

基线 `War3Bot main@7d1e3fc` 的 `components/StatsPage.qml` 有 4556 行。三个内联组件是 `HeroSkillEquipPanel`（2786–3303）、`PacketStreamPanel`（3305–3943）、`TrajMap`（3945–4555）。拆出后主文件剩 2787 行，类型名和实例化写法不变，只多了一行 `import "stats"`。

| 补丁 | 新文件 | 行数 | 根 id |
|---|---|---:|---|
| I1 | `components/stats/HeroSkillEquipPanel.qml` | 529 | `hsep` |
| I2 | `components/stats/PacketStreamPanel.qml` | 653 | `psp` |
| I3 | `components/stats/TrajMap.qml` | 626 | `tm` |

去掉统一缩进和 `component` 包装之后，函数体与原文一致。多出来的行是导入、职责注释，以及把原来裸用的 `clrBorder` / `clrPrimary` / `clrTextMain` / `clrTextDim` / `rootWindow` 绑回 `page` 的根属性。正向作用域没有残留的外层裸名字。反向调用 `resetScrollOnOpen`、`topBarH`、`botBarH`、`maximizeRequested` 仍在根元素上。小地图贴图继续用 `qrc:/images/dota683_minimap.png`。四个 QML 的 `qmllint` 退出码都是 0。MSVC 32-bit Release、Ninja `-j2`、Qt 5.15.2：基线 OFF/ON，以及 I1、I1+I2、I1–I3（OFF）和最终树（ON）都是 0 error、0 条 `warning C`。

补丁与核对表在 `War3Analysis/patches/refactor-batch1d/`。实机回归留给审核人，清单见该目录的 `DESIGN.md`。

## 搬移时看到、但没有改的点

- `TrajMap` 的绘制函数内部另有一个 `getRealMovement`，只转调 `page.getRealMovement`。真正的计算仍在 `StatsPage` 里。
- 颜色和 `rootWindow` 在 `page` 为空时落到与 `StatsPage` 相同的初始值。五个实例都传入了 `page`。
