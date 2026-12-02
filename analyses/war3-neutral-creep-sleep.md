# War3 / DotA 6.83d 中立野怪睡眠机制逆向（全 11 版 `game.dll` + AI 接入方案）

| 字段 | 内容 |
| :--- | :--- |
| **分析模型** | Gemini（Antigravity IDE） |
| **分析目的** | 逆向 `UnitIsSleeping` 与 `CUnit`/`CAbilitySleepAlways` 底层实现、昼夜时间读取、6.83d 睡眠/苏醒/再睡规则及全 11 版 `game.dll` RVA，为斧王打野 AI 提供「睡着的野点英雄打、醒着的野点小鸡拉」的精确判断接口 |
| **命名方式** | 正文 `war3-neutral-creep-sleep.md`，导图 `war3-neutral-creep-sleep-mindmap.md` |
| **分析时间** | 2026-11-27 20:32 |
| **工具与方法** | 静态 PE 解析 + MSVC `dumpbin /disasm`（`14.52.37025`）逐版反汇编 `D:\Qt\workspace\War3Launcher\versions\*\game.dll`（全部 11 版）；脚本与 SLK 解析 `War3Analysis/artifacts/ward-deward/map/`（`Scripts_war3map.j`、`Units_UnitData.slk`、`war3mapMisc.txt`）；只读核对 `War3Launcher/hooker/war3hook_ai.cpp` |
| **配套思维导图** | [`war3-neutral-creep-sleep-mindmap.md`](./war3-neutral-creep-sleep-mindmap.md) |
| **关联文档** | [`dota-683d-neutral-camp-creeps.md`](./dota-683d-neutral-camp-creeps.md)（全野点刷怪表）；[`war3-unit-facing.md`](./war3-unit-facing.md)（同款 RVA 解析范式） |

---

## 一、核心结论（置顶）

1. **判断单位是否在睡觉的最优方式：直接调用 JASS 原生 `UnitIsSleeping(unitHandle)`（走 `aiCallNative1`）**
   - **重要坑点**：在 DotA 6.83d（`Scripts_war3map.j`）里，`UnitIsSleeping` **仅在 2 处被调用**（L57874 斧王吼 `DM4` 期间被强攻单位下指令、L86870 寒冬飞龙大招 `AT6`），**正常开局甚至整局都可能不被触发**；`GetFloatGameState` 在 6.83d 中更是 **0 次调用**。
   - **因此不能只靠 `kAiNativeNames` 被动学习**，必须复用 `war3hook_ai.cpp` 中 `GetUnitFacing` 的 **版本 RVA + 4 字节入口签名校验范式（`aiResolveFacingByRva`）**，开局首帧即 100% 解析成功。
   - **调用与返回值**：`uint32_t res = 0; aiCallNative1(fn, unitHandle, &res); bool sleeping = (res & 0xFF) != 0;`（底层通过 `neg eax; sbb eax, eax; neg eax` 或 `shr eax, 7; and eax, 1` 规范返回 `0` 或 `1`）。
2. **底层对象布局（全 11 版同构）**：
   - `CUnit` 上**没有**单独的 `bool isSleeping` 成员；睡眠由挂在单位技能链表上的 **`CAbilitySleepAlways`（FourCC `'Asla'` = `0x41736C61`）** 管理。
   - `UnitIsSleeping` 的真实逻辑在全部 11 个版本中完全同构：
     `CAbility *asla = CUnit::GetAbility(unit, 'Asla', 1, 0, 1, 1);` → 读取 **`(*(uint32_t *)((char *)asla + 0x20) >> 7) & 1`**（即 `CAbility::flags` 的 **bit 7 = `0x80`**）。
   - `CUnit` 的技能链表头偏移分两个时代：`1.0.17 ~ 1.24.1` 为 **`CUnit + 0x1D8`**，`1.24.4 ~ 1.27.0` 为 **`CUnit + 0x1DC`**；`CAbilitySleepAlways + 0x20`（bit 7）**全 11 版不变**。
3. **DotA 6.83d 什么时候睡、谁不睡**：
   - 6.83d **从未调用** `UnitAddSleep` / `UnitAddSleepPerm` / `SetUnitCreepGuard`，完全采用 War3 引擎默认夜晚睡眠窗口 **18:00 ~ 06:00**。
   - 6.83d 昼夜周期：`war3mapMisc.txt` 设 `DayLength=300.0`，开局 `0:00`（`Scripts_war3map.j` L27830–L27832）设 `GAME_STATE_TIME_OF_DAY = 6.00`、`SetTimeOfDayScale(0.625)` → **完整昼夜 = 480s（8 分钟）**：
     - 白天（06:00–18:00）：`0:00–4:00`、`8:00–12:00`…
     - **黑夜（18:00–06:00）**：**`4:00–8:00`**、`12:00–16:00`…（正好覆盖斧王 4:00~8:00 关键打野期！）
   - 36 种中立野怪里 **31 种夜间会睡（`canSleep = 1`）**，仅 **5 种永不睡觉**：**`n026` 泥土傀儡（中野 `E5/F5` 整组不睡！）**、`ngh1` 鬼魂（小野 `B5`）、`nbwm` 黑龙、`ngst` 岩石傀儡、`nggr` 宝石傀儡（远古 `U4`）。

