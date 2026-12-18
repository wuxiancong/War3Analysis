# Refactor Grok Batch 1d — 补丁应用与编译说明 (`README.md`)

War3Bot `components/StatsPage.qml` 的零行为变化拆分。三个补丁按顺序 `git apply`，每一步对应的 QML 都已通过 `qmllint`，并在 MSVC 32-bit Release 下完成 `rcc` 与链接。

基线：`War3Bot main@7d1e3fc`。不要在主工作区 `D:\Qt\workspace\War3Bot` 上直接改；下面的应用记录来自干净检出 `C:\War3Build\b6i-apply`。

## 交付清单

| 文件 | 说明 |
|---|---|
| `I1-bot-stats-hero-skill-equip.diff` | 技能与装备面板 → `components/stats/HeroSkillEquipPanel.qml` |
| `I2-bot-stats-packet-stream.diff` | 数据包流面板 → `components/stats/PacketStreamPanel.qml` |
| `I3-bot-stats-traj-map.diff` | 轨迹小地图 → `components/stats/TrajMap.qml` |
| `tools/verify_batch1d.py` | 正文等价、正反向作用域、`ListElement`、根 id、资源路径、UTF-8 无 BOM、`qmllint`、编译日志 |
| `MOVE-CHECK.md` | 行号、作用域、路径、门禁输出 |
| `DESIGN.md` | 接口、导入、疑似 bug、实机验证清单 |

## 应用顺序

在 `War3Bot` 仓库根目录、干净的 `main@7d1e3fc` 上：

```powershell
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\I1-bot-stats-hero-skill-equip.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\I1-bot-stats-hero-skill-equip.diff
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\I2-bot-stats-packet-stream.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\I2-bot-stats-packet-stream.diff
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\I3-bot-stats-traj-map.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\I3-bot-stats-traj-map.diff
```

## `git apply --check` / `git apply` 原样输出

干净检出 `7d1e3fc`，三个补丁按上面的顺序执行。标准输出和标准错误都是空的。应用后的 `StatsPage.qml`、三个新 QML 和 `resources.qrc` 与补丁生成树逐字节一致。

```text
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\I1-bot-stats-hero-skill-equip.diff
exit=0
(no output)

git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\I1-bot-stats-hero-skill-equip.diff
exit=0
(no output)

git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\I2-bot-stats-packet-stream.diff
exit=0
(no output)

git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\I2-bot-stats-packet-stream.diff
exit=0
(no output)

git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\I3-bot-stats-traj-map.diff
exit=0
(no output)

git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\I3-bot-stats-traj-map.diff
exit=0
(no output)
```

## 编译结果

工具链：`vcvarsall.bat x86`（MSVC 19.52，VS 2026 Build Tools），Qt 5.15.2 `msvc2019`，Ninja，`-j2`，`CMAKE_BUILD_TYPE=Release`。`qmllint` 为 `D:\Qt\5.15.2\msvc2019\bin\qmllint.exe`。

| 步骤 | 配置 | 结果 |
|---|---|---|
| 基线 | `ENABLED_AI_CONTROL=OFF` | 通过，0 error，0 条 `warning C` |
| 基线 | `ENABLED_AI_CONTROL=ON` | 通过，0 error，0 条 `warning C` |
| 仅 I1 | OFF | 通过，0 error，0 条 `warning C`，`qmllint` exit 0 |
| I1+I2 | OFF | 通过，0 error，0 条 `warning C`，`qmllint` exit 0 |
| I1–I3 | OFF | 通过，0 error，0 条 `warning C`，`qmllint` exit 0 |
| I1–I3 | ON | 通过，0 error，0 条 `warning C` |

每一阶段都重新编译了 `qrc_resources.cpp` 并完成链接。没有改 `CMakeLists.txt`。

## 临时目录

编辑、编译和 `git apply` 都在 `C:\War3Build\b6i`、`b6i-diff`、`b6i-apply` 完成。交付写完后这些工作树和 `C:\War3Build\snaps6i` 已删除。主仓库 `D:\Qt\workspace\War3Bot` 没有提交，也没有推送。

## 回滚

已应用的仓库上，从 I3 往回撤：

```powershell
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\I3-bot-stats-traj-map.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\I2-bot-stats-packet-stream.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch1d\I1-bot-stats-hero-skill-equip.diff
```
