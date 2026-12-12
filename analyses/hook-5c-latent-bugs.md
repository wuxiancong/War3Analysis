# Hooker 5c 审查遗留的 4 个既有 bug 修复

- 模型：Claude Opus 5.5
- 时间：2026-12-11
- 目的：修复 Batch 5c 重构审查时发现、但为"零行为变化"保留的 4 个 hook 既有 bug，并核对全部 11 个 game.dll 版本
- 命名：`hook-5c-latent-bugs`

## 修复清单

| # | 位置 | 问题 | 修复 | 实际影响 |
|---|---|---|---|---|
| 1 | `war3hook_lobby.cpp` `hookGameNetEventSlotInfoJoin` | 兜底 `findVersionOffset(...)` 返回值被丢弃 | 赋给 `g_offsetForGameNetEventSlotInfoJoin[0]/[1]` | `initialize()` 已用相同参数预算，正常流程无变化；只修复预算为 0 时的兜底 |
| 2 | `war3hook_lobby.cpp` `kHookDesc_GameChatRecipientInGame_` | `secondIsSubFunc=false`，兜底解析 `[1]` 不解 opcode，与 `initialize()`（`true`）不一致 | 改为 `true` | 同上，只影响兜底 |
| 3 | `war3hook_engine.cpp` 单特征码重载 `findVersionOffset(..., const std::string&, bool)` | 旧实现 `if (op != A1 && op != B9) return offset;` 使后面的 E8/E9/68 分支永远走不到（5c 保留为 `LegacyMovOnly`） | 删除 `LegacyMovOnly`，改用与多特征码重载相同的 `Full6ByteVerbose`（E8/E9 相对、FF 15 间接、A1/B9/68 绝对） | 唯一调用者 `EnterCriticalSectionWrap[1]`；11 版预设处字节都不是这些 opcode，预设结果不变；只修复特征码兜底（命中 `E8` 调用点时现在返回被调函数） |
| 4 | `war3hook.h` | 3 个原型与定义不符：`applyRigidPhysics`（12 vs 13 参）、`resolveAxisPush`（6 vs 7 参）、`installInlineHookEx`（`InlineHookResult&` vs `InlineHookResultEx&`），另有未实现的 `findVersionVtable`/`performVtableTest` | 删除这些过期声明（正确声明在 `war3hook_internal_runtime.h` / `war3hook_internal_engine.h`） | 无；编译通过 |
| 5（新发现） | `war3hook_offsets.cpp` `g_offsetsForEnterCriticalSectionWrap[1]` 1.25.1 | 预设 `0x5B4D80` 不是调用点 `[0]=0x6607F3` 的被调函数 | 改为 `0x6D8170`（字节 `51 FF 15 74 D1 86 6F C3`，与 1.26 同形） | 该 hook 在 `#ifndef DISABLED_HOOK` 内，当前构建未安装 |

## EnterCriticalSectionWrap 全版本核对（RVA）

由 `versions/<ver>/Game.dll` 静态读取：`[0]` 处 `E8 rel32` 的目标 vs 表中 `[1]`。

| 版本 | [0] 调用点 | 调用目标 | 表 [1] | [1] 处字节 | 结论 |
|---|---|---|---|---|---|
| 1.0.17.5988 | 0x6E13EB | 0x636D6C | 0x636D6C | FF 25 (jmp [IAT]) | 一致 |
| 1.0.20.6048 | 0x6E18EB | 0x63726C | 0x63726C | FF 25 | 一致 |
| 1.20.4.6074 | 0x6E222B | 0x637BAC | 0x637BAC | FF 25 | 一致 |
| 1.21.0.6263 | 0x6E628E | 0x63BBCC | 0x63BBCC | FF 25 | 一致 |
| 1.22.0.6328 | 0x650773 | 0x6C7B10 | 0x6C7B10 | 51 FF 15 | 一致 |
| 1.23.0.6352 | 0x652723 | 0x6CA090 | 0x6CA090 | 51 FF 15 | 一致 |
| 1.24.1.6374 | 0x661113 | 0x6D8A80 | 0x6D8A80 | 51 FF 15 | 一致 |
| 1.24.4.6387 | 0x6611C3 | 0x6D8B40 | 0x6D8B40 | 51 FF 15 | 一致 |
| 1.25.1.6397 | 0x6607F3 | **0x6D8170** | ~~0x5B4D80~~ → 0x6D8170 | 51 FF 15 | **已修正** |
| 1.26.0.6401 | 0x660A23 | 0x6D83A0 | 0x6D83A0 | 51 FF 15 | 一致 |
| 1.27.0.52240 | 0x8485EC | 0x1577E0 | 0x1577E0 | 51 FF 15 | 一致 |

`[1]` 处首字节为 `FF 25` / `51` / `81`，不在新解析器处理的 opcode 内，因此修复 #3 不改变任何预设结果。

## 运行核对

- `ChatRecipientInGame_` / `NetEventSlotInfoJoin` 安装地址（相对 game.dll）修复前后一致（基址随 ASLR 变化，比较地址低位）：1.26 修改/函数地址低位 `C981/B480`、`2384/D040`；1.27 `1876/5CF0`、`1067/0610`。
- 1.27 `offsets_dump.log` 修复前后逐字节相同。
- L-1 延迟注入 1.26、1.27 各 8/8；全量回归见提交说明。

## 待办：同类表项疑点（未修改）

`0x5B4D80` 还出现在 1.25.1 的 3 张表 `[1]` 中：

| 表 | 1.25.1 [0] | [0] 调用目标 | 表 [1] |
|---|---|---|---|
| `g_offsetsForGameCustomGameJoinMyRoom` | 0x5BAA0A | 0x5B4D80 | 0x5B4D80（一致） |
| `g_offsetsForGameCustomGameFillMyList` | 0x5BAA7A | 0x585F80 | 0x5B4D80（疑错） |
| `g_offsetsForGameGetFirstVisibleIndex` | 0x5BAA7A | 0x585F80 | 0x5B4D80（疑错） |

1.24.1 这两张表的 `[1]` 也是与 `JoinMyRoom` 相同的 `0x5B56A0`（1.24.4 为 `0x586C20`），疑为复制错误；`GetFirstVisibleIndex[0]` 在 1.22–1.25 与 `FillMyList[0]` 相同而 1.26/1.27 不同，也需核。建议写脚本对全部"调用点 + 被调函数"双偏移表逐版本校验。