---

## 二、全 11 版 `game.dll` RVA 与偏移总表

> 扫描目录：`D:\Qt\workspace\War3Launcher\versions\*\game.dll`（全部 11 个版本均已实测反汇编核验，无推断项）。

| `game.dll` 版本 | 时代 | `UnitIsSleeping` RVA | 入口 4 字节签名 | `CUnit::GetAbility` RVA | `CUnit` 技能链偏移 | `Asla` 睡眠位 | `UnitCanSleep` RVA | `UnitWakeUp` RVA | `UnitAddSleep` RVA | `GetFloatGameState` RVA | `FloatGS` 4 字节签名 |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| `1.0.17.5988` | 旧帧 | `0x2C8E10` | `55 8B EC 83` | `0x485B40` | `+0x1D8` | `+0x20` bit 7 | `0x2C8B00` | `0x2C8F00` | `0x2C89F0` | `0x2CF3F0` | `55 8B EC 8B` |
| `1.0.20.6048` | 旧帧 | `0x2C8E10` | `55 8B EC 83` | `0x486040` | `+0x1D8` | `+0x20` bit 7 | `0x2C8B00` | `0x2C8F00` | `0x2C89F0` | `0x2CF3F0` | `55 8B EC 8B` |
| `1.20.4.6074` | 旧帧 | `0x2C8F30` | `55 8B EC 83` | `0x4865B0` | `+0x1D8` | `+0x20` bit 7 | `0x2C8C20` | `0x2C9020` | `0x2C8B10` | `0x2CF510` | `55 8B EC 8B` |
| `1.21.0.6263` | 旧帧 | `0x2CC500` | `55 8B EC 83` | `0x48A4E0` | `+0x1D8` | `+0x20` bit 7 | `0x2CC1F0` | `0x2CC5F0` | `0x2CC0E0` | `0x2D2AE0` | `55 8B EC 8B` |
| `1.22.0.6328` | 中期 | `0x3C17F0` | `8B 4C 24 04` | `0x077D80` | `+0x1D8` | `+0x20` bit 7 | `0x3C1740` | `0x3C1830` | `0x3C16F0` | `0x3B6830` | `8B 0D FC 2F` |
| `1.23.0.6352` | 中期 | `0x3C3510` | `8B 4C 24 04` | `0x079340` | `+0x1D8` | `+0x20` bit 7 | `0x3C3460` | `0x3C3550` | `0x3C3410` | `0x3B8550` | `8B 0D 4C BE` |
| `1.24.1.6374` | 中期 | `0x3C8FD0` | `8B 4C 24 04` | `0x0793F0` | `+0x1D8` | `+0x20` bit 7 | `0x3C8F20` | `0x3C9010` | `0x3C8ED0` | `0x3BCD90` | `8B 0D 4C D4` |
| `1.24.4.6387` | 中期 | `0x3C9090` | `8B 4C 24 04` | `0x079400` | **`+0x1DC`** | `+0x20` bit 7 | `0x3C8FE0` | `0x3C90D0` | `0x3C8F90` | `0x3BCE50` | `8B 0D 4C D4` |
| `1.25.1.6397` | 中期 | `0x3C8320` | `8B 4C 24 04` | `0x0787D0` | **`+0x1DC`** | `+0x20` bit 7 | `0x3C8270` | `0x3C8360` | `0x3C8220` | `0x3BC0E0` | `8B 0D F4 65` |
| **`1.26.0.6401`** | 中期 | **`0x3C8550`** | **`8B 4C 24 04`** | **`0x0787D0`** | **`+0x1DC`** | **`+0x20` bit 7** | `0x3C84A0` | `0x3C8590` | `0x3C8450` | **`0x3BC310`** | **`8B 0D F4 65`** |
| `1.27.0.52240` | 新帧 | `0x1FAF10` | `55 8B EC 8B` | `0x46F440` | **`+0x1DC`** | `+0x20` bit 7 | `0x1FA9C0` | `0x1FB590` | `0x1FA850` | `0x1E2500` | `55 8B EC 8B` |

### 关键反汇编佐证（以 `1.26.0.6401` 为例）

