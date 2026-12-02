# DotA 6.83d 小鸡拉野镜头锁定设计（英雄 ↔ 小鸡）

- **分析模型**：Auto（Composer）
- **分析目的**：按 `tasks/grok-courier-camera-lock-design.md` 调研 `SetCameraTargetController` 对非英雄单位的适用性，并给出 `-lock courier/hero` + `-cpull` 自动切换的最小合入方案
- **命名方式**：`dota-683d-courier-camera-lock-design`
- **分析时间**：2026-11-30
- **红线**：本文为只读调研 + 设计片段；**未改** `hooker/`，未启停游戏进程。合入由 Gemini 在测试间隙完成。
- **关联**：现有原生/RVA 见 `camera_lock_target_controller.md`；选目标兼容见 `war3-camera-lock-targeting-verify.md`

---

## 结论（置顶）

1. **小鸡可以锁定**：`SetCameraTargetController` 的 JASS 签名是 `(Hunit;RRB)V`，参数是任意单位句柄，**没有英雄限定**。现有封装 `callGameCameraTargetController(uint32_t unitHandle)` 同样只校验句柄非 0，无单位类型过滤。
2. **现状硬编码英雄**：`aiSetCameraLockState` / `aiTickCameraLock` 一律取 `aiLocalHeroHandle()`，变量名 `g_aiCameraLockHero` 实际是「当前绑定的单位句柄」，可复用存小鸡。
3. **推荐改动面很小**：增加锁定目标种类（Hero / Courier）+ 统一「解析当前应跟随句柄」函数；`-lock` 解析扩展 `hero|courier`；`-cpull` 状态机在「锁定开着且非临时解锁」时按 step 切换目标。**不改** `preLockState` / 左击小地图临时解锁语义。

---

## 1. 原生能力验证

| 项 | 证据 |
|---|---|
| 原生签名 | `war3hook_internal.h`：`GameCameraTargetControllerFunc(unitHandle, float* xoff, float* yoff, inheritOrientation)`；分析文档写明 JASS `(Hunit;RRB)V` |
| 封装 | `war3hook_jass.cpp` `callGameCameraTargetController`：仅 `unitHandle==0` / 未就绪则 false；**不读单位类型** |
| 当前调用点 | `war3hook_ai.cpp` `aiSetCameraLockState` L3691–3698、`aiTickCameraLock` L3871–3891：**写死** `aiLocalHeroHandle()` |
| 小鸡句柄来源 | 已有 `aiLaneFindCourier(hero)`（`war3hook_ai_lane.inl`）：本方存活信使；`-cpull` 存在 `g_aiCPull.courier` |

**实机风险（合入后需 1 局验证，不阻塞设计）**：

- 地面小鸡死亡后句柄失效 → 必须立刻回退英雄（见 §3）。
- 飞天小鸡 / 进商店等短暂不可见时引擎仍通常能跟随坐标；若偏差持续 >128，现有 `farOff` 拉回逻辑同样适用。
- `inheritOrientation=false`（现实现固定 0）对小鸡与英雄一致，无需改。

```mermaid
flowchart TD
  A["-lock on / hero / courier"] --> B["aiCameraLockResolveUnit()"]
  B -->|Hero| C["aiLocalHeroHandle()"]
  B -->|Courier| D["g_aiCPull.courier 或 aiLaneFindCourier"]
  C --> E["SetCameraPosition + SetCameraTargetController(unit)"]
  D --> E
  F["aiTickCameraLock"] --> B
  G["左击小地图"] --> H["g_aiCameraLock=false 保留 preferred"]
  H -.->|"不抢回"| F
  I["右击恢复"] --> A
```

---

## 2. 锁定目标抽象

### 2.1 状态

```cpp
// war3hook_ai.cpp（镜头状态区，约 L3024 旁）
enum AiCameraLockTarget : int {
    AiCamLock_Hero = 0,
    AiCamLock_Courier = 1,
};
static AiCameraLockTarget g_aiCameraLockTarget = AiCamLock_Hero;
// g_aiCameraLockHero 语义升级为「当前已绑定的单位句柄」（英雄或小鸡），可保留变量名以免大范围改名，
// 或改名为 g_aiCameraLockUnit（推荐，日志更清晰）。下文用 g_aiCameraLockUnit。
```

**不变**：

