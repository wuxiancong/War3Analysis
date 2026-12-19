# 重构批次编号说明

- 整理人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-17
- 用户原话：「grok-refactor-batch6f从6f 开始显然不合理，建议改为1a或者6a」
- 结论：Gemini、Grok 各用一套编号。Gemini 沿用 `1 … 6f`；Grok 从 `1a` 起单独编号（`6a` 已被 Gemini 用过，不用）。文件名前缀 `gemini-` / `grok-` 区分两套；提交标题与正文写「Grok Batch 1a」，与任务文件后缀 `batch1a` 一致。

## 旧号 → 新号

| 旧号 | 新号 | 执行者 | 内容 | 任务文件 | 补丁目录 / 分析文档 |
|---|---|---|---|---|---|
| 6f | Grok Batch 1a | Grok | War3Bot `src/client.cpp` 按职责拆分 | `grok-refactor-batch1a.md` | `patches/refactor-batch1a/`、`analyses/refactor-batch1a-bot-client-split*.md` |
| 6g | Grok Batch 1b | Grok | War3Bot `src/botmanager.cpp` 按职责拆分 | `grok-refactor-batch1b.md` | `patches/refactor-batch1b/`、`analyses/refactor-batch1b-bot-manager-split*.md` |
| 6h | Grok Batch 1c | Grok | War3Bot `src/netmanager.cpp` 按职责拆分 | `grok-refactor-batch1c.md` | `patches/refactor-batch1c/`、`analyses/refactor-batch1c-bot-netmanager-split*.md` |
| 6i | Grok Batch 1d | Grok | War3Bot `StatsPage.qml` 拆出 3 个子组件 | `grok-refactor-batch1d.md` | `patches/refactor-batch1d/`、`analyses/refactor-batch1d-bot-stats-qml-split*.md` |
| 6k | Grok Batch 1e | Grok | War3Bot `MatchStatsProvider::loadMatch` 拆分 + 等价校验 | `grok-refactor-batch1e.md` | `patches/refactor-batch1e/`、`analyses/refactor-batch1e-loadmatch-split*.md` |
| 6j | 6f | Gemini | War3Launcher `hooker/war3hook_lobby.cpp`、`war3hook_ui.cpp` 按钩子拆文件 | `gemini-refactor-batch6f.md` | `patches/refactor-batch6f/`、`analyses/refactor-batch6f-hook-lobby-ui-split*.md` |

## 提交标题

- War3Bot 已按新号改写提交标题（2026-12-17 强推，只改说明、代码不变）：`f031df7` Grok Batch 1a、`b39c70b` 1b、`57a32a7` 1c、`791cdff` 1d、`19f7984` 1e。改写前的旧 ID 依次是 `d672594`、`7c736e5`、`7d1e3fc`、`3a3f813`、`0ec3688`。
- War3Analysis 派发任务的提交标题也改成「Gemini Batch 6f、Grok Batch 1e」。
- 2026-12-19 用户要求 Gemini 提交标题与 Grok 一样写上代理名：War3Launcher 23 个、War3Bot 10 个提交的说明改写为「重构 Gemini Batch …」并强推（只改说明，树、作者、时间不变）。之后的提交哈希全部变了：War3Launcher `main` `cb8cddc` → `1a15247`，War3Bot `main` `98a2dc2` → `19f7984`；War3Analysis 自己的提交说明（「重构 Batch 6k、Grok Batch 1j」「下一批 Gemini 6l、Grok 1k」「Batch 5a：…」等）同样补上代理名和 Batch，`main` `b777e29` → `7ac8b36`；本仓库文档里引用的旧短哈希已一并替换为新哈希。两个仓库本地留有 `refs/backup/before-gemini-titles` 指向改写前的 `main`。

