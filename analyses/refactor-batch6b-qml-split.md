# Refactor Batch 6b：QML 巨型文件拆页分析总结

- **分析模型**：Gemini（Antigravity Agent）
- **目的**：总结 Refactor Batch 6b 对 `War3Launcher/components/SettingsComponent.qml`（10,046 行）和 `War3Bot/main.qml`（9,285 行）共 9 个巨型 QML 页面的零行为变化机械拆页结果、翻译上下文方案、作用域解耦与校验结论。
- **命名**：`refactor-batch6b-qml-split.md`（思维导图：`refactor-batch6b-qml-split-mindmap.md`）
- **时间**：2026-12-13

---

## 1. 拆分成果总览

| 仓库 | 基线 | 目标主文件 | 拆分前行数 | 拆分后行数 | 减幅 | 产出补丁 |
|---|---|---|---|---|---|---|
| `War3Launcher` | `main@4a45368` | `components/SettingsComponent.qml` | 10,046 | 532 | **-94.7%** | `S1` ~ `S5`（5 份） |
| `War3Bot` | `main@31c2813` | `main.qml` | 9,285 | 2,906 | **-68.7%** | `P1` ~ `P4`（4 份） |

补丁与完整核对表位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6b\`：
- `MOVE-CHECK.md`（9 块原行范围、外部引用清单、等价比对输出）
- `DESIGN.md`（翻译上下文决策、接口设计、未合并项与实机截图核对清单）
- `README.md`（应用顺序、干净基线 `git apply` 原样输出、编译与回滚）
- `tools/verify_batch6b.py`（逐行等价与翻译串多重集验证脚本）

---

## 2. 关键技术要点

1. **翻译上下文零破坏（方案 1：`qsTranslate`）**：
   - `War3Launcher/translations_new/*.ts` 将 5 页全部 359 条译文归档在 `<name>SettingsComponent</name>` 下；新文件改用 `qsTranslate("SettingsComponent", ...)`（War3Bot 用 `qsTranslate("main", ...)`），在不改动任何 `.ts` 文件的前提下保证现有 `.qm` 译文 100% 即时生效。
2. **单一根 id 与作用域显式化**：
   - 严格吸收 4a F1 教训：保留 `SettingsReplayTab` 原 `id: replayColumn` 及 War3Bot 3 页原 `id`（`botLibraryPage` / `portPage` / `statsPage`）作为唯一根 id，无重复 id。
   - `SettingsControlTab` 读写宿主 `globalSafeMode` / `pressedKeys` / `releasedKeys` 通过 `settingsHost: settingsComponent` 保持跨切页生命周期；同时保护 `getKeyText(..., pressedKeys)` 局部形参不被误替换。
3. **War3Bot inline `component` 归属拆分**：
   - 专属子组件随页迁出：`MyMenuItem` + `LogTabBtn` → `LogPage.qml`；`HeroSkillEquipPanel` + `PacketStreamPanel` + `TrajMap`（1,770 行）→ `StatsPage.qml`。
   - 跨页共用短组件（21 行 `CusButton`、16 行 `StyledField`）在严格遵守文件白名单前提下暂内联于用到的页面，后续批次可统一提为独立公共组件。

---

## 3. 校验结论

- **逐行搬移等价**：9/9 块通过 `verify_batch6b.py`（0 意外差异行，翻译串 100% 一致）。
- **静态检查**：9 个新 QML + 2 个主 QML 全部通过 `qmllint`（exit 0，0 新增告警）。
- **编译打包**：9 步均完成 MSVC 32-bit Release（Ninja `-j2`）含 `rcc` 打包与链接，0 error、0 新增 warning。
- **干净基线应用**：`War3Launcher@4a45368`（`S1`→`S5`）与 `War3Bot@31c2813`（`P1`→`P4`）顺序 `git apply` 全部 exit 0。