| 变量 | 含义 |
|---|---|
| `g_aiCameraLock` | 当前 tick 是否在跟随 |
| `g_aiCameraLockPreferred` | preLockState；左击小地图临时 off 时仍为 on |
| `SharedData::lockHeroCamera` | Launcher「锁定英雄的镜头」开关；**仍表示「偏好锁定开/关」**，不区分目标种类（种类是局内状态） |

### 2.2 解析跟随单位（核心）

```cpp
static uint32_t aiCameraLockResolveUnit(AiCameraLockTarget want, bool *outAlive)
{
    if (outAlive) *outAlive = false;
    if (want == AiCamLock_Courier) {
        uint32_t c = 0;
        if (g_aiCPull.active && g_aiCPull.courier)
            c = g_aiCPull.courier;
        else {
            const uint32_t hero = aiLocalHeroHandle();
            c = hero ? aiLaneFindCourier(hero) : 0;
        }
        float life = 0.0f;
        if (c && aiQueryLife(c, &life) && life > 0.405f) {
            if (outAlive) *outAlive = true;
            return c;
        }
        return 0;   // 调用方回退英雄
    }
    const uint32_t hero = aiLocalHeroHandle();
    float life = 0.0f;
    if (hero && aiQueryLife(hero, &life) && life > 0.405f) {
        if (outAlive) *outAlive = true;
        return hero;
    }
    return hero;   // 允许「有句柄暂无 life」时仍尝试绑定（与现状一致）
}
```

### 2.3 命令语义

| 命令 | 行为 |
|---|---|
| `-lock on` / `-lock`（切换到开） | `preferred=on`，目标保持当前种类（默认 Hero），绑定 |
| `-lock hero` | 目标=Hero，并 `on`（更新 preferred） |
| `-lock courier` | 目标=Courier；若无存活小鸡 → 屏幕提示并保持/回退 Hero，**不**盲绑失效句柄 |
| `-lock off` | `preferred=off`，`ResetToGameCamera` |
| `-lock state\|status` | 日志/屏幕注明 lock / preferred / **目标=英雄\|小鸡** / 句柄 |

聊天解析（替换现 `aiMatchToken(body,"lock")` 分支，约 L5496）：

```cpp
} else if (aiMatchToken(body, "lock", &arg)) {
    p.cmd = AI_UNIT_CMD_CAMERA_LOCK;
    p.p1 = 1.0f;   // 用户输入：可持久化开关
    while (*arg == ' ' || *arg == '\t') ++arg;
    if (_strnicmp(arg, "courier", 7) == 0) { p.target = 1; p.p2 = 2.0f; }      // on + Courier
    else if (_strnicmp(arg, "hero", 4) == 0) { p.target = 1; p.p2 = 1.0f; }     // on + Hero
    else if (_strnicmp(arg, "on", 2) == 0 || arg[0] == '1') { p.target = 1; p.p2 = 0.0f; } // on，种类不变
    else if (_strnicmp(arg, "off", 3) == 0 || arg[0] == '0') { p.target = 0; p.p2 = 0.0f; }
    else if (_strnicmp(arg, "state", 5) == 0 || _strnicmp(arg, "status", 6) == 0 ||
             _strnicmp(arg, "info", 4) == 0 || arg[0] == '?') { p.target = 3; }
    else p.target = 2;   // 切换 preferred；种类不变
}
```

`AI_UNIT_CMD_CAMERA_LOCK` 处理里：`p.p2==1` → Hero，`p.p2==2` → Courier（先 `aiCameraLockResolveUnit`，失败则 `aiMarkSay` 提示并强制 Hero）。

bnetd：`/lock` 已代理；**无需新命令名**（参数跟在后面原样转发即可）。若代理只截第一词，确认现有 `_handle_lock_bot_command` 透传全文。

### 2.4 `aiSetCameraLockState` / `aiTickCameraLock` 改法

把所有 `hero = aiLocalHeroHandle()` 跟随路径改为：

