# Batch 6l 搬移校验报告（`MOVE-CHECK.md`）

- 任务：Gemini Refactor Batch 6l（`L1`：`hooker/war3hook_proto_w3gs.cpp` 按包号区间拆分为 3 个 `.cpp` + 1 个内部头文件 `hooker/war3hook_internal_w3gs.h`）
- 基线：`War3Launcher main@2b5bc73`
- 校验脚本：`D:\Qt\workspace\War3Analysis\patches\refactor-batch6l\tools\verify_batch6l.py`
- 总体结论：**全部 6 项自动化校验 + MSVC / MinGW / 无 `ENABLED_LOG` 编译 + 干净 `git apply` / 脚本重放均 PASS**

---

## 校验门禁汇总

| 门禁 | 校验项 | 基线 | 拆分后 | 结果 |
|---|---|---:|---:|---|
| Gate 1 | 非空行多重集（3 个 `.cpp` 合并 vs 基线，去行尾空白） | 1,841 | 1,854（-52 / +65，全部在白名单内） | **PASS** |
| Gate 2 | 函数完整度与分派器解析（62 `logW3GS_*` + 1 分派器） | 63 | 63（保留 11 逐字节一致；搬移 51 仅去 `static`；71 `case` / 62 调用唯一命中） | **PASS** |
| Gate 3 | `dumpbin /symbols` 外部符号比对（开 `ENABLED_LOG`，`/GL-`） | 39 | 90（missing=0，extra=51：`game` 26 + `net` 25；保留文件 `UNDEF` 引用 51/51 一一对应） | **PASS** |
| Gate 4 | 预处理守卫栈 | 63 | 63/63 守卫栈完全一致（全部位于 `ENABLED_LOG` 内） | **PASS** |
| Gate 5 | 字符串字面量多重集（含中文、emoji、树形制表符） | 295（214 unique） | 295（214 unique），零差异 | **PASS** |
| Gate 6 | 编码与换行（UTF-8 无 BOM + CRLF） | 1 `.cpp` | 3 `.cpp` + 1 `.h` 全部 UTF-8 无 BOM + CRLF | **PASS** |

### Gate 1 差异行明细（全部为允许的白名单项）

- **少掉的 52 行**：
  - 原文件第 1 行旧标题注释 1 行：`// war3hook_proto_w3gs.cpp —— W3GS (0xF7) 协议包逐类型日志解析`
  - 51 个被搬移函数的原 `static void logW3GS_0xNN_...` 定义首行
- **多出的 65 行**：
  - 3 个 `.cpp` 新文件头注释（每文件 1 行说明 + 2 个新文件各 1 行拆分来源说明 = 5 行）
  - 2 个新文件各自新增 `#include "war3hook_internal.h"`（2 行）、3 个 `.cpp` 新增 `#include "war3hook_internal_w3gs.h"`（3 行）、2 个新文件各自新增外层 `#ifdef ENABLED_LOG` / `#endif`（4 行）
  - 51 个被搬移函数去掉 `static` 后的 `void logW3GS_0xNN_...` 定义首行
  - 合计：`5 + 2 + 3 + 4 + 51 = 65` 行，无任何未预期增删行。

---

## 全部 63 个函数搬移对照表

