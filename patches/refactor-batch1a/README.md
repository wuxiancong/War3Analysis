# Refactor Grok Batch 1a — 补丁应用与编译说明 (`README.md`)

War3Bot `src/client.cpp` 的零行为变化拆分。四个补丁按顺序 `git apply`，每一步对应的源码都已在 MSVC 32-bit Release 下编过。

基线：`War3Bot main@e9a1714`。不要在主工作区 `D:\Qt\workspace\War3Bot` 上直接改；下面的应用记录来自干净检出 `C:\War3Build\b6f-apply`。

## 交付清单

| 文件 | 说明 |
|---|---|
| `F1-bot-client-match.diff` | 对局动作、日志、实时战况与结算 → `src/client_match.cpp` |
| `F2-bot-client-auth.diff` | BNCS 认证、SRP3、频道与房间列表 → `src/client_auth.cpp` |
| `F3-bot-client-chat.diff` | 聊天命令、广播与着色 → `src/client_chat.cpp` |
| `F4-bot-client-room.diff` | 房间、槽位、玩家查询与开局校验 → `src/client_room.cpp` |
| `tools/verify_batch1a.py` | 函数集合、函数体、字符串、预处理守卫、房内命令契约 |
| `MOVE-CHECK.md` | 行号、清单、门禁输出 |
| `DESIGN.md` | 职责划分、未搬移项、疑似 bug、实机验证清单 |

## 应用顺序

在 `War3Bot` 仓库根目录、干净的 `main@e9a1714` 上：

```powershell
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F1-bot-client-match.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F1-bot-client-match.diff
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F2-bot-client-auth.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F2-bot-client-auth.diff
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F3-bot-client-chat.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F3-bot-client-chat.diff
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F4-bot-client-room.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F4-bot-client-room.diff
```

## `git apply --check` / `git apply` 原样输出

干净检出 `e9a1714`，四个补丁按上面的顺序执行。应用后的五个源文件与补丁生成树逐字节一致。

```text
git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F1-bot-client-match.diff
exit=0
(no output)

git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F1-bot-client-match.diff
exit=0
D:/Qt/workspace/War3Analysis/patches/refactor-batch1a/F1-bot-client-match.diff:1801: trailing whitespace.
    
D:/Qt/workspace/War3Analysis/patches/refactor-batch1a/F1-bot-client-match.diff:1928: trailing whitespace.
    
D:/Qt/workspace/War3Analysis/patches/refactor-batch1a/F1-bot-client-match.diff:2067: trailing whitespace.
    
warning: 3 lines add whitespace errors.

git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F2-bot-client-auth.diff
exit=0
(no output)

git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F2-bot-client-auth.diff
exit=0
(no output)

git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F3-bot-client-chat.diff
exit=0
(no output)

git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F3-bot-client-chat.diff
exit=0
(no output)

git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F4-bot-client-room.diff
exit=0
(no output)

git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F4-bot-client-room.diff
exit=0
(no output)
```

F1 的三处 trailing whitespace 是基线函数体里原有的行尾空白，搬走时没有改。`git apply` 退出码仍是 0。

## 编译结果

工具链：`vcvarsall.bat x86`（MSVC 19.52，VS 2026 Build Tools），Qt 5.15.2 `msvc2019`，Ninja，`-j2`，`CMAKE_BUILD_TYPE=Release`。

| 步骤 | 配置 | 结果 |
|---|---|---|
| 基线 | `ENABLED_AI_CONTROL=OFF` | 通过，0 error，0 条 `warning C` |
| 基线 | `ENABLED_AI_CONTROL=ON` | 通过，0 error，0 条 `warning C` |
| 仅 F1 | OFF | 通过，0 error，0 条 `warning C` |
| F1+F2 | OFF | 通过，0 error，0 条 `warning C` |
| F1+F2+F3 | OFF | 通过，0 error，0 条 `warning C` |
| F1–F4 | OFF | 通过，0 error，0 条 `warning C` |
| F1–F4 | ON | 通过，0 error，0 条 `warning C` |

`GLOB_RECURSE` 在新增 cpp 后自动重新配置，没有改 `CMakeLists.txt`。

## 临时目录

编辑、编译和 `git apply` 都在 `C:\War3Build\b6f`、`b6f-diff`、`b6f-apply` 完成。交付写完后这些工作树和 `C:\War3Build\snaps` 已删除。主仓库 `D:\Qt\workspace\War3Bot` 没有提交，也没有推送。

## 回滚

已应用的仓库上，从 F4 往回撤：

```powershell
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F4-bot-client-room.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F3-bot-client-chat.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F2-bot-client-auth.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\F1-bot-client-match.diff
```