```cpp
static void aiSetCameraLockState(bool want, bool updatePreferred, const wchar_t *reason)
{
    // … preferred / flags 同现逻辑 …
    if (!want) {
        callGameResetToGameCamera();
        g_aiCameraLockUnit = 0;
        // 日志：关闭（reason, preLockState）——不要再写死「镜头锁定英雄」
        return;
    }
    bool alive = false;
    uint32_t unit = aiCameraLockResolveUnit(g_aiCameraLockTarget, &alive);
    const wchar_t *kind = (g_aiCameraLockTarget == AiCamLock_Courier) ? L"小鸡" : L"英雄";
    if (g_aiCameraLockTarget == AiCamLock_Courier && !unit) {
        g_aiCameraLockTarget = AiCamLock_Hero;
        unit = aiCameraLockResolveUnit(AiCamLock_Hero, &alive);
        kind = L"英雄";
        // 可选：aiMarkSay 提示「无小鸡，已回退锁定英雄」
    }
    float ux = 0, uy = 0;
    const bool hasPos = unit && aiQueryPosition(unit, &ux, &uy);
    if (hasPos) callGameCameraPositionSetterEx(ux, uy, true);
    const bool ok = unit && callGameCameraTargetController(unit);
    if (ok) g_aiCameraLockUnit = unit;
    WriteAsyncLogTo(aiLogPath(),
        L"🎥 [镜头锁定] 锁定%ls: 开启（%ls；句柄 0x%08X, %ls, preLockState=%ls, 单位(%.0f,%.0f)）",
        kind, reason ? reason : L"-lock on", unit,
        ok ? L"SetCameraTargetController 成功" : L"等待单位/对局就绪",
        g_aiCameraLockPreferred ? L"on" : L"off", ux, uy);
}

static void aiTickCameraLock(ULONGLONG now, bool aiTesting)
{
    // … sync / test / targeting / click-hold 同现逻辑；临时解锁时 g_aiCameraLock==false 直接 return …
    if (!g_aiCameraLock) return;
    bool alive = false;
    uint32_t unit = aiCameraLockResolveUnit(g_aiCameraLockTarget, &alive);
    if (g_aiCameraLockTarget == AiCamLock_Courier && (!unit || !alive)) {
        // 小鸡死/失效：立刻回退，避免卡死
        g_aiCameraLockTarget = AiCamLock_Hero;
        unit = aiCameraLockResolveUnit(AiCamLock_Hero, &alive);
        WriteAsyncLogTo(aiLogPath(), L"🎥 [镜头锁定] 小鸡句柄失效 → 回退锁定英雄");
    }
    if (!unit || !aiQueryPosition(unit, &hx, &hy)) return;
    // 其后 farOff / SetCameraTargetController(unit) 与现逻辑相同，把 hero 换成 unit
    // 5s 日志写明 kind + 单位坐标
}
```

切换目标瞬间：改 `g_aiCameraLockTarget` 后置 `g_aiCameraLockUnit = 0`，下一 tick（或立即调一次 `aiSetCameraLockState(true,false,reason)`）走「换单位」分支：`SetCameraPosition` → `SetCameraTargetController`，与现「换英雄」路径一致，无需新原生。

---

## 3. `-cpull` 联动策略

### 3.1 状态机对照（`war3hook_ai_courier_pull.inl`）

| step | 含义 | 建议锁定目标 |
|---:|---|---|
| 6 | 英雄初次探测多野点 | **英雄** |
| 7 | 英雄探测/清远程当前野点 | **英雄** |
| 0 | 小鸡去等待点 W | **小鸡** |
| 1 | 等出手秒、去起点 P | **小鸡** |
| 2 | 路过/停留 P→E→X | **小鸡** |
| 3 | 远离追兵 | **小鸡** |
| 4 | 验证仇恨 | **小鸡** |
| 5 | 回泉水补血 | **小鸡** |

结束条件：`aiCPullStop`（含 `-cpull off`、轮拉结束、**小鸡死亡** L403–415）→ **英雄**。

### 3.2 挂点（最小侵入）

在 `aiTickCourierPull` 开头（已有 `s.active`、已刷新 `s.courier` 存活之后）加：

```cpp
static void aiCPullSyncCameraLock()
{
    // 仅当「偏好锁定」且「当前正在跟随」时自动切目标。
    // 左击小地图临时解锁：g_aiCameraLock==false → 直接 return，绝不抢回。
    if (!g_aiCameraLockPreferred || !g_aiCameraLock) return;
    if (!g_aiCPull.active) return;

    AiCameraLockTarget want = AiCamLock_Hero;
    const int st = g_aiCPull.step;
    if (st >= 0 && st <= 5) want = AiCamLock_Courier;

    if (want == g_aiCameraLockTarget) {
        // 仍在小鸡步但句柄变了：清绑定迫使 tick 重绑
        if (want == AiCamLock_Courier && g_aiCPull.courier
            && g_aiCPull.courier != g_aiCameraLockUnit)
            g_aiCameraLockUnit = 0;
        return;
    }
    g_aiCameraLockTarget = want;
    g_aiCameraLockUnit = 0;
    aiSetCameraLockState(true, false,
        want == AiCamLock_Courier ? L"cpull→锁定小鸡" : L"cpull→锁定英雄");
}

// aiCPullStop 末尾（active=false 之后）：
static void aiCPullStop(/*…*/)
{
    // …现有停止逻辑…
    if (g_aiCameraLockPreferred && g_aiCameraLock
        && g_aiCameraLockTarget == AiCamLock_Courier) {
        g_aiCameraLockTarget = AiCamLock_Hero;
        g_aiCameraLockUnit = 0;
        aiSetCameraLockState(true, false, L"cpull结束/小鸡死亡→锁定英雄");
    }
}
```

