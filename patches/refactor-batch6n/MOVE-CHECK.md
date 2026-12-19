# Batch 6n 搬移校验报告（`MOVE-CHECK.md`）

- 任务：Gemini Refactor Batch 6n（`N1`：`hooker/war3hook_overlay.cpp` 按子系统拆分为 6 个 `.cpp` 文件）
- 基线：`War3Launcher main@b06a5dc`
- 校验脚本：`D:\Qt\workspace\War3Analysis\patches\refactor-batch6n\tools\verify_batch6n.py`
- 总体结论：**全部 5 项自动化校验 + MSVC / MinGW / `DISABLED_DRAW` 编译 + 干净 `git apply` / 脚本重放均 PASS**

---

## 校验门禁汇总

| 门禁 | 校验项 | 基线 | 拆分后 | 结果 |
|---|---|---:|---:|---|
| Gate 1 | 行多重集（6 个 `.cpp` 合并 vs 基线）+ UTF-8 无 BOM + CRLF | 3,528 行 | 3,558 行（-1 旧标题行，+31 新头注释/`#include`/空行/5 对 `#ifndef DISABLED_DRAW`/`#endif`） | **PASS** |
| Gate 2 | 函数完整度（89 个真实实现 + 13 个 `DISABLED_DRAW` 空桩） | 102 | 102（全部逐字节一致，各恰好出现 1 次） | **PASS** |
| Gate 3 | `dumpbin /symbols` 非 COMDAT 外部定义符号（`/GL-`） | 71 | 71 并集（`dup=0`、`missing=0`、`extra=0`；另 18 个在 `GET_*_LIST` 宏默认关闭下未编入） | **PASS** |
| Gate 4 | 逐行预处理守卫栈 | 3,528 行 | 3,528/3,528 行完全一致 | **PASS** |
| Gate 5 | 字符串字面量多重集（含中文、emoji、树形制表符） | 279（228 unique） | 279（228 unique），零差异 | **PASS** |

---

## 全部 102 个函数搬移对照表（89 实现 + 13 空桩）

