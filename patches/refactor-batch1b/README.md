# Refactor Grok Batch 1b — 补丁应用与编译说明 (`README.md`)

War3Bot `src/botmanager.cpp` 的零行为变化拆分。四个补丁按顺序 `git apply`，每一步对应的源码都已在 MSVC 32-bit Release 下编过。

基线：`War3Bot main@d672594`。不要在主工作区 `D:\Qt\workspace\War3Bot` 上直接改；下面的应用记录来自干净检出 `C:\War3Build\b6g-apply`。

## 交付清单

| 文件 | 说明 |
|---|---|
| `G1-bot-manager-sessions.diff` | 会话绑定、幽灵治理与 Bot 查询 → `src/botmanager_sessions.cpp` |
| `G2-bot-manager-commands.diff` | 客户端命令、巡检与 Ping → `src/botmanager_commands.cpp` |
| `G3-bot-manager-events.diff` | Bot 生命周期与对局事件槽 → `src/botmanager_events.cpp` |
| `G4-bot-manager-accounts.diff` | 池隔离、容量队列与账号注册 → `src/botmanager_accounts.cpp` |
| `tools/verify_batch1b.py` | 函数集合、函数体、字符串、预处理守卫、UTF-8 无 BOM |
| `MOVE-CHECK.md` | 行号、清单、门禁输出 |
| `DESIGN.md` | 职责划分、未搬移项、疑似 bug、实机验证清单 |

## 应用顺序

在 `War3Bot` 仓库根目录、干净的 `main@d672594` 上：

```powershell
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G1-bot-manager-sessions.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G1-bot-manager-sessions.diff
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G2-bot-manager-commands.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G2-bot-manager-commands.diff
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G3-bot-manager-events.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G3-bot-manager-events.diff
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G4-bot-manager-accounts.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G4-bot-manager-accounts.diff
```

## `git apply --check` / `git apply` 原样输出

干净检出 `d672594`，四个补丁按上面的顺序执行。应用后的五个源文件与补丁生成树逐字节一致。

```text
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G1-bot-manager-sessions.diff
exit=0
(no output)

git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G1-bot-manager-sessions.diff
exit=0
(no output)

git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G2-bot-manager-commands.diff
exit=0
(no output)

git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G2-bot-manager-commands.diff
exit=0
(no output)

git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G3-bot-manager-events.diff
exit=0
(no output)

git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G3-bot-manager-events.diff
exit=0
(no output)

git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G4-bot-manager-accounts.diff
exit=0
(no output)

git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G4-bot-manager-accounts.diff
exit=0
(no output)
```

## 编译结果

工具链：`vcvarsall.bat x86`（MSVC 19.52，VS 2026 Build Tools），Qt 5.15.2 `msvc2019`，Ninja，`-j2`，`CMAKE_BUILD_TYPE=Release`。

| 步骤 | 配置 | 结果 |
|---|---|---|
| 基线 | `ENABLED_AI_CONTROL=OFF` | 通过，0 error，0 条 `warning C` |
| 基线 | `ENABLED_AI_CONTROL=ON` | 通过，0 error，0 条 `warning C` |
| 仅 G1 | OFF | 通过，0 error，0 条 `warning C` |
| G1+G2 | OFF | 通过，0 error，0 条 `warning C` |
| G1–G3 | OFF | 通过，0 error，0 条 `warning C` |
| G1–G4 | OFF | 通过，0 error，0 条 `warning C` |
| G1–G4 | ON | 通过，0 error，0 条 `warning C` |

`GLOB_RECURSE` 在新增 cpp 后自动重新配置，没有改 `CMakeLists.txt`。

## 临时目录

编辑、编译和 `git apply` 都在 `C:\War3Build\b6g`、`b6g-diff`、`b6g-apply` 完成。交付写完后这些工作树和 `C:\War3Build\snaps6g` 已删除。主仓库 `D:\Qt\workspace\War3Bot` 没有提交，也没有推送。

## 回滚

已应用的仓库上，从 G4 往回撤：

```powershell
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G4-bot-manager-accounts.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G3-bot-manager-events.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G2-bot-manager-commands.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\G1-bot-manager-sessions.diff
```