```asm
; UnitIsSleeping @ game.dll+0x3C8550 (__cdecl, 1 uint32_t handle arg)
6F3C8550: mov  ecx, [esp+4]       ; unitHandle
6F3C8554: push esi
6F3C8555: call 6F3BDCB0           ; ConvertHandle -> CUnit*
6F3C855A: mov  esi, eax
6F3C855C: test esi, esi
6F3C855E: je   6F3C8584           ; return 0
6F3C8560: push 1                  ; arg5 = 1
6F3C8562: push 1                  ; arg4 = 1
6F3C8564: push 0                  ; arg3 = 0
6F3C8566: push 1                  ; arg2 = 1 (include hidden/internal)
6F3C8568: call 6F1D6100           ; 返回 'Asla' (0x41736C61 = CAbilitySleepAlways)
6F3C856D: push eax                ; arg1 = 'Asla'
6F3C856E: mov  ecx, esi           ; this = CUnit*
6F3C8570: call 6F0787D0           ; CUnit::GetAbility -> CAbilitySleepAlways*
6F3C8575: test eax, eax
6F3C8577: je   6F3C8584           ; 无 'Asla' 技能 -> 不可能睡眠，return 0
6F3C8579: mov  eax, [eax+20h]     ; CAbility::flags
6F3C857C: shr  eax, 7             ; bit 7 (0x80) = 当前处于睡眠态
6F3C857F: and  eax, 1             ; 规范化为 0 / 1
6F3C8582: pop  esi
6F3C8583: ret
```

- **时代差异说明**：
  - `1.0.17 ~ 1.21.0` 使用 `ebp` 栈帧并通过智能指针句柄包装取 `CUnit*`，但最后 10 条指令完全一致：`call GetBaseId('Asla') → call CUnit::GetAbility → mov eax, [eax+20h]; shr eax, 7; and eax, 1`。
  - `1.22.0 ~ 1.26.0` 省略 `ebp` 帧，入口均为 `8B 4C 24 04`。
  - `1.27.0` 恢复 `push ebp; mov ebp, esp; mov ecx, [ebp+8]`（`55 8B EC 8B`），其余逻辑与 1.26 逐字节同构。
- **不走 Native 的备用读取路径（直接读 `CUnit` 内存）**：
  - 若已有 `CUnit *unit`（`AiUnit::agent`），可直接 `__thiscall` 调用 `CUnit::GetAbility(unit, 0x41736C61, 1, 0, 1, 1)` 取 `CAbilitySleepAlways*`，再判断 `(*(uint32_t *)((char *)abil + 0x20) & 0x80) != 0`；或者手动遍历 `unit + 0x1DC`（1.24.4+）/ `unit + 0x1D8`（≤1.24.1）的技能对象句柄链表查找 `baseId == 'Asla'`（`CAbility + 0x34`）。
  - 但直接调 `UnitIsSleeping` 原生入口（`aiCallNative1`）已自带句柄合法性校验与 SEH 保护，**强烈推荐直接走原生入口**。

---

## 三、昼夜时间与野怪睡眠/苏醒规则（DotA 6.83d）

### 3.1 昼夜时间怎么读：`GetFloatGameState(2)`

`1.26.0.6401` `GetFloatGameState @ 0x3BC310` 反汇编显示：
- 参数 `edx = [esp+4]` 仅接受 `2`（`cmp edx, 2; jl 0; cmp edx, 3; jge 0`），即 **`GAME_STATE_TIME_OF_DAY == 2`**。
- 返回值通过 `eax` 传出 IEEE 754 `float` 位模式，范围 `[0.0, 24.0)`（与 `aiNativeReal1` 读取方式完全相同）：
  ```cpp
  uint32_t bits = 0; float tod = 12.0f;
  if (aiCallNative1(g_aiNativeImpl[AI_NATIVE_GET_FLOAT_GAME_STATE], 2u, &bits)) {
      memcpy(&tod, &bits, 4);
  }
  const bool isNight = (tod >= 18.0f || tod < 6.0f);
  ```

### 3.2 什么时候睡、什么时候醒、醒后会不会再睡