| 仓库 | 旧 | 新 | 新标题 |
|---|---|---|---|
| War3Launcher | `e12d892` | `335cc42` | 重构 Gemini Batch 1 / b4 |
| War3Launcher | `2b35853` | `1a473f9` | 重构 Gemini Batch 3 |
| War3Launcher | `b4c4896` | `e3890dc` | 重构 Gemini Batch 3b |
| War3Launcher | `3646879` | `88153e6` | 重构 Gemini Batch 4a |
| War3Launcher | `3c18620` | `ae29fca` | 重构 Gemini Batch 4b |
| War3Launcher | `faad099` | `9bd18b3` | 重构 Gemini Batch 5a |
| War3Launcher | `14d91c2` | `a9e780e` | 重构 Gemini Batch 5b |
| War3Launcher | `8e2aaa1` | `0203de5` | 重构 Gemini Batch 5c |
| War3Launcher | `df5e224` | `d1a5755` | 重构 Gemini Batch 5d |
| War3Launcher | `243f20e` | `a999664` | 重构 Gemini Batch 6a |
| War3Launcher | `b28fb3d` | `933405d` | 重构 Gemini Batch 6b |
| War3Launcher | `e57ce81` | `5da50ff` | 重构 Gemini Batch 6c |
| War3Launcher | `219230d` | `7feee17` | 重构 Gemini Batch 6d |
| War3Launcher | `04c2b28` | `7eb7b1b` | 重构 Gemini Batch 6f |
| War3Launcher | `0d60e84` | `f08370b` | 重构 Gemini Batch 6g |
| War3Launcher | `1ed779e` | `486a682` | 重构 Gemini Batch 6h |
| War3Launcher | `a8f1672` | `931b073` | 重构 Gemini Batch 6i |
| War3Launcher | `e5eac79` | `abe3e86` | 重构 Gemini Batch 6j |
| War3Launcher | `7995c7a` | `9baad70` | 重构 Gemini Batch 6k |
| War3Launcher | `c597910` | `92999c5` | 重构 Gemini Batch 6l |
| War3Launcher | `133cf61` | `c9abe65` | 重构 Gemini Batch 6m |
| War3Launcher | `02a2956` | `5b02d2e` | 重构 Gemini Batch 6n |
| War3Launcher | `db522e2` | `f0a2d70` | 重构 Gemini Batch 6o |
| War3Bot | `957c878` | `b8653e4` | 重构 Gemini Batch 1 |
| War3Bot | `979135b` | `db55650` | 重构 Gemini Batch 2 |
| War3Bot | `2a726f6` | `f0974e5` | 重构 Gemini Batch 4a |
| War3Bot | `489fa9c` | `ba53163` | 重构 Gemini Batch 4b |
| War3Bot | `0d9ea61` | `a6bb7d0` | 重构 Gemini Batch 5a |
| War3Bot | `26018b6` | `45f83f5` | 重构 Gemini Batch 5b |
| War3Bot | `1829ea8` | `f9786d7` | 重构 Gemini Batch 6a |
| War3Bot | `6d5aa81` | `cd5fe62` | 重构 Gemini Batch 6b |
| War3Bot | `9e0b80a` | `42f65e1` | 重构 Gemini Batch 6c |
| War3Bot | `e9a1714` | `ab912b7` | 修复窗口拖拽缩放与匹配房间回调，完善测试项目分类、批量运行与 8 项新增测试 |

- 补丁目录 `README.md` / `MOVE-CHECK.md` 里记录的原样命令输出（例如临时目录 `C:\War3Build\b6f`、`b6k`）保留旧号，那是当时实际跑过的路径。

## 以后

- Gemini 下一批是 `6r`；Grok 下一批是 `1q`（6g … 6q、1f … 1p 已合入）。
- 提交标题两边都写上代理名：「重构 Gemini Batch 6r：…」、「重构 Grok Batch 1q：…」；提交说明里引用编号也写全「Gemini Batch 6r」「Grok Batch 1q」。
- 2026-12-19 起统一（用户要求），已推送的旧 Gemini 提交标题也一并改写（见上方「提交标题」一节）。

## 更早的同名目录

- `ce49612`（12-13「清理：移除 refactor-batch6f~6k 补丁目录」）删过一套更早的 `patches/refactor-batch6f` … `6k`，内容与这里不同（如旧 6f = `F1-war3hook-lobby-split.diff`、旧 6h = `H1-matchstats-loadmatch-split.diff`）。
- 现在的 `patches/refactor-batch6f/` 是 Gemini 新的 6f（`J1` / `J2` 两个补丁），查历史时按提交区分，不要和旧目录混淆。