| # | 函数名 | 基线行号 | 目标文件 | 目标行号 | 链接性变化 | 守卫栈 |
|---:|---|---:|---|---:|---|---|
| 1 | `logW3GS_0x01_W3GS_PING_FROM_HOST` | L7..32 | `war3hook_proto_w3gs.cpp` | L8..33 | 保持 `static` | `ENABLED_LOG` |
| 2 | `logW3GS_0x02_W3GS_SLOTINFOJOIN_LEGACY` | L34..60 | `war3hook_proto_w3gs.cpp` | L35..61 | 保持 `static` | `ENABLED_LOG` |
| 3 | `logW3GS_0x03_RESERVED` | L62..75 | `war3hook_proto_w3gs.cpp` | L63..76 | 保持 `static` | `ENABLED_LOG` |
| 4 | `logW3GS_0x04_W3GS_SLOTINFOJOIN` | L77..195 | `war3hook_proto_w3gs.cpp` | L78..196 | 保持 `static` | `ENABLED_LOG` |
| 5 | `logW3GS_0x05_W3GS_REJECTJOIN` | L197..227 | `war3hook_proto_w3gs.cpp` | L198..228 | 保持 `static` | `ENABLED_LOG` |
| 6 | `logW3GS_0x06_W3GS_PLAYERINFO` | L229..296 | `war3hook_proto_w3gs.cpp` | L230..297 | 保持 `static` | `ENABLED_LOG` |
| 7 | `logW3GS_0x07_W3GS_PLAYERLEFT` | L298..334 | `war3hook_proto_w3gs.cpp` | L299..335 | 保持 `static` | `ENABLED_LOG` |
| 8 | `logW3GS_0x08_W3GS_PLAYERLOADED` | L336..358 | `war3hook_proto_w3gs.cpp` | L337..359 | 保持 `static` | `ENABLED_LOG` |
| 9 | `logW3GS_0x09_W3GS_SLOTINFO` | L360..462 | `war3hook_proto_w3gs.cpp` | L361..463 | 保持 `static` | `ENABLED_LOG` |
| 10 | `logW3GS_0x0A_W3GS_COUNTDOWN_START` | L464..484 | `war3hook_proto_w3gs.cpp` | L465..485 | 保持 `static` | `ENABLED_LOG` |
| 11 | `logW3GS_0x0B_W3GS_COUNTDOWN_END` | L486..505 | `war3hook_proto_w3gs.cpp` | L487..506 | 保持 `static` | `ENABLED_LOG` |
| 12 | `logW3GS_0x0C_W3GS_INCOMING_ACTION` | L507..589 | `war3hook_proto_w3gs_game.cpp` | L8..90 | `static` → 外部 | `ENABLED_LOG` |
| 13 | `logW3GS_0x0D_RESERVED` | L591..604 | `war3hook_proto_w3gs_game.cpp` | L92..105 | `static` → 外部 | `ENABLED_LOG` |
| 14 | `logW3GS_0x0E_RESERVED` | L606..619 | `war3hook_proto_w3gs_game.cpp` | L107..120 | `static` → 外部 | `ENABLED_LOG` |
| 15 | `logW3GS_0x0F_W3GS_CHAT_FROM_HOST` | L621..707 | `war3hook_proto_w3gs_game.cpp` | L122..208 | `static` → 外部 | `ENABLED_LOG` |
| 16 | `logW3GS_0x10_W3GS_START_LAG` | L709..747 | `war3hook_proto_w3gs_game.cpp` | L210..248 | `static` → 外部 | `ENABLED_LOG` |
| 17 | `logW3GS_0x11_W3GS_STOP_LAG` | L749..773 | `war3hook_proto_w3gs_game.cpp` | L250..274 | `static` → 外部 | `ENABLED_LOG` |
| 18 | `logW3GS_0x12_to_0x13_FALLTHROUGH` | L776..792 | `war3hook_proto_w3gs_game.cpp` | L277..293 | `static` → 外部 | `ENABLED_LOG` |
| 19 | `logW3GS_0x14_W3GS_CHEAT_ID` | L794..807 | `war3hook_proto_w3gs_game.cpp` | L295..308 | `static` → 外部 | `ENABLED_LOG` |
| 20 | `logW3GS_0x15_to_0x1B_FALLTHROUGH` | L810..848 | `war3hook_proto_w3gs_game.cpp` | L311..349 | `static` → 外部 | `ENABLED_LOG` |
| 21 | `logW3GS_0x1C_W3GS_HOST_KICK_PLAYER` | L850..869 | `war3hook_proto_w3gs_game.cpp` | L351..370 | `static` → 外部 | `ENABLED_LOG` |
| 22 | `logW3GS_0x1D_to_0x1E_FALLTHROUGH` | L872..939 | `war3hook_proto_w3gs_game.cpp` | L373..440 | `static` → 外部 | `ENABLED_LOG` |
| 23 | `logW3GS_0x1F_to_0x20_FALLTHROUGH` | L942..958 | `war3hook_proto_w3gs_game.cpp` | L443..459 | `static` → 外部 | `ENABLED_LOG` |
| 24 | `logW3GS_0x21_W3GS_LEAVEREQ` | L960..993 | `war3hook_proto_w3gs_game.cpp` | L461..494 | `static` → 外部 | `ENABLED_LOG` |
| 25 | `logW3GS_0x22_RESERVED` | L995..1008 | `war3hook_proto_w3gs_game.cpp` | L496..509 | `static` → 外部 | `ENABLED_LOG` |
| 26 | `logW3GS_0x23_W3GS_GAMELOADED_SELF` | L1010..1029 | `war3hook_proto_w3gs_game.cpp` | L511..530 | `static` → 外部 | `ENABLED_LOG` |
| 27 | `logW3GS_0x24_W3GS_GAMELOADED_OTHERS` | L1031..1044 | `war3hook_proto_w3gs_game.cpp` | L532..545 | `static` → 外部 | `ENABLED_LOG` |
| 28 | `logW3GS_0x25_W3GS_GAMESTART` | L1046..1059 | `war3hook_proto_w3gs_game.cpp` | L547..560 | `static` → 外部 | `ENABLED_LOG` |
| 29 | `logW3GS_0x26_W3GS_OUTGOING_ACTION` | L1061..1105 | `war3hook_proto_w3gs_game.cpp` | L562..606 | `static` → 外部 | `ENABLED_LOG` |
| 30 | `logW3GS_0x27_W3GS_OUTGOING_KEEPALIVE` | L1107..1128 | `war3hook_proto_w3gs_game.cpp` | L608..629 | `static` → 外部 | `ENABLED_LOG` |
| 31 | `logW3GS_0x28_W3GS_CHAT_TO_HOST` | L1130..1215 | `war3hook_proto_w3gs_game.cpp` | L631..716 | `static` → 外部 | `ENABLED_LOG` |
| 32 | `logW3GS_0x29_W3GS_DROPREQ` | L1217..1236 | `war3hook_proto_w3gs_game.cpp` | L718..737 | `static` → 外部 | `ENABLED_LOG` |
| 33 | `logW3GS_0x2A_RESERVED` | L1238..1251 | `war3hook_proto_w3gs_game.cpp` | L739..752 | `static` → 外部 | `ENABLED_LOG` |
| 34 | `logW3GS_0x2B_RESERVED` | L1253..1266 | `war3hook_proto_w3gs_game.cpp` | L754..767 | `static` → 外部 | `ENABLED_LOG` |
| 35 | `logW3GS_0x2C_RESERVED` | L1268..1281 | `war3hook_proto_w3gs_game.cpp` | L769..782 | `static` → 外部 | `ENABLED_LOG` |
| 36 | `logW3GS_0x2D_RESERVED` | L1283..1296 | `war3hook_proto_w3gs_game.cpp` | L784..797 | `static` → 外部 | `ENABLED_LOG` |
| 37 | `logW3GS_0x2E_RESERVED` | L1298..1311 | `war3hook_proto_w3gs_game.cpp` | L799..812 | `static` → 外部 | `ENABLED_LOG` |
| 38 | `logW3GS_0x2F_W3GS_SEARCHGAME` | L1313..1348 | `war3hook_proto_w3gs_net.cpp` | L8..43 | `static` → 外部 | `ENABLED_LOG` |
| 39 | `logW3GS_0x30_W3GS_GAMEINFO` | L1350..1413 | `war3hook_proto_w3gs_net.cpp` | L45..108 | `static` → 外部 | `ENABLED_LOG` |
| 40 | `logW3GS_0x31_W3GS_CREATEGAME` | L1415..1441 | `war3hook_proto_w3gs_net.cpp` | L110..136 | `static` → 外部 | `ENABLED_LOG` |
| 41 | `logW3GS_0x32_W3GS_REFRESHGAME` | L1443..1469 | `war3hook_proto_w3gs_net.cpp` | L138..164 | `static` → 外部 | `ENABLED_LOG` |
| 42 | `logW3GS_0x33_W3GS_DECREATEGAME` | L1471..1493 | `war3hook_proto_w3gs_net.cpp` | L166..188 | `static` → 外部 | `ENABLED_LOG` |
| 43 | `logW3GS_0x34_RESERVED` | L1495..1508 | `war3hook_proto_w3gs_net.cpp` | L190..203 | `static` → 外部 | `ENABLED_LOG` |
| 44 | `logW3GS_0x35_W3GS_PING_FROM_OTHERS` | L1510..1535 | `war3hook_proto_w3gs_net.cpp` | L205..230 | `static` → 外部 | `ENABLED_LOG` |
| 45 | `logW3GS_0x36_W3GS_PONG_TO_OTHERS` | L1537..1561 | `war3hook_proto_w3gs_net.cpp` | L232..256 | `static` → 外部 | `ENABLED_LOG` |
| 46 | `logW3GS_0x37_W3GS_CLIENTINFO` | L1563..1596 | `war3hook_proto_w3gs_net.cpp` | L258..291 | `static` → 外部 | `ENABLED_LOG` |
| 47 | `logW3GS_0x38_RESERVED` | L1598..1611 | `war3hook_proto_w3gs_net.cpp` | L293..306 | `static` → 外部 | `ENABLED_LOG` |
| 48 | `logW3GS_0x39_RESERVED` | L1613..1626 | `war3hook_proto_w3gs_net.cpp` | L308..321 | `static` → 外部 | `ENABLED_LOG` |
| 49 | `logW3GS_0x3A_RESERVED` | L1628..1641 | `war3hook_proto_w3gs_net.cpp` | L323..336 | `static` → 外部 | `ENABLED_LOG` |
| 50 | `logW3GS_0x3B_RESERVED` | L1643..1656 | `war3hook_proto_w3gs_net.cpp` | L338..351 | `static` → 外部 | `ENABLED_LOG` |
| 51 | `logW3GS_0x3C_RESERVED` | L1658..1671 | `war3hook_proto_w3gs_net.cpp` | L353..366 | `static` → 外部 | `ENABLED_LOG` |
| 52 | `logW3GS_0x3D_W3GS_MAPCHECK` | L1673..1734 | `war3hook_proto_w3gs_net.cpp` | L368..429 | `static` → 外部 | `ENABLED_LOG` |
| 53 | `logW3GS_0x3F_W3GS_STARTDOWNLOAD` | L1736..1770 | `war3hook_proto_w3gs_net.cpp` | L431..465 | `static` → 外部 | `ENABLED_LOG` |
| 54 | `logW3GS_0x40_RESERVED` | L1772..1785 | `war3hook_proto_w3gs_net.cpp` | L467..480 | `static` → 外部 | `ENABLED_LOG` |
| 55 | `logW3GS_0x41_RESERVED` | L1787..1800 | `war3hook_proto_w3gs_net.cpp` | L482..495 | `static` → 外部 | `ENABLED_LOG` |
| 56 | `logW3GS_0x42_W3GS_MAPSIZE` | L1802..1828 | `war3hook_proto_w3gs_net.cpp` | L497..523 | `static` → 外部 | `ENABLED_LOG` |
| 57 | `logW3GS_0x43_W3GS_MAPPART` | L1830..1867 | `war3hook_proto_w3gs_net.cpp` | L525..562 | `static` → 外部 | `ENABLED_LOG` |
| 58 | `logW3GS_0x44_W3GS_MAPPARTOK` | L1869..1897 | `war3hook_proto_w3gs_net.cpp` | L564..592 | `static` → 外部 | `ENABLED_LOG` |
| 59 | `logW3GS_0x45_W3GS_MAPPARTNOTOK` | L1899..1929 | `war3hook_proto_w3gs_net.cpp` | L594..624 | `static` → 外部 | `ENABLED_LOG` |
| 60 | `logW3GS_0x46_W3GS_PONG_TO_HOST` | L1931..1954 | `war3hook_proto_w3gs_net.cpp` | L626..649 | `static` → 外部 | `ENABLED_LOG` |
| 61 | `logW3GS_0x47_RESERVED` | L1956..1969 | `war3hook_proto_w3gs_net.cpp` | L651..664 | `static` → 外部 | `ENABLED_LOG` |
| 62 | `logW3GS_0x48_W3GS_INCOMING_ACTION2` | L1971..2033 | `war3hook_proto_w3gs_net.cpp` | L666..728 | `static` → 外部 | `ENABLED_LOG` |
| 63 | `logW3GSPacketDetails` | L2035..2117 | `war3hook_proto_w3gs.cpp` | L508..590 | 保持外部（`war3hook.h`） | `ENABLED_LOG` |
