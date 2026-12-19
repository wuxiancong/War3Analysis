# Batch 6k 搬移校验报告（`MOVE-CHECK.md`）

- 任务：Gemini Refactor Batch 6k（`K1`：`hooker/war3hook_proto_bncs.cpp` 按协议段拆分为 5 个 `.cpp` + 1 个内部头文件 `hooker/war3hook_internal_bncs.h`）
- 基线：`War3Launcher main@4099613`
- 校验脚本：`D:\Qt\workspace\War3Analysis\patches\refactor-batch6k\tools\verify_batch6k.py`
- 总体结论：**全部 6 项自动化校验 + MSVC / MinGW / 无 `ENABLED_LOG` 编译 + 干净 `git apply` / 脚本重放均 PASS**

> [!NOTE]
> 任务正文规则 2 口头写了「84 个」，但任务书自身拆分表合计为 `26 + 18 + 16 + 22 = 82` 个搬移函数 + `24` 个保留函数 = **106** 个 `logBNCS_*` 函数（另加 1 个分派器 `logBNCSPacketDetails`，合计 107 个函数）。本校验严格以基线实际函数数（搬移 82、保留 24）核对，100% 吻合。

---

## 校验门禁汇总

| 门禁 | 校验项 | 基线 | 拆分后 | 结果 |
|---|---|---:|---:|---|
| Gate 1 | 非空行多重集（5 个 `.cpp` 合并 vs 基线，去行尾空白） | 5,501 | 5,526（-83 / +108，全部在白名单内） | **PASS** |
| Gate 2 | 函数完整度与分派器解析（106 `logBNCS_*` + 1 分派器） | 107 | 107（保留 24 逐字节一致；搬移 82 仅去 `static`；106/106 `case` 唯一命中） | **PASS** |
| Gate 3 | `dumpbin /symbols` 外部符号比对（开 `ENABLED_LOG`，`/GL-`） | 40 | 122（missing=0，extra=82，82/82 精确匹配搬移函数） | **PASS** |
| Gate 4 | 预处理守卫栈与内部 `#ifdef ENABLED_LOG` | 107 / 3 处 | 107/107 守卫栈完全一致；内部 `#ifdef ENABLED_LOG` 3/3 保留 | **PASS** |
| Gate 5 | 字符串字面量多重集（含中文、emoji、树形制表符） | 1,165（814 unique） | 1,165（814 unique），零差异 | **PASS** |
| Gate 6 | 编码与换行（UTF-8 无 BOM + CRLF） | 1 `.cpp` | 5 `.cpp` + 1 `.h` 全部 UTF-8 无 BOM + CRLF | **PASS** |

### Gate 1 差异行明细（全部为允许的白名单项）

- **少掉的 83 行**：
  - 原文件第 1 行旧标题注释 1 行：`// war3hook_proto_bncs.cpp —— BNCS (0xFF) 协议包逐类型日志解析`
  - 82 个被搬移函数的原 `static void logBNCS_0xNN_...` 定义首行
- **多出的 108 行**：
  - 5 个 `.cpp` 新文件头注释（每文件 1 行说明 + 4 个新文件各 1 行拆分来源说明 = 9 行）
  - 4 个新文件各自新增 `#include "war3hook_internal.h"`（4 行）、5 个 `.cpp` 新增 `#include "war3hook_internal_bncs.h"`（5 行）、4 个新文件各自新增外层 `#ifdef ENABLED_LOG` / `#endif`（8 行）
  - 82 个被搬移函数去掉 `static` 后的 `void logBNCS_0xNN_...` 定义首行
  - 合计：`9 + 4 + 5 + 8 + 82 = 108` 行，无任何未预期增删行。

---

## 全部 107 个函数搬移对照表

