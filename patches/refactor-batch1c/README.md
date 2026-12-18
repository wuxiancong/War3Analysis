# Refactor Grok Batch 1c — 补丁应用与编译说明 (`README.md`)

War3Bot `src/netmanager.cpp` 的零行为变化拆分。三个补丁按顺序 `git apply`，每一步对应的源码都已在 MSVC 32-bit Release 下编过。

基线：`War3Bot main@7c736e5`。不要在主工作区 `D:\Qt\workspace\War3Bot` 上直接改；下面的应用记录来自干净检出 `C:\War3Build\b6h-apply`。

## 交付清单

| 文件 | 说明 |
|---|---|
| `H1-bot-netmanager-handlers.diff` | 协议入站、地图 CRC 与上传 → `src/netmanager_handlers.cpp` |
| `H2-bot-netmanager-send.diff` | 业务出站消息与转发槽 → `src/netmanager_send.cpp` |
| `H3-bot-netmanager-sessions.diff` | 在线状态机、清理与枚举文本 → `src/netmanager_sessions.cpp` |
| `tools/verify_batch1c.py` | 函数集合、函数体、字符串、预处理守卫、UTF-8 无 BOM、文档密钥扫描 |
| `MOVE-CHECK.md` | 行号、清单、门禁输出 |
| `DESIGN.md` | 职责划分、未搬移项、疑似 bug、实机验证清单 |

## 应用顺序

在 `War3Bot` 仓库根目录、干净的 `main@7c736e5` 上：

```powershell
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\H1-bot-netmanager-handlers.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\H1-bot-netmanager-handlers.diff
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\H2-bot-netmanager-send.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\H2-bot-netmanager-send.diff
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\H3-bot-netmanager-sessions.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\H3-bot-netmanager-sessions.diff
```

## `git apply --check` / `git apply` 原样输出

干净检出 `7c736e5`，三个补丁按上面的顺序执行。标准输出和标准错误都是空的。应用后的四个源文件与补丁生成树逐字节一致。

```text
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\H1-bot-netmanager-handlers.diff
exit=0
(no output)

git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\H1-bot-netmanager-handlers.diff
exit=0
(no output)

git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\H2-bot-netmanager-send.diff
exit=0
(no output)

git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\H2-bot-netmanager-send.diff
exit=0
(no output)

git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\H3-bot-netmanager-sessions.diff
exit=0
(no output)

git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\H3-bot-netmanager-sessions.diff
exit=0
(no output)
```

## 编译结果

工具链：`vcvarsall.bat x86`（MSVC 19.52，VS 2026 Build Tools），Qt 5.15.2 `msvc2019`，Ninja，`-j2`，`CMAKE_BUILD_TYPE=Release`。

| 步骤 | 配置 | 结果 |
|---|---|---|
| 基线 | `ENABLED_AI_CONTROL=OFF` | 通过，0 error，0 条 `warning C` |
| 基线 | `ENABLED_AI_CONTROL=ON` | 通过，0 error，0 条 `warning C` |
| 仅 H1 | OFF | 通过，0 error，0 条 `warning C` |
| H1+H2 | OFF | 通过，0 error，0 条 `warning C` |
| H1–H3 | OFF | 通过，0 error，0 条 `warning C` |
| H1–H3 | ON | 通过，0 error，0 条 `warning C` |

`GLOB_RECURSE` 在新增 cpp 后自动重新配置，没有改 `CMakeLists.txt`。

## 临时目录

编辑、编译和 `git apply` 都在 `C:\War3Build\b6h`、`b6h-diff`、`b6h-apply` 完成。交付写完后这些工作树和 `C:\War3Build\snaps6h` 已删除。主仓库 `D:\Qt\workspace\War3Bot` 没有提交，也没有推送。

## 回滚

已应用的仓库上，从 H3 往回撤：

```powershell
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\H3-bot-netmanager-sessions.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\H2-bot-netmanager-send.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\H1-bot-netmanager-handlers.diff
```
