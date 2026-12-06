# 输入 `-lock off` / `-lock on` 时相机视距未保持当前设定值的根因与修复

- **分析时间**：2026-12-05
- **涉及模块**：`War3Launcher/hooker/war3hook_ai.cpp`、`war3hook_jass.cpp`、`war3hook_game.cpp`
- **适用版本**：Warcraft III 1.26.0.6401（其余版本同理）
- **状态**：已定位根因、已修复并实测验证通过

---

## 一、现象

玩家在设置面板设定了自定义相机视距（例如 `3573`）并开启镜头锁定（`lockHeroCamera`）后，在游戏内输入 `-lock off`（或左击小地图临时解锁），相机视距会立刻跳回游戏默认值（`1650`）；随后再次输入 `-lock on` 时，视距仍停留在默认 `1650`，未保持之前设定的视距。

---

## 二、根因分析（`game.dll` 反汇编 + `hooker` 代码核对）

### 2.1 `ResetToGameCamera` 会一并复位视距、角度与滚轮档位

反汇编 `game.dll`（1.26.0.6401）：

1. `ResetToGameCamera`（RVA `0x3B46B0` → `0x6F306D80`）：
   - 调用 `0x6F303350(0, 0.0f, 0.0f, 0, 0)` 解绑目标控制器；
   - 将滚轮档位索引 `[esi+0x20]`、`[esi+0x24]` 清零；
   - 调用 `0x6F306B80` → `SetCameraField`（`0x6F305A60`，`field = 0` 即 `TARGET_DISTANCE`），通过 `0x6F477350` → `0x6F4A92B0` 将相机视距属性对象 `+0x78` 写回默认滚轮档位值（1.26 为 `1650`），同时重置俯仰角、旋转角等字段。
2. 对比 `SetCameraPosition`（RVA `0x3B45D0` → `0x6F306E40`）：
   - 开头同样直接调用 `0x6F303350(0, 0.0f, 0.0f, 0, 0)` 解绑目标控制器；
   - **不会调用 `0x6F306B80`**，因此完全不触碰相机视距、俯仰角和滚轮档位。

### 2.2 `callGameResetToGameCamera()` 的视距保持逻辑判错了字段

在相机视距属性对象 `pOrealNips`（`CameraPropertyGetter` 序列号 `0x438`，[war3hook_jass.cpp](file:///D:/Qt/workspace/War3Launcher/hooker/war3hook_jass.cpp#L155-L161)）中：

| 偏移 | 全局指针 | 实际含义（`0x6F4A92B0` 证实） |
|---|---|---|
| `+0x70` | `g_pCameraDistanceTarget` | 插值目标值；未滚轮或滑条刚设定后常为 `0.0f` 或旧值 `1650.0f` |
| `+0x78` | `g_pCameraDistanceSource` | **当前实际生效的相机视距**（如 `3573.4f`） |
| `+0x80` | `g_pCameraDistanceMin` | 最小视距下限 |
| `+0x84` | `g_pCameraDistanceMax` | 最大视距上限 |

`applyCameraDistanceToPropertyObjectUnlocked()`（[war3hook_game.cpp](file:///D:/Qt/workspace/War3Launcher/hooker/war3hook_game.cpp#L437-L441)）在应用自定义视距时只写 `*pSource = custom`（仅当 `*pTarget > custom` 时才改 `pTarget`），因此 `+0x70` 往往仍为 `0` 或 `1650`。

而旧版 `callGameResetToGameCamera()`（`war3hook_jass.cpp`）写成：

```cpp
keepTarget = *g_pCameraDistanceTarget;   // 常为 0 或 1650
keepSource = *g_pCameraDistanceSource;   // 实际视距 3573
keep = keepTarget > 100.0f && keepTarget < 10000.0f;
```

导致两个后果：
1. 当 `*g_pCameraDistanceTarget`（`+0x70`）为 `0` 时，`keep` 直接为 `false`，**重置后的视距恢复代码根本未执行**；
2. 即使 `+0x70` 非零（如 `1650`），写回的也是旧值而非当前生效视距 `+0x78`。

### 2.3 为何 `-lock on` 后视距也不恢复

`-lock on`（`aiSetCameraLockState(true)`）只调用 `SetCameraPosition(hx, hy)` + `SetCameraTargetController(unit)`，本身不修改视距。一旦此前经由 `-lock off` 或小地图左击临时解锁触发了 `ResetToGameCamera` 把视距重置成 `1650`，后续再 `-lock on` 仍停留在被重置后的 `1650`。

---

## 三、修复方案

1. **解除镜头锁定不再调用 `ResetToGameCamera`**（[war3hook_ai.cpp](file:///D:/Qt/workspace/War3Launcher/hooker/war3hook_ai.cpp#L3719-L3785)）：
   - 新增 `aiUnlockCameraKeepDistance()`：先通过 `callGameCameraTargetPosition(&cx, &cy)` 读取当前镜头目标点，再调用 `callGameCameraPositionSetterEx(cx, cy, true)` 仅解绑目标控制器（画面不动、视距/角度/滚轮档位完全保留）；仅当读取失败时才回退 `callGameResetToGameCamera()`。
   - `aiSetCameraLockState(false, ...)`（`-lock off`）和 `aiTempUnlockCameraLock(...)`（左击小地图临时解锁）统一改用 `aiUnlockCameraKeepDistance()`（与选目标暂停锁定 `aiPauseCameraLockForTargeting()` 保持一致）。

2. **修正 `callGameResetToGameCamera()` 的兜底视距保存逻辑**（[war3hook_jass.cpp](file:///D:/Qt/workspace/War3Launcher/hooker/war3hook_jass.cpp#L4443-L4477)）：
   - 改为读取并校验 `+0x78`（`*g_pCameraDistanceSource`），重置后通过 `writeGameFloatValue()` 安全写回 `g_pCameraDistanceSource`（并在 `*g_pCameraDistanceTarget > keepSource` 时同步夹紧 `g_pCameraDistanceTarget`）。

---

## 四、验证结果

重新编译并部署 `hook.dll` 后，进局实测手动输入 `-lock off` / `-lock on`，相机仅解除/恢复跟随英雄，当前设定的相机视距保持不变。