| # | 函数名 | 基线行号 | 目标文件 | 目标行号 | 链接性变化 | 守卫栈 |
|---:|---|---:|---|---:|---|---|
| 1 | `logBNCS_0x00_SID_NULL` | L7..21 | `war3hook_proto_bncs.cpp` | L8..22 | 保持 `static` | `ENABLED_LOG` |
| 2 | `logBNCS_0x02_SID_STOPADV` | L23..46 | `war3hook_proto_bncs.cpp` | L24..47 | 保持 `static` | `ENABLED_LOG` |
| 3 | `logBNCS_0x04_SID_SERVERLIST` | L48..87 | `war3hook_proto_bncs.cpp` | L49..88 | 保持 `static` | `ENABLED_LOG` |
| 4 | `logBNCS_0x05_SID_CLIENTID` | L89..131 | `war3hook_proto_bncs.cpp` | L90..132 | 保持 `static` | `ENABLED_LOG` |
| 5 | `logBNCS_0x06_SID_STARTVERSIONING` | L133..181 | `war3hook_proto_bncs.cpp` | L134..182 | 保持 `static` | `ENABLED_LOG` |
| 6 | `logBNCS_0x07_SID_REPORTVERSION` | L183..237 | `war3hook_proto_bncs.cpp` | L184..238 | 保持 `static` | `ENABLED_LOG` |
| 7 | `logBNCS_0x08_SID_STARTADVEX` | L239..294 | `war3hook_proto_bncs.cpp` | L240..295 | 保持 `static` | `ENABLED_LOG` |
| 8 | `logBNCS_0x09_SID_GETADVLISTEX` | L296..570 | `war3hook_proto_bncs.cpp` | L297..571 | 保持 `static` | `ENABLED_LOG`（内含 2 处 `#ifdef ENABLED_LOG`） |
| 9 | `logBNCS_0x0A_SID_ENTERCHAT` | L572..631 | `war3hook_proto_bncs.cpp` | L573..632 | 保持 `static` | `ENABLED_LOG` |
| 10 | `logBNCS_0x0B_SID_GETCHANNELLIST` | L633..687 | `war3hook_proto_bncs.cpp` | L634..688 | 保持 `static` | `ENABLED_LOG` |
| 11 | `logBNCS_0x0C_SID_JOINCHANNEL` | L689..726 | `war3hook_proto_bncs.cpp` | L690..727 | 保持 `static` | `ENABLED_LOG` |
| 12 | `logBNCS_0x0E_SID_CHATCOMMAND` | L728..782 | `war3hook_proto_bncs.cpp` | L729..783 | 保持 `static` | `ENABLED_LOG` |
| 13 | `logBNCS_0x0F_SID_CHATEVENT` | L784..897 | `war3hook_proto_bncs.cpp` | L785..898 | 保持 `static` | `ENABLED_LOG` |
| 14 | `logBNCS_0x10_SID_LEAVECHAT` | L899..918 | `war3hook_proto_bncs.cpp` | L900..919 | 保持 `static` | `ENABLED_LOG` |
| 15 | `logBNCS_0x12_SID_LOCALEINFO` | L920..987 | `war3hook_proto_bncs.cpp` | L921..988 | 保持 `static` | `ENABLED_LOG` |
| 16 | `logBNCS_0x14_SID_UDPPINGRESPONSE` | L989..1016 | `war3hook_proto_bncs.cpp` | L990..1017 | 保持 `static` | `ENABLED_LOG` |
| 17 | `logBNCS_0x15_SID_CHECKAD` | L1018..1074 | `war3hook_proto_bncs.cpp` | L1019..1075 | 保持 `static` | `ENABLED_LOG` |
| 18 | `logBNCS_0x16_SID_CLICKAD` | L1076..1101 | `war3hook_proto_bncs.cpp` | L1077..1102 | 保持 `static` | `ENABLED_LOG` |
| 19 | `logBNCS_0x17_SID_READMEMORY` | L1103..1156 | `war3hook_proto_bncs.cpp` | L1104..1157 | 保持 `static` | `ENABLED_LOG` |
| 20 | `logBNCS_0x18_SID_REGISTRY` | L1158..1225 | `war3hook_proto_bncs.cpp` | L1159..1226 | 保持 `static` | `ENABLED_LOG` |
| 21 | `logBNCS_0x19_SID_MESSAGEBOX` | L1227..1271 | `war3hook_proto_bncs.cpp` | L1228..1272 | 保持 `static` | `ENABLED_LOG` |
| 22 | `logBNCS_0x1A_SID_STARTADVEX2` | L1273..1348 | `war3hook_proto_bncs.cpp` | L1274..1349 | 保持 `static` | `ENABLED_LOG` |
| 23 | `logBNCS_0x1B_SID_GAMEDATAADDRESS` | L1350..1392 | `war3hook_proto_bncs.cpp` | L1351..1393 | 保持 `static` | `ENABLED_LOG` |
| 24 | `logBNCS_0x1C_SID_STARTADVEX3` | L1394..1527 | `war3hook_proto_bncs.cpp` | L1395..1528 | 保持 `static` | `ENABLED_LOG`（内含 1 处 `#ifdef ENABLED_LOG`） |
| 25 | `logBNCS_0x1D_SID_LOGONCHALLENGEEX` | L1529..1554 | `war3hook_proto_bncs_logon.cpp` | L8..33 | `static` → 外部 | `ENABLED_LOG` |
| 26 | `logBNCS_0x1E_SID_CLIENTID2` | L1556..1613 | `war3hook_proto_bncs_logon.cpp` | L35..92 | `static` → 外部 | `ENABLED_LOG` |
| 27 | `logBNCS_0x1F_SID_LEAVEGAME` | L1615..1634 | `war3hook_proto_bncs_logon.cpp` | L94..113 | `static` → 外部 | `ENABLED_LOG` |
| 28 | `logBNCS_0x20_SID_ANNOUNCEMENT` | L1636..1658 | `war3hook_proto_bncs_logon.cpp` | L115..137 | `static` → 外部 | `ENABLED_LOG` |
| 29 | `logBNCS_0x21_SID_DISPLAYAD` | L1660..1700 | `war3hook_proto_bncs_logon.cpp` | L139..179 | `static` → 外部 | `ENABLED_LOG` |
| 30 | `logBNCS_0x22_SID_NOTIFYJOIN` | L1702..1746 | `war3hook_proto_bncs_logon.cpp` | L181..225 | `static` → 外部 | `ENABLED_LOG` |
| 31 | `logBNCS_0x23_SID_WRITECOOKIE` | L1748..1788 | `war3hook_proto_bncs_logon.cpp` | L227..267 | `static` → 外部 | `ENABLED_LOG` |
| 32 | `logBNCS_0x24_SID_READCOOKIE` | L1790..1818 | `war3hook_proto_bncs_logon.cpp` | L269..297 | `static` → 外部 | `ENABLED_LOG` |
| 33 | `logBNCS_0x25_SID_PING` | L1820..1849 | `war3hook_proto_bncs_logon.cpp` | L299..328 | `static` → 外部 | `ENABLED_LOG` |
| 34 | `logBNCS_0x26_SID_READUSERDATA` | L1851..1955 | `war3hook_proto_bncs_logon.cpp` | L330..434 | `static` → 外部 | `ENABLED_LOG` |
| 35 | `logBNCS_0x27_SID_WRITEUSERDATA` | L1957..2044 | `war3hook_proto_bncs_logon.cpp` | L436..523 | `static` → 外部 | `ENABLED_LOG` |
| 36 | `logBNCS_0x28_SID_LOGONCHALLENGE` | L2046..2068 | `war3hook_proto_bncs_logon.cpp` | L525..547 | `static` → 外部 | `ENABLED_LOG` |
| 37 | `logBNCS_0x29_SID_LOGONRESPONSE` | L2070..2122 | `war3hook_proto_bncs_logon.cpp` | L549..601 | `static` → 外部 | `ENABLED_LOG` |
| 38 | `logBNCS_0x2A_SID_CREATEACCOUNT` | L2124..2171 | `war3hook_proto_bncs_logon.cpp` | L603..650 | `static` → 外部 | `ENABLED_LOG` |
| 39 | `logBNCS_0x2B_SID_SYSTEMINFO` | L2173..2200 | `war3hook_proto_bncs_logon.cpp` | L652..679 | `static` → 外部 | `ENABLED_LOG` |
| 40 | `logBNCS_0x2C_SID_GAMERESULT` | L2202..2295 | `war3hook_proto_bncs_logon.cpp` | L681..774 | `static` → 外部 | `ENABLED_LOG` |
| 41 | `logBNCS_0x2D_SID_GETICONDATA` | L2297..2336 | `war3hook_proto_bncs_logon.cpp` | L776..815 | `static` → 外部 | `ENABLED_LOG` |
| 42 | `logBNCS_0x2E_SID_GETLADDERDATA` | L2338..2456 | `war3hook_proto_bncs_logon.cpp` | L817..935 | `static` → 外部 | `ENABLED_LOG` |
| 43 | `logBNCS_0x2F_SID_FINDLADDERUSER` | L2458..2514 | `war3hook_proto_bncs_logon.cpp` | L937..993 | `static` → 外部 | `ENABLED_LOG` |
| 44 | `logBNCS_0x30_SID_CDKEY` | L2516..2576 | `war3hook_proto_bncs_logon.cpp` | L995..1055 | `static` → 外部 | `ENABLED_LOG` |
| 45 | `logBNCS_0x31_SID_CHANGEPASSWORD` | L2578..2637 | `war3hook_proto_bncs_logon.cpp` | L1057..1116 | `static` → 外部 | `ENABLED_LOG` |
| 46 | `logBNCS_0x32_SID_CHECKDATAFILE` | L2639..2689 | `war3hook_proto_bncs_logon.cpp` | L1118..1168 | `static` → 外部 | `ENABLED_LOG` |
| 47 | `logBNCS_0x33_SID_GETFILETIME` | L2691..2736 | `war3hook_proto_bncs_logon.cpp` | L1170..1215 | `static` → 外部 | `ENABLED_LOG` |
| 48 | `logBNCS_0x34_SID_QUERYREALMS` | L2738..2804 | `war3hook_proto_bncs_logon.cpp` | L1217..1283 | `static` → 外部 | `ENABLED_LOG` |
| 49 | `logBNCS_0x35_SID_PROFILE` | L2806..2872 | `war3hook_proto_bncs_logon.cpp` | L1285..1351 | `static` → 外部 | `ENABLED_LOG` |
| 50 | `logBNCS_0x36_SID_CDKEY2` | L2874..2946 | `war3hook_proto_bncs_logon.cpp` | L1353..1425 | `static` → 外部 | `ENABLED_LOG` |
| 51 | `logBNCS_0x37_SID_unknown_37` | L2948..3061 | `war3hook_proto_bncs_realm.cpp` | L8..121 | `static` → 外部 | `ENABLED_LOG` |
| 52 | `logBNCS_0x39_SID_unknown_39` | L3063..3087 | `war3hook_proto_bncs_realm.cpp` | L123..147 | `static` → 外部 | `ENABLED_LOG` |
| 53 | `logBNCS_0x3A_SID_LOGONRESPONSE2` | L3089..3152 | `war3hook_proto_bncs_realm.cpp` | L149..212 | `static` → 外部 | `ENABLED_LOG` |
| 54 | `logBNCS_0x3C_SID_CHECKDATAFILE2` | L3154..3205 | `war3hook_proto_bncs_realm.cpp` | L214..265 | `static` → 外部 | `ENABLED_LOG` |
| 55 | `logBNCS_0x3D_SID_CREATEACCOUNT2` | L3207..3270 | `war3hook_proto_bncs_realm.cpp` | L267..330 | `static` → 外部 | `ENABLED_LOG` |
| 56 | `logBNCS_0x3E_SID_LOGONREALMEX` | L3272..3365 | `war3hook_proto_bncs_realm.cpp` | L332..425 | `static` → 外部 | `ENABLED_LOG` |
| 57 | `logBNCS_0x3F_SID_STARTVERSIONING2` | L3367..3409 | `war3hook_proto_bncs_realm.cpp` | L427..469 | `static` → 外部 | `ENABLED_LOG` |
| 58 | `logBNCS_0x40_SID_QUERYREALMS2` | L3411..3471 | `war3hook_proto_bncs_realm.cpp` | L471..531 | `static` → 外部 | `ENABLED_LOG` |
| 59 | `logBNCS_0x41_SID_QUERYADURL` | L3473..3508 | `war3hook_proto_bncs_realm.cpp` | L533..568 | `static` → 外部 | `ENABLED_LOG` |
| 60 | `logBNCS_0x42_SID_CDKEY3` | L3510..3568 | `war3hook_proto_bncs_realm.cpp` | L570..628 | `static` → 外部 | `ENABLED_LOG` |
| 61 | `logBNCS_0x43_SID_WARCRAFTunknown` | L3570..3595 | `war3hook_proto_bncs_realm.cpp` | L630..655 | `static` → 外部 | `ENABLED_LOG` |
| 62 | `logBNCS_0x44_SID_WARCRAFTGENERAL` | L3597..3857 | `war3hook_proto_bncs_realm.cpp` | L657..917 | `static` → 外部 | `ENABLED_LOG` |
| 63 | `logBNCS_0x45_SID_NETGAMEPORT` | L3859..3884 | `war3hook_proto_bncs_realm.cpp` | L919..944 | `static` → 外部 | `ENABLED_LOG` |
| 64 | `logBNCS_0x46_SID_NEWS_INFO` | L3886..3948 | `war3hook_proto_bncs_realm.cpp` | L946..1008 | `static` → 外部 | `ENABLED_LOG` |
| 65 | `logBNCS_0x4A_SID_OPTIONALWORK` | L3950..3977 | `war3hook_proto_bncs_realm.cpp` | L1010..1037 | `static` → 外部 | `ENABLED_LOG` |
| 66 | `logBNCS_0x4B_SID_EXTRAWORK` | L3979..4019 | `war3hook_proto_bncs_realm.cpp` | L1039..1079 | `static` → 外部 | `ENABLED_LOG` |
| 67 | `logBNCS_0x4C_SID_REQUIREDWORK` | L4021..4046 | `war3hook_proto_bncs_realm.cpp` | L1081..1106 | `static` → 外部 | `ENABLED_LOG` |
| 68 | `logBNCS_0x4E_SID_TOURNAMENT` | L4048..4131 | `war3hook_proto_bncs_realm.cpp` | L1108..1191 | `static` → 外部 | `ENABLED_LOG` |
| 69 | `logBNCS_0x50_SID_AUTH_INFO` | L4133..4230 | `war3hook_proto_bncs_auth.cpp` | L8..105 | `static` → 外部 | `ENABLED_LOG` |
| 70 | `logBNCS_0x51_SID_AUTH_CHECK` | L4232..4347 | `war3hook_proto_bncs_auth.cpp` | L107..222 | `static` → 外部 | `ENABLED_LOG` |
| 71 | `logBNCS_0x52_SID_AUTH_ACCOUNTCREATE` | L4349..4413 | `war3hook_proto_bncs_auth.cpp` | L224..288 | `static` → 外部 | `ENABLED_LOG` |
| 72 | `logBNCS_0x53_SID_AUTH_ACCOUNTLOGON` | L4415..4489 | `war3hook_proto_bncs_auth.cpp` | L290..364 | `static` → 外部 | `ENABLED_LOG` |
| 73 | `logBNCS_0x54_SID_AUTH_ACCOUNTLOGONPROOF` | L4491..4557 | `war3hook_proto_bncs_auth.cpp` | L366..432 | `static` → 外部 | `ENABLED_LOG` |
| 74 | `logBNCS_0x55_SID_AUTH_ACCOUNTCHANGE` | L4559..4632 | `war3hook_proto_bncs_auth.cpp` | L434..507 | `static` → 外部 | `ENABLED_LOG` |
| 75 | `logBNCS_0x56_SID_AUTH_ACCOUNTCHANGEPROOF` | L4634..4707 | `war3hook_proto_bncs_auth.cpp` | L509..582 | `static` → 外部 | `ENABLED_LOG` |
| 76 | `logBNCS_0x57_SID_AUTH_ACCOUNTUPGRADE` | L4709..4741 | `war3hook_proto_bncs_auth.cpp` | L584..616 | `static` → 外部 | `ENABLED_LOG` |
| 77 | `logBNCS_0x58_SID_AUTH_ACCOUNTUPGRADEPROOF` | L4743..4817 | `war3hook_proto_bncs_auth.cpp` | L618..692 | `static` → 外部 | `ENABLED_LOG` |
| 78 | `logBNCS_0x59_SID_SETEMAIL` | L4819..4848 | `war3hook_proto_bncs_auth.cpp` | L694..723 | `static` → 外部 | `ENABLED_LOG` |
| 79 | `logBNCS_0x5A_SID_RESETPASSWORD` | L4850..4885 | `war3hook_proto_bncs_auth.cpp` | L725..760 | `static` → 外部 | `ENABLED_LOG` |
| 80 | `logBNCS_0x5B_SID_CHANGEEMAIL` | L4887..4926 | `war3hook_proto_bncs_auth.cpp` | L762..801 | `static` → 外部 | `ENABLED_LOG` |
| 81 | `logBNCS_0x5C_SID_SWITCHPRODUCT` | L4928..4953 | `war3hook_proto_bncs_auth.cpp` | L803..828 | `static` → 外部 | `ENABLED_LOG` |
| 82 | `logBNCS_0x5D_SID_REPORTCRASH` | L4955..4979 | `war3hook_proto_bncs_auth.cpp` | L830..854 | `static` → 外部 | `ENABLED_LOG` |
| 83 | `logBNCS_0x5E_SID_WARDEN` | L4981..5130 | `war3hook_proto_bncs_auth.cpp` | L856..1005 | `static` → 外部 | `ENABLED_LOG` |
| 84 | `logBNCS_0x60_SID_GAMEPLAYERSEARCH` | L5132..5171 | `war3hook_proto_bncs_auth.cpp` | L1007..1046 | `static` → 外部 | `ENABLED_LOG` |
| 85 | `logBNCS_0x65_SID_FRIENDSLIST` | L5173..5259 | `war3hook_proto_bncs_social.cpp` | L8..94 | `static` → 外部 | `ENABLED_LOG` |
| 86 | `logBNCS_0x66_SID_FRIENDSUPDATE` | L5261..5314 | `war3hook_proto_bncs_social.cpp` | L96..149 | `static` → 外部 | `ENABLED_LOG` |
| 87 | `logBNCS_0x67_SID_FRIENDSADD` | L5316..5384 | `war3hook_proto_bncs_social.cpp` | L151..219 | `static` → 外部 | `ENABLED_LOG` |
| 88 | `logBNCS_0x68_SID_FRIENDSREMOVE` | L5386..5406 | `war3hook_proto_bncs_social.cpp` | L221..241 | `static` → 外部 | `ENABLED_LOG` |
| 89 | `logBNCS_0x69_SID_FRIENDSPOSITION` | L5408..5432 | `war3hook_proto_bncs_social.cpp` | L243..267 | `static` → 外部 | `ENABLED_LOG` |
| 90 | `logBNCS_0x70_SID_CLANFINDCANDIDATES` | L5434..5500 | `war3hook_proto_bncs_social.cpp` | L269..335 | `static` → 外部 | `ENABLED_LOG` |
| 91 | `logBNCS_0x71_SID_CLANINVITEMULTIPLE` | L5502..5601 | `war3hook_proto_bncs_social.cpp` | L337..436 | `static` → 外部 | `ENABLED_LOG` |
| 92 | `logBNCS_0x72_SID_CLANCREATIONINVITATION` | L5603..5689 | `war3hook_proto_bncs_social.cpp` | L438..524 | `static` → 外部 | `ENABLED_LOG` |
| 93 | `logBNCS_0x73_SID_CLANDISBAND` | L5691..5731 | `war3hook_proto_bncs_social.cpp` | L526..566 | `static` → 外部 | `ENABLED_LOG` |
| 94 | `logBNCS_0x74_SID_CLANMAKECHIEFTAIN` | L5733..5777 | `war3hook_proto_bncs_social.cpp` | L568..612 | `static` → 外部 | `ENABLED_LOG` |
| 95 | `logBNCS_0x75_SID_CLANINFO` | L5779..5816 | `war3hook_proto_bncs_social.cpp` | L614..651 | `static` → 外部 | `ENABLED_LOG` |
| 96 | `logBNCS_0x76_SID_CLANQUITNOTIFY` | L5818..5843 | `war3hook_proto_bncs_social.cpp` | L653..678 | `static` → 外部 | `ENABLED_LOG` |
| 97 | `logBNCS_0x77_SID_CLANINVITATION` | L5845..5890 | `war3hook_proto_bncs_social.cpp` | L680..725 | `static` → 外部 | `ENABLED_LOG` |
| 98 | `logBNCS_0x78_SID_CLANREMOVEMEMBER` | L5892..5937 | `war3hook_proto_bncs_social.cpp` | L727..772 | `static` → 外部 | `ENABLED_LOG` |
| 99 | `logBNCS_0x79_SID_CLANINVITATIONRESPONSE` | L5939..6008 | `war3hook_proto_bncs_social.cpp` | L774..843 | `static` → 外部 | `ENABLED_LOG` |
| 100 | `logBNCS_0x7A_SID_CLANRANKCHANGE` | L6010..6073 | `war3hook_proto_bncs_social.cpp` | L845..908 | `static` → 外部 | `ENABLED_LOG` |
| 101 | `logBNCS_0x7B_SID_CLANSETMOTD` | L6075..6100 | `war3hook_proto_bncs_social.cpp` | L910..935 | `static` → 外部 | `ENABLED_LOG` |
| 102 | `logBNCS_0x7C_SID_CLANMOTD` | L6102..6139 | `war3hook_proto_bncs_social.cpp` | L937..974 | `static` → 外部 | `ENABLED_LOG` |
| 103 | `logBNCS_0x7D_SID_CLANMEMBERLIST` | L6141..6222 | `war3hook_proto_bncs_social.cpp` | L976..1057 | `static` → 外部 | `ENABLED_LOG` |
| 104 | `logBNCS_0x7E_SID_CLANMEMBERREMOVED` | L6224..6246 | `war3hook_proto_bncs_social.cpp` | L1059..1081 | `static` → 外部 | `ENABLED_LOG` |
| 105 | `logBNCS_0x7F_SID_CLANMEMBERSTATUSCHANGE` | L6248..6310 | `war3hook_proto_bncs_social.cpp` | L1083..1145 | `static` → 外部 | `ENABLED_LOG` |
| 106 | `logBNCS_0x81_SID_CLANMEMBERRANKCHANGE` | L6312..6360 | `war3hook_proto_bncs_social.cpp` | L1147..1195 | `static` → 外部 | `ENABLED_LOG` |
| 107 | `logBNCSPacketDetails` | L6362..6476 | `war3hook_proto_bncs.cpp` | L1530..1644 | 保持外部（`war3hook.h:3064`） | `ENABLED_LOG` |