**注意**：`aiSetCameraLockState` / `aiCPullSyncCameraLock` 若分属 `.cpp` 与 `.inl`，`.inl` 已包含在 `war3hook_ai.cpp` 内，可直接调用 static；只需保证 `aiCPullSyncCameraLock` 定义在 `aiSetCameraLockState` 之后，或前置声明。

### 3.3 与临时解锁 / 选目标兼容

| 场景 | 行为 |
|---|---|
| 左击小地图临时解锁 | `g_aiCameraLock=false`，`preferred` 仍 on → **cpull 同步函数不运行切换**；右击恢复时 `aiRestoreCameraLockIfPreferred` → `aiSetCameraLockState(true,false,…)`，按**当前** `g_aiCameraLockTarget` 重绑（若仍在 step0–5 则为小鸡） |
| 选目标 `aiPauseCameraLockForTargeting` | 不解 preferred；暂停期间不跟随；结束后 tick 按当前 target 重绑 |
| 右击小地图移动 400ms hold | 同现逻辑；hold 结束跟回**当前 target 单位**（可能是小鸡） |
| AI 测试临时 lock | 仍走 preferred；默认 Hero，除非 cpull 已把 target 切到 Courier |

---

## 4. 边界与防卡死

1. **小鸡死亡**：现有路径已 `aiCPullStop(L"小鸡死亡")`；在 stop 里切回 Hero（§3.2）。另在 `aiTickCameraLock` 对 Courier 做 `life<=0.405` 双保险。
2. **`-lock courier` 无小鸡**：提示 + 保持 Hero，不调用 `SetCameraTargetController(0)`。
3. **切换平滑**：先 `SetCameraPosition(新单位坐标)` 再 `SetCameraTargetController`（与现开启路径一致）；日志带「英雄/小鸡」。
4. **失效句柄**：禁止长期保留死亡小鸡句柄在 `g_aiCameraLockUnit`；每次 resolve 以 `aiQueryLife` 为准。

---

## 5. 建议合入文件与顺序（给 Gemini）

| 顺序 | 文件 | 改动 |
|---:|---|---|
| 1 | `war3hook_ai.cpp` | 枚举 + resolve + 改造 `aiSetCameraLockState` / `aiTickCameraLock` / `-lock` 解析 / `AI_UNIT_CMD_CAMERA_LOCK` 状态文案 |
| 2 | `war3hook_ai_courier_pull.inl` | `aiCPullSyncCameraLock` 调用 + `aiCPullStop` 回退；touch `war3hook_ai.cpp` 触发重编 |
| 3 | （可选）`command.cpp` | 确认 `/lock courier` 全文转发；一般无需改 |
| 4 | 实机 | `-lock courier` 跟小鸡走；`-cpull tour` 在 step7 跟英雄、step0–5 跟小鸡；左击小地图不被抢回；小鸡死后跟英雄 |

**不要改**：`callGameCameraTargetController` 封装、RVA 表、`ResetToGameCamera`、小地图几何判定。

---

## 6. 日志文案规范

- 开启：`🎥 [镜头锁定] 锁定英雄: 开启（…）` / `锁定小鸡: 开启（…）`
- 跟随心跳：`…跟随中 → 小鸡(x,y) …`（注明种类）
- cpull：`cpull→锁定小鸡` / `cpull→锁定英雄` / `cpull结束/小鸡死亡→锁定英雄`
- 回退：`小鸡句柄失效 → 回退锁定英雄`

---

## 7. 风险与非目标

- **非目标**：改 Launcher UI 增加「锁定小鸡」独立设置项；飞天小鸡专用偏移；多小鸡选择。
- **风险**：若某版引擎对非英雄 `SetCameraTargetController` 表现异常（历史上未见签名限制），tick 的 SEH 已包一层；合入后用 1.26 实机 `-lock courier` 30s 即可验收。