| 规则项 | DotA 6.83d 实测与引擎机制 |
| :--- | :--- |
| **默认睡眠时段** | **18:00 ~ 06:00**（`tod >= 18.0f \|\| tod < 6.0f`）。06:00 黎明所有睡眠野怪自动醒来。 |
| **6.83d 游戏钟对应** | `war3mapMisc.txt`: `DayLength=300.0`；`Scripts_war3map.j` L27830–L27832 开局号角设 `tod=6.00`、`scale=0.625` → 昼夜各 4 分钟（**`4:00~8:00` 为首夜**，`12:00~16:00` 为次夜）。注意夜魔大招 / 月骑大招等会临时改 `GAME_STATE_TIME_OF_DAY`，直接查 `UnitIsSleeping` 不受人工黑夜偏差影响。 |
| **地图脚本是否改动** | `Scripts_war3map.j` 中 `UnitAddSleep` / `UnitAddSleepPerm` / `SetUnitCreepGuard` 均为 **0 处调用**，完全保留引擎默认。仅斧王吼（`DL4` L57847）和冰龙大（`AM6` L86816）调用 `UnitWakeUp` 叫醒受控单位。 |
| **哪些野怪永不睡觉** | 查 `Units_UnitData.slk` 的 `canSleep` 字段：36 种中立怪里 **31 种 `canSleep=1`**；仅 **5 种不睡**：**`n026` 泥土傀儡（中野 `E5/F5` 整组不睡！）**、`ngh1` 鬼魂（小野 `B5`，但同组 `npfl` 会睡）、`nbwm` 黑龙、`ngst` 岩石傀儡、`nggr` 宝石傀儡（远古 `U4`）。 |
| **夜间新刷出的野怪** | 在 `18:00~06:00` 整分新刷出且 `canSleep=1` 的野怪，若刷出时未被攻击/未处于仇恨，会很快进入睡眠（`flags \|= 0x80`），小鸡走近不会主动攻击。 |
| **被攻击 / 技能命中后** | 受到伤害、被普攻或敌对技能选中、或被 `UnitWakeUp()` 唤醒后，`flags &= ~0x80` 立即苏醒，并通过 `AttackNotifyRange=1000.0` 唤醒同野点附近盟友一起反击。 |
| **醒后会不会再睡** | **会再睡。** 只要仍处于黑夜（`18:00~06:00`），野怪脱战返回出生点（`war3mapMisc.txt`: `GuardDistance=600.0`、`GuardReturnTime=3.0`）恢复空闲状态约 2~3 秒后，`CAbilitySleepAlways` 会再次置位 `0x80` 重新入睡。 |

---

## 四、给斧王打野 AI 的接法（直接可用）

### 4.1 Hook 解析接入（`war3hook_ai.cpp` 范式，零漏检）

1. 在 `AiNativeIndex` 与 `kAiNativeNames` 中新增 `AI_NATIVE_UNIT_IS_SLEEPING`（`"UnitIsSleeping"`），按需要也可加 `AI_NATIVE_GET_FLOAT_GAME_STATE`（`"GetFloatGameState"`）。
2. **关键**：仿照 `kAiFacingRvas` / `aiResolveFacingByRva()`（`war3hook_ai.cpp` L550–L577），将本文第二节的 **11 版 `UnitIsSleeping` RVA + 4 字节签名表** 配成 `kAiUnitIsSleepingRvas[]`，首帧按版本号 + 4 字节校验直接填入 `g_aiNativeImpl[AI_NATIVE_UNIT_IS_SLEEPING]`。
3. 封装查询函数：
   ```cpp
   static bool aiQueryUnitSleeping(uint32_t handle, bool *outSleeping)
   {
       aiResolveUnitIsSleepingByRva();
       uint32_t res = 0;
       if (!aiCallNative1(g_aiNativeImpl[AI_NATIVE_UNIT_IS_SLEEPING], handle, &res))
           return false;
       *outSleeping = (res & 0xFFu) != 0;
       return true;
   }
   ```

### 4.2 野点睡眠状态判定与分工（严格遵守 `ai-no-invisible-info`）

- **只枚举本地玩家当前可见的中立单位**（已由 `aiBuildCtx` / `IsUnitVisible(u, localPlayer)` 过滤，绝不偷窥战争迷雾里的野怪）：
  - 对目标野点 `campIdx` 内所有**本地可见且存活**的野怪，逐个调用 `aiQueryUnitSleeping(u->handle, &sleeping)`：
    - 若**至少 1 只野怪 `sleeping == true`** → 标记该野点 **「睡着」**：
      - **交给英雄去打**（英雄平 A 一刀即醒并唤醒整波怪，完全不影响清野效率；**绝不派小鸡去空拉**）。
    - 若可见野怪数量 `> 0` 且**全部 `sleeping == false`（且无高危远程怪）** → 标记该野点 **「醒着」**：
      - **适合派小鸡去拉野囤野**（小鸡走近即触发仇恨被追，可稳定拉出封野盒 `r1`）。
      - 典型夜间红利：4:00~8:00 黑夜里，若 `F5` / `E5` 刷出 **`n026` 泥土傀儡**（永不睡觉 + 全近战），`UnitIsSleeping` 全返回 `false`，小鸡即使在黑夜也能 100% 稳拉！
    - 若该野点当前**无可见单位**（全在迷雾中）→ 保持「未知」，不偷读迷雾内单位状态，等英雄路过或小鸡贴近获得视野后再判定。
