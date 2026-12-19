# Refactor Batch 5d Design Document (`war3hook_overlay.cpp` Split & D2 Signature Audit)

- **Baseline**: `War3Launcher main@cc174ad`
- **Scope**: `hooker/war3hook_overlay.cpp` (7,407 lines) + `CMakeLists.txt` ONLY.
- **Strictly Untouched (Parallel Work Protection)**: `hooker/war3hook_ui.cpp`, `hooker/war3hook_engine.cpp`, `hooker/war3hook_offsets.cpp`, `loader/*`, `hooker/war3hook_ai*`, `War3Bot/*`, and `installInlineHookEx`.
- **Principle**: 100% pure verbatim move — zero logic, coordinate, color, timing, or drawing changes.

---

## 1. D1 — `war3hook_overlay.cpp` Split (`d1-overlay-split.diff`)

Split `hooker/war3hook_overlay.cpp` (**7,407 → 3,528 lines**, -52.4%) along its existing logical sections into 5 compilation units (all registered in `CMakeLists.txt` under `War3Hook`, all guarded by `#ifndef DISABLED_DRAW` to preserve `DISABLED_DRAW` builds identically):

| File | Lines | Functions | Scope / Contained Functions |
|---|---:|---:|---|
| `hooker/war3hook_overlay.cpp` | 3,528 | 102 | Core D3D/OGL backend (`initD3DGlobals`, `init*Panel`/`init*Button`, `initD3DContext`, OGL shim `ogl*`, `initOGL*`, `releaseOGLResources`, `oglApplyStateProtection`), render/state utilities (`logD3DError`, `logFullD3DVTable`, `getRenderType*`, `applyStateProtection`, `calculateTextPos`, `forceConstrainUI*`, `isUIInteracting`, `lerpColor`, `multiplyAlpha`, `moveTowards`, `updateWindowMouseLock`), low-level geometry & texture primitives (`getTransformedUV`, `drawMultiLayerRoundedRect`, `drawRoundedUIRect`, `drawUIRect`, `drawUIText`, `drawRoundedUIText`, `measureText`, `isValidD3DAddress`, `loadAllTextures`, `safeReleaseResource`, `releaseAllTextures`, `releaseD3DResources`, `startupGDIPlus`, `shutdownGDIPlus`, `loadTextureUsingGDIPlus`, `createTextTexture`, `initOverlayUILayout`, `drawOverlayAllItems`), asset scanners (`blp`/`geoset`/`opaqueLayer`/`material`/`model`), texture save helpers, and `#else` `DISABLED_DRAW` stubs |
| `hooker/war3hook_overlay_widgets.cpp` | 1,676 | 27 | UI widget primitives & key-code helpers: `processAndDrawText`, `getSwitchPreset`, `processAndDrawSwitch`, `getSliderPreset`, `processAndDrawSlider`, `getProgressBarPreset`, `processAndDrawProgressBar`, `beginClip`, `endClip`, `vkCodeToKeyText`, `war3BaseKeyFromText`, `war3BaseKeyToText`, `keyTextToWar3Code`, `war3CodeToKeyText`, `getInputPreset`, `processAndDrawInput`, `getComboPreset`, `uiHasCjk` (static), `drawComboText` (static), `processAndDrawComboBox`, `drawComboBoxDropdown`, `getCheckBoxPreset`, `processAndDrawCheckBox`, `processAndDrawCheckBoxGroup`, `getRadioBtnPreset`, `processAndDrawRadioBtn`, `processAndDrawLabel` |
| `hooker/war3hook_overlay_physics.cpp` | 895 | 19 | Button/panel rigid physics, docking/binding, accordion animation & drawing: `isMouseBlocked`, `getBindSide`, `getAnchorResult`, `isTouching`, `resolveAxisPush`, `applyRigidPhysics`, `handleButtonPhysicsAndBinding`, `processAndDrawButton`, `drawBindIndicator`, `getAccordionOffset`, `getDefaultDockOffset`, `detectDockSide`, `drawBindingHints`, `handleBindingFlip`, `setBindingState`, `handlePanelPhysicsAndBinding`, `updatePanelAccordionAnimation`, `syncPanelPositionWithButton`, `processAndDrawPanel` |
| `hooker/war3hook_overlay_hud.cpp` | 324 | 9 | AI hosting badges, camp labels, custom notifications & Game Ping HUD: `hookUiFreeTexturesIfRequested`, `drawAiHostingBadge`, `drawAiBadgeAt`, `drawAiCampLabel`, `s_noticeWrapW` + `dropTextTexturesFor` + `dropNoticeTextures` + `wrapTextToWidth` (all static), `renderCustomNotifications`, `drawGamePingHud` |
| `hooker/war3hook_overlay_panels.cpp` | 1,011 | 9 | Settings button/panel, launching/loading progress panels, shared-memory sync & test draw: `drawSettingsButton`, `#ifdef ENABLED_TEST_DRAW` (`drawTestPanel`, `drawTestButton`, `detectAndLogD3DStateChanges`), `syncToSharedMemory`, `syncPanelKeys`, `drawSettingsPanel`, `drawLaunchingProgressPanel`, `drawLoadingProgressPanel` |