| # | 函数名 | 类型 | 基线行号 | 目标文件 | 目标行号 |
|---:|---|---|---:|---|---:|
| 1 | `initD3DGlobals` | 实现 | L8..179 | `war3hook_overlay.cpp` | L8..179 |
| 2 | `initClassicPanel` | 实现 | L181..198 | `war3hook_overlay.cpp` | L181..198 |
| 3 | `initTextureButton` | 实现 | L200..212 | `war3hook_overlay.cpp` | L200..212 |
| 4 | `initClassicButton` | 实现 | L214..228 | `war3hook_overlay.cpp` | L214..228 |
| 5 | `initDangerButton` | 实现 | L230..243 | `war3hook_overlay.cpp` | L230..243 |
| 6 | `initD3DContext` | 实现 | L245..260 | `war3hook_overlay.cpp` | L245..260 |
| 7 | `oglHasContext` | 实现 | L262..266 | `war3hook_overlay_ogl.cpp` | L6..10 |
| 8 | `oglToggleCap` | 实现 | L268..273 | `war3hook_overlay_ogl.cpp` | L12..17 |
| 9 | `oglMapBlend` | 实现 | L276..282 | `war3hook_overlay_ogl.cpp` | L20..26 |
| 10 | `oglSetRenderState` | 实现 | L284..305 | `war3hook_overlay_ogl.cpp` | L28..49 |
| 11 | `oglGetRenderState` | 实现 | L307..313 | `war3hook_overlay_ogl.cpp` | L51..57 |
| 12 | `oglSetTexture` | 实现 | L315..320 | `war3hook_overlay_ogl.cpp` | L59..64 |
| 13 | `oglSetTextureStageState` | 实现 | L322..327 | `war3hook_overlay_ogl.cpp` | L66..71 |
| 14 | `oglGetTextureStageState` | 实现 | L329..335 | `war3hook_overlay_ogl.cpp` | L73..79 |
| 15 | `oglSetFVF` | 实现 | L337..341 | `war3hook_overlay_ogl.cpp` | L81..85 |
| 16 | `oglGetFVF` | 实现 | L343..348 | `war3hook_overlay_ogl.cpp` | L87..92 |
| 17 | `oglTestCooperativeLevel` | 实现 | L350..354 | `war3hook_overlay_ogl.cpp` | L94..98 |
| 18 | `oglSetScissorRect` | 实现 | L357..369 | `war3hook_overlay_ogl.cpp` | L101..113 |
| 19 | `oglDrawPrimitiveUP` | 实现 | L371..415 | `war3hook_overlay_ogl.cpp` | L115..159 |
| 20 | `oglTexRelease` | 实现 | L418..430 | `war3hook_overlay_ogl.cpp` | L162..174 |
| 21 | `oglTexGetLevelDesc` | 实现 | L432..442 | `war3hook_overlay_ogl.cpp` | L176..186 |
| 22 | `oglTexLockRect` | 实现 | L444..452 | `war3hook_overlay_ogl.cpp` | L188..196 |
| 23 | `oglTexUnlockRect` | 实现 | L455..485 | `war3hook_overlay_ogl.cpp` | L199..229 |
| 24 | `oglCreateTexture` | 实现 | L488..507 | `war3hook_overlay_ogl.cpp` | L232..251 |
| 25 | `oglLoadApi` | 实现 | L509..536 | `war3hook_overlay_ogl.cpp` | L253..280 |
| 26 | `initOGLGlobals` | 实现 | L538..576 | `war3hook_overlay_ogl.cpp` | L282..320 |
| 27 | `initOGLContext` | 实现 | L578..600 | `war3hook_overlay_ogl.cpp` | L322..344 |
| 28 | `releaseOGLResources` | 实现 | L602..619 | `war3hook_overlay_ogl.cpp` | L346..363 |
| 29 | `oglApplyStateProtection` | 实现 | L621..692 | `war3hook_overlay_ogl.cpp` | L365..436 |
| 30 | `logD3DError` | 实现 | L695..719 | `war3hook_overlay.cpp` | L262..286 |
| 31 | `logFullD3DVTable` | 实现 | L721..754 | `war3hook_overlay.cpp` | L288..321 |
| 32 | `getAddressString` | 实现 | L756..763 | `war3hook_overlay.cpp` | L323..330 |
| 33 | `getRenderTypeDescription` | 实现 | L765..780 | `war3hook_overlay.cpp` | L332..347 |
| 34 | `getRenderType` | 实现 | L782..816 | `war3hook_overlay.cpp` | L349..383 |
| 35 | `applyStateProtection` | 实现 | L818..868 | `war3hook_overlay.cpp` | L385..435 |
| 36 | `calculateTextPos` | 实现 | L870..893 | `war3hook_overlay.cpp` | L437..460 |
| 37 | `forceConstrainUISetInitialRes` | 实现 | L895..900 | `war3hook_overlay.cpp` | L462..467 |
| 38 | `forceConstrainUI` | 实现 | L902..1081 | `war3hook_overlay.cpp` | L469..648 |
| 39 | `isUIInteracting` | 实现 | L1083..1100 | `war3hook_overlay.cpp` | L650..667 |
| 40 | `lerpColor` | 实现 | L1102..1113 | `war3hook_overlay.cpp` | L669..680 |
| 41 | `multiplyAlpha` | 实现 | L1115..1122 | `war3hook_overlay.cpp` | L682..689 |
| 42 | `moveTowards` | 实现 | L1124..1128 | `war3hook_overlay.cpp` | L691..695 |
| 43 | `updateWindowMouseLock` | 实现 | L1130..1157 | `war3hook_overlay.cpp` | L697..724 |
| 44 | `getTransformedUV` | 实现 | L1160..1182 | `war3hook_overlay.cpp` | L727..749 |
| 45 | `drawMultiLayerRoundedRect` | 实现 | L1184..1297 | `war3hook_overlay_draw.cpp` | L6..119 |
| 46 | `drawRoundedUIRect` | 实现 | L1299..1398 | `war3hook_overlay_draw.cpp` | L121..220 |
| 47 | `drawUIRect` | 实现 | L1400..1490 | `war3hook_overlay_draw.cpp` | L222..312 |
| 48 | `drawUIText` | 实现 | L1492..1538 | `war3hook_overlay_draw.cpp` | L314..360 |
| 49 | `drawRoundedUIText` | 实现 | L1540..1593 | `war3hook_overlay_draw.cpp` | L362..415 |
| 50 | `measureText` | 实现 | L1595..1626 | `war3hook_overlay_draw.cpp` | L417..448 |
| 51 | `isValidD3DAddress` | 实现 | L1628..1641 | `war3hook_overlay_texture.cpp` | L6..19 |
| 52 | `loadAllTextures` | 实现 | L1643..1683 | `war3hook_overlay_texture.cpp` | L21..61 |
| 53 | `loadTexture` | 实现 | L1685..1738 | `war3hook_overlay_texture.cpp` | L63..116 |
| 54 | `getTexture` | 实现 | L1740..1751 | `war3hook_overlay_texture.cpp` | L118..129 |
| 55 | `safeReleaseResource` | 实现 | L1753..1774 | `war3hook_overlay_texture.cpp` | L131..152 |
| 56 | `releaseAllTextures` | 实现 | L1776..1787 | `war3hook_overlay_texture.cpp` | L154..165 |
| 57 | `releaseD3DResources` | 实现 | L1789..1831 | `war3hook_overlay_texture.cpp` | L167..209 |
| 58 | `startupGDIPlus` | 实现 | L1833..1854 | `war3hook_overlay_texture.cpp` | L211..232 |
| 59 | `shutdownGDIPlus` | 实现 | L1856..1863 | `war3hook_overlay_texture.cpp` | L234..241 |
| 60 | `loadTextureUsingGDIPlus` | 实现 | L1865..1935 | `war3hook_overlay_texture.cpp` | L243..313 |
| 61 | `createTextTexture` | 实现 | L1937..2014 | `war3hook_overlay_texture.cpp` | L315..392 |
| 62 | `initOverlayUILayout` | 实现 | L2016..2147 | `war3hook_overlay.cpp` | L751..882 |
| 63 | `drawOverlayAllItems` | 实现 | L2149..2179 | `war3hook_overlay.cpp` | L884..914 |
| 64 | `blpScannerThread` | 实现（`GET_TEXTURE_LIST`） | L2181..2213 | `war3hook_overlay_scan.cpp` | L7..39 |
| 65 | `parseAllBlpResources` | 实现（`GET_TEXTURE_LIST`） | L2215..2327 | `war3hook_overlay_scan.cpp` | L41..153 |
| 66 | `processBlpScanResults` | 实现（`GET_TEXTURE_LIST`） | L2329..2376 | `war3hook_overlay_scan.cpp` | L155..202 |
| 67 | `logDirect3DTextureDetails` | 实现（`GET_TEXTURE_LIST`） | L2378..2414 | `war3hook_overlay_scan.cpp` | L204..240 |
| 68 | `normalizePath` | 实现 | L2416..2428 | `war3hook_overlay_export.cpp` | L6..18 |
| 69 | `getSafeFileName` | 实现 | L2430..2448 | `war3hook_overlay_export.cpp` | L20..38 |
| 70 | `getEncoderClsid` | 实现 | L2450..2470 | `war3hook_overlay_export.cpp` | L40..60 |
| 71 | `findRealD3DTextureByPath` | 实现 | L2472..2573 | `war3hook_overlay_export.cpp` | L62..163 |
| 72 | `pushTextureToSaveQueue` | 实现 | L2575..2640 | `war3hook_overlay_export.cpp` | L165..230 |
| 73 | `enqueueIconConvertRequest` | 实现 | L2642..2663 | `war3hook_overlay_export.cpp` | L232..253 |
| 74 | `saveTextureAsPng` | 实现 | L2665..2731 | `war3hook_overlay_export.cpp` | L255..321 |
| 75 | `saveTextureAsBmp` | 实现 | L2733..2813 | `war3hook_overlay_export.cpp` | L323..403 |
| 76 | `geosetScannerThread` | 实现（`GET_GEOSET_LIST`） | L2816..2839 | `war3hook_overlay_scan.cpp` | L243..266 |
| 77 | `parseAllGeosetResources` | 实现（`GET_GEOSET_LIST`） | L2841..2917 | `war3hook_overlay_scan.cpp` | L268..344 |
| 78 | `processGeosetScanResults` | 实现（`GET_GEOSET_LIST`） | L2919..2977 | `war3hook_overlay_scan.cpp` | L346..404 |
| 79 | `opaqueLayerScannerThread` | 实现（`GET_OPAQUELAYER_LIST`） | L2980..3002 | `war3hook_overlay_scan.cpp` | L407..429 |
| 80 | `parseAllOpaqueLayerResources` | 实现（`GET_OPAQUELAYER_LIST`） | L3004..3066 | `war3hook_overlay_scan.cpp` | L431..493 |
| 81 | `processOpaqueLayerScanResults` | 实现（`GET_OPAQUELAYER_LIST`） | L3068..3092 | `war3hook_overlay_scan.cpp` | L495..519 |
| 82 | `materialScannerThread` | 实现（`GET_MATERIAL_LIST`） | L3095..3121 | `war3hook_overlay_scan.cpp` | L522..548 |
| 83 | `parseAllMaterialResources` | 实现（`GET_MATERIAL_LIST`） | L3123..3244 | `war3hook_overlay_scan.cpp` | L550..671 |
| 84 | `logCursorInfomationList` | 实现（`GET_MATERIAL_LIST`） | L3246..3290 | `war3hook_overlay_scan.cpp` | L673..717 |
| 85 | `processMaterialScanResults` | 实现（`GET_MATERIAL_LIST`） | L3292..3345 | `war3hook_overlay_scan.cpp` | L719..772 |
| 86 | `getFilterModeName` | 实现（`GET_MATERIAL_LIST`） | L3347..3359 | `war3hook_overlay_scan.cpp` | L774..786 |
| 87 | `modelScannerThread` | 实现（`GET_MODEL_LIST`） | L3363..3386 | `war3hook_overlay_scan.cpp` | L790..813 |
| 88 | `parseAllModelResources` | 实现（`GET_MODEL_LIST`） | L3388..3469 | `war3hook_overlay_scan.cpp` | L815..896 |
| 89 | `processModelScanResults` | 实现（`GET_MODEL_LIST`） | L3471..3512 | `war3hook_overlay_scan.cpp` | L898..939 |
| 90 | `startupGDIPlus` | 空桩（`DISABLED_DRAW`） | L3515..3515 | `war3hook_overlay.cpp` | L916..916 |
| 91 | `shutdownGDIPlus` | 空桩（`DISABLED_DRAW`） | L3516..3516 | `war3hook_overlay.cpp` | L917..917 |
| 92 | `forceConstrainUI` | 空桩（`DISABLED_DRAW`） | L3517..3517 | `war3hook_overlay.cpp` | L918..918 |
| 93 | `updateWindowMouseLock` | 空桩（`DISABLED_DRAW`） | L3518..3518 | `war3hook_overlay.cpp` | L919..919 |
| 94 | `isUIInteracting` | 空桩（`DISABLED_DRAW`） | L3519..3519 | `war3hook_overlay.cpp` | L920..920 |
| 95 | `syncToSharedMemory` | 空桩（`DISABLED_DRAW`） | L3520..3520 | `war3hook_overlay.cpp` | L921..921 |
| 96 | `syncPanelKeys` | 空桩（`DISABLED_DRAW`） | L3521..3521 | `war3hook_overlay.cpp` | L922..922 |
| 97 | `vkCodeToKeyText` | 空桩（`DISABLED_DRAW`） | L3522..3522 | `war3hook_overlay.cpp` | L923..923 |
| 98 | `war3CodeToKeyText` | 空桩（`DISABLED_DRAW`） | L3523..3523 | `war3hook_overlay.cpp` | L924..924 |
| 99 | `keyTextToWar3Code` | 空桩（`DISABLED_DRAW`） | L3524..3524 | `war3hook_overlay.cpp` | L925..925 |
| 100 | `getEncoderClsid` | 空桩（`DISABLED_DRAW`） | L3525..3525 | `war3hook_overlay.cpp` | L926..926 |
| 101 | `findRealD3DTextureByPath` | 空桩（`DISABLED_DRAW`） | L3526..3526 | `war3hook_overlay.cpp` | L927..927 |
| 102 | `pushTextureToSaveQueue` | 空桩（`DISABLED_DRAW`） | L3527..3527 | `war3hook_overlay.cpp` | L928..928 |
