# 1.23 启动必崩：版本未识别时偏移查表取到 1.27 的滚轮档位表

- 模型：Claude Opus 5.5
- 时间：2026-12-12
- 目的：11 个版本逐一启动冒烟测试时，1.23.0.6352 启动约 2 秒必崩（4/4），定位并修复
- 命名：`hook-camera-zoom-table-empty-version-crash`
- 验证状态：已修复并实机验证（见文末）

## 现象

- `launch`（单机启动到主菜单 / 战网）后约 2 秒 war3 退出，退出码 0xC0000005，`logs\dumps` 有转储，4 次全中。
- 转储：主线程 DEP 执行违例，EIP = `0x45021B78`（不在任何模块内），每次都是这个**固定值**（game.dll 基址每次不同）。
- 调用点 1.23 `game.dll+0x5501A4`：`mov ecx,[esi+238h]; mov eax,[ecx]; mov edx,[eax+0D0h]; call edx`。
  `eax = game.dll+0x97140C`（真实虚表，.rdata），磁盘上该虚表 `+0xD0` = `game.dll+0x600AA0`，内存里被改成 `0x45021B78`。
- `0x45021B78` 按 float 解释 = **2081.7**，正好是 Hcameras.log「滚轮档位已更新 max=3404.3 → [3404 2963 2523 **2082** 1641 1200]」的第 4 档。

## 根因

1. Launcher 下发「初始视距同步」（`war3hook_ipc.cpp`）早于 `initialize()` 识别版本，此时 `g_detectedWar3Version` 为空。
2. `patchCameraZoomWheelLevelsUnlocked` 用空版本查 `g_offsetsForGameCameraZoomDistanceTable`（只有 1.27 有值 `0x9714D0`）。
3. `findVersionOffsetCore` 的模糊匹配 `key.find(version)`：空串对任何键都成立，于是取到表里第一个有值的版本 1.27 → `0x9714D0`，并缓存。
4. 档位表写入 `writeGameFloatValue` 只拒绝可执行页，不拒绝只读数据页，于是把 4 个 float 写进当前版本 game.dll 的 `+0x9714D0..+0x9714DF`。
5. 每次启动只有这一次查找发生在版本识别前（日志统计 15 次启动各 1 次）。

## 各版本 game.dll `+0x9714D0` 处内容（被写坏的 16 字节）

| 版本 | 所在节 | 原内容 | 后果 |
|---|---|---|---|
| 1.0.17.5988 | 超出映像（SizeOfImage 0x923000） | — | 写到映像外（未观察到崩溃） |
| 1.0.20.6048 | 超出映像（0x924000） | — | 同上 |
| 1.20.4.6074 | 超出映像（0x924000） | — | 同上 |
| 1.21.0.6263 | 超出映像（0x924000） | — | 同上 |
| 1.22.0.6328 | .rdata | 字符串 `e\0\0\0Anim\0\0\0\0Ambi` | 字符串被改 |
| 1.23.0.6352 | .rdata | 虚表 `game.dll+0x97140C` 的 `+0xC4..+0xD0` 槽 | **启动必崩** |
| 1.24.1.6374 | .rdata | 字符串 `ncedOptionsDispl` | 字符串被改 |
| 1.24.4.6387 | .rdata | 字符串 `AdvancedOptionsP` | 字符串被改 |
| 1.25.1.6397 | .rdata | 字符串 `e Auth Address\0\0` | 字符串被改 |
| 1.26.0.6401 | .rdata | 字符串 `e Auth Address\0\0` | 字符串被改 |
| 1.27.0.52240 | .rdata | `1650 1600 1500 1400`（真表） | 正确 |

## 修复（War3Launcher/hooker）

1. `war3hook_engine.cpp` `findVersionOffsetCore`：版本为空直接返回 0（记日志），不再查表。
2. `war3hook_game.cpp` `patchCameraZoomWheelLevelsUnlocked`：版本未识别时直接返回、不缓存；`initialize()`（`war3hook.cpp:2851`）识别版本后会再调一次。
3. 同函数首次写入前校验表内容确实是 `1650/1600/1500/1400`，否则记日志、清偏移、不写。

## 同批修复的 Launcher 问题（冒烟测试中发现）

- `ClientManager::onConnected`：1.17 / 1.20a 文件版本是 `1.0.17.x` / `1.0.20.x`，版本字节取第 2 段得 0 被拒（「无法识别所选游戏版本」）；改为第 2 段为 0 时取第 3 段（0x11 / 0x14，与 bnetd versioncheck 一致）。
- `AiControlManager::installedGameVersion`：1.20.4.6074 的 war3.exe 无版本资源，RemoteControl 读不到已装版本，之后再也不转换文件；改为回退 Game.dll（与钩子 `getWar3Version` 一致）。
- 新增 RemoteControl `launch`：只启动 war3（与登录页「启动游戏」同链路），不建房、不载图，用于版本冒烟。

## 验证

- 修复后 13 次启动（11 版各 1 次 + 1.23 再 2 次）：1.23 3/3 正常；Hcameras.log 只有 1.27 写滚轮档位表。
- 同轮 1.25.1、1.27 各一次约 40 秒后从战网回主菜单并正常退出（退出码 0、钩子有序卸载、无转储）；各重跑 2 次、驻留 60 秒均正常，未复现。
- 1.17–1.23 无法走建房流程：本地只有 DotA 6.83d（需 1.24+），建房报「地图文件与服务器不匹配」。