### Header & Static-Helper Notes
- Cross-unit declarations already live in `hooker/war3hook.h` and `hooker/war3hook_internal_runtime.h` (included via `war3hook_internal.h`).
- `s_noticeWrapW` and `wrapTextToWidth` (defined in `war3hook_overlay_hud.cpp` and also called by `processAndDrawText` in `war3hook_overlay_widgets.cpp`) were promoted from `static` to external linkage and declared in `hooker/war3hook_internal_runtime.h` (3 lines added).
- All remaining file-local `static` helpers (`dropTextTexturesFor`, `dropNoticeTextures` in `war3hook_overlay_hud.cpp`; `uiHasCjk`, `drawComboText` in `war3hook_overlay_widgets.cpp`) remain strictly local to their single consuming translation unit.

### Verification Output (`tools/verify_overlay_split.py`)
```text
Before functions: 166
After  functions: 166
  war3hook_overlay.cpp: 102 functions (100% byte-identical)
  war3hook_overlay_hud.cpp: 9 functions (100% byte-identical)
  war3hook_overlay_panels.cpp: 9 functions (100% byte-identical)
  war3hook_overlay_physics.cpp: 19 functions (100% byte-identical)
  war3hook_overlay_widgets.cpp: 27 functions (100% byte-identical)
Promoted: wrapTextToWidth (war3hook_overlay_hud.cpp, body 100% byte-identical)
Combined function-set SHA256: faad2c36232886eb2d21e5fcd3b709204e556a3a4bce662fb578eafbff00eaae
RESULT: PASS (100% byte-identical function bodies & exact function set)
```

---

## 2. D2 — Overlay Signature Audit (`applyRigidPhysics` & `resolveAxisPush`)

**Already resolved in baseline `cc174ad` (by commit `56890f7`)**:
- `git show 56890f7 -- hooker/war3hook.h` confirms both stale declarations (`void resolveAxisPush(..., float limit);` and `void applyRigidPhysics(..., bool isBound, float dx, float dy);`) were already removed from `hooker/war3hook.h`.
- Only the authoritative, definition-matching declarations remain in `hooker/war3hook_internal_runtime.h`:
  - L161: `void resolveAxisPush(float &ax, float aw, float &bx, float bw, float dx, float minB, float maxB);` (7 params)
  - L162: `void applyRigidPhysics(HWND hwnd, float& ax, float& ay, float aw, float ah, float& bx, float& by, float bw, float bh, bool isBound, float dx, float dy, bool aIsButton);` (13 params)
- Therefore, no `d2-overlay-signature-fix.diff` is needed (re-adding duplicates to `war3hook.h` would regress Batch 5c G4's deduplication).

---

## 3. 未合并项 & Affected Files

### 未合并项
- `installInlineHookEx` (`war3hook.h` vs `war3hook_engine.cpp`): explicitly out of scope (belongs to `war3hook_engine.cpp`).
- `war3hook_overlay.cpp` remaining core (3,528 lines): contains the D3D/OGL shim, low-level quad/text rasterizers, texture loaders, and `#ifdef GET_*_LIST` asset scanners; kept together in `war3hook_overlay.cpp` to avoid over-fragmenting tightly coupled D3D/OGL global state.

### Affected Files
- Modified: `CMakeLists.txt`, `hooker/war3hook_internal_runtime.h`, `hooker/war3hook_overlay.cpp`
- Added: `hooker/war3hook_overlay_widgets.cpp`, `hooker/war3hook_overlay_physics.cpp`, `hooker/war3hook_overlay_hud.cpp`, `hooker/war3hook_overlay_panels.cpp`
- Untouched: `hooker/war3hook_ui.cpp`, `hooker/war3hook_engine.cpp`, `hooker/war3hook_offsets.cpp`, `loader/*`, `hooker/war3hook_ai*`, `War3Bot/*`.
