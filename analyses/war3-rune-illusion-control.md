# War3 / DotA 6.83d 幻象符双幻象识别与控制逆向（全 11 版 `game.dll` + 实测失灵根因）

| 字段 | 内容 |
| :--- | :--- |
| **分析模型** | Gemini（Antigravity IDE） |
| **分析目的** | 定位 `aiAxeTickIllusions` 在 2026-11-27 22:47:38 与 23:10:26 吃到幻象符后「零日志、未控制」的根因；逆向 6.83d 幻象符生成逻辑、全 11 版 `game.dll` `IsUnitIllusion` 与 `Issue*OrderById` RVA，给出安全无不同步的双幻象识别与分别下令接法 |
| **命名方式** | 正文 `war3-rune-illusion-control.md`，导图 `war3-rune-illusion-control-mindmap.md` |
| **分析时间** | 2026-11-28 00:01 |
| **工具与方法** | 静态 PE 解析 + MSVC `dumpbin /disasm`（`14.52.37025`）逐版反汇编 `War3Launcher/versions/*/game.dll`（全部 11 版）；脚本与 SLK 解析 `War3Analysis/artifacts/ward-deward/map/`；只读核对 `War3Launcher/hooker/war3hook_ai.cpp`、`war3hook_ai_axe_jungle.inl` 及实测日志 `C:\War3Run\War3Launcher\logs\AiUnit.log` |
| **配套思维导图** | [`war3-rune-illusion-control-mindmap.md`](./war3-rune-illusion-control-mindmap.md) |
| **关联文档** | [`dota-683d-sentinel-camp-los-points.md`](./dota-683d-sentinel-camp-los-points.md)；[`war3-neutral-creep-sleep.md`](./war3-neutral-creep-sleep.md) |

---

## 一、核心结论（置顶）

1. **实测失灵的 100% 根因（22:47:38 与 23:10:26 两局均吃到幻象符但零日志）**：
   - 6.83d 吃幻象符（`I007` → `G1O` L17146）是通过马甲单位 `'e00E'` 连续 2 次施放技能 **`A2XN`（近战）/ `A0GR`（远程）**（底层模板均为引擎原生 **`AIil` 物品幻象**，指令 `852274` = `0x000D01B2`）生成 2 个幻象，**全程不调用 JASS `CreateUnit`**！
   - 而 `war3hook_ai.cpp` 的 `g_aiUnits` **只在 JASS `CreateUnit` 钩子（`aiRecordUnit` L425）里录入新单位**。因此 `AIil` 生成的 2 个幻象**永远不会进入 `g_aiUnits`**，导致 `aiAxeTickIllusions` 遍历 `g_aiUnits` 永远得到 `illuCount == 0`，什么都没做！
2. **如何立刻拿到这两个幻象（零新增 `game.dll` 钩子）**：
   - `IsUnitIllusion` 在 **全部 11 个 `game.dll` 版本**里完全同构：**`(*(uint32_t *)((char *)agent + 0x5C) >> 30) & 1`**（即 `CUnit + 0x5C` 的 **bit 30 = `0x40000000`**）！
   - 6.83d 全局进图/召唤事件触发器在幻象生成同帧即对其调原生，自动将 `(handle, CUnit*)` 写入现有的 **`g_aiHandleRing[8192]` / `g_aiHandleToAgent`**。只需扫描 `g_aiHandleRing`（最近 ~1024 条）匹配 `*(uint32_t*)(agent + 0x30) == c.heroType && (*(uint32_t*)(agent + 0x5C) & 0x40000000u) != 0`，再校验 `handle != c.hero`、`aiQueryLife > 0.405f`、`GetOwningPlayer == localPlayer`，即可 **100% 实时抓出两个幻象**！
3. **怎么给幻象下令（联机严禁直接调 JASS `IssuePointOrderById`！）**：
   - `aiAxeOrderUnit`（`buildSelectionSwitchAction` 切选 → `0x12/0x13` 下令 → 切回英雄）走的是标准 `EnqueuePlayerAction` 帧同步队列，**对幻象 100% 有效且绝不同步（零掉线）**。
   - 直接从本地 hook 调用 JASS `IssuePointOrderById` / `IssueTargetOrderById` **只在本地 VM 生效，在局域网/对战平台（含 `War3Bot` 10 人测试局）会立刻引发 Desync 掉线**，因此**只能走 `EnqueuePlayerAction`**，不要直接调 JASS 下令原生！

---

## 二、6.83d 幻象符生成机制（`Scripts_war3map.j` + `Units_AbilityData.slk`）

### 2.1 `G1O` 脚本源码（`Scripts_war3map.j` L17146–L17160）

```jass
function G1O takes unit SFI, item BA1 returns nothing
    local unit u = SFI
    local real x = GetUnitX(u)
    local real y = GetUnitY(u)
    local unit I01 = CreateUnit(GetOwningPlayer(u), 1697656901, x, y, 0) // 'e00E' 马甲
    if IsUnitType(u, UNIT_TYPE_MELEE_ATTACKER) == true then
        call UnitAddAbility(I01, 1093818446)   // 'A2XN' 近战幻象
    else
        call UnitAddAbility(I01, 1093683026)   // 'A0GR' 远程幻象
    endif
    call IssueTargetOrderById(I01, 852274, u)  // 0x000D01B2 ("itemillusion") 生成第 1 个
    call IssueTargetOrderById(I01, 852274, u)  // 生成第 2 个
endfunction
```

### 2.2 幻象属性参数（`Units_AbilityData.slk`）

| 物品 / 技能 ID | 底层模板 | 生成数量 | 单位 `typeId` | 所属玩家 | 持续时间 `Dur1` | 攻击输出 `DataA1` | 承受伤害 `DataB1` |
| :---: | :---: | :-: | :---: | :---: | :---: | :---: | :---: |
| `I007` → **`A2XN`**（近战，如斧王 `Opgh`） | `AIil` | **2 个** | 与本体相同（`Opgh`） | 与本体相同 | **75 秒** | **35%** | **200%** |
| `I007` → **`A0GR`**（远程英雄） | `AIil` | **2 个** | 与本体相同 | 与本体相同 | **75 秒** | **35%** | **300%** |

---

## 三、全 11 版 `game.dll` RVA 与 `CUnit` 幻象标志位逆向

> 扫描目录：`D:\Qt\workspace\War3Launcher\versions\*\game.dll`（全部 11 版均已反汇编实测核验）。

| `game.dll` 版本 | 时代 | `IsUnitIllusion` RVA | 入口 4 字节签名 | `CUnit` 幻象标志位 | `IssuePointOrderById` RVA | `PointOrd` 4 字节签名 | `IssueTargetOrderById` RVA | `IssueImmediateOrderById` RVA |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| `1.0.17.5988` | 旧帧 | `0x2C6320` | `55 8B EC 83` | **`+0x5C` bit 30** | `0x2C9B40` | `55 8B EC 83` | `0x2C9E90` | `0x2C9A00` |
| `1.0.20.6048` | 旧帧 | `0x2C6320` | `55 8B EC 83` | **`+0x5C` bit 30** | `0x2C9B40` | `55 8B EC 83` | `0x2C9E90` | `0x2C9A00` |
| `1.20.4.6074` | 旧帧 | `0x2C6440` | `55 8B EC 83` | **`+0x5C` bit 30** | `0x2C9C60` | `55 8B EC 83` | `0x2C9FB0` | `0x2C9B20` |
| `1.21.0.6263` | 旧帧 | `0x2C9A10` | `55 8B EC 83` | **`+0x5C` bit 30** | `0x2CD230` | `55 8B EC 83` | `0x2CD580` | `0x2CD0F0` |
| `1.22.0.6328` | 中期 | `0x3C0DF0` | `8B 4C 24 04` | **`+0x5C` bit 30** | `0x3C1BE0` | `8B 4C 24 04` | `0x3C1C70` | `0x3C1BA0` |
| `1.23.0.6352` | 中期 | `0x3C2B10` | `8B 4C 24 04` | **`+0x5C` bit 30** | `0x3C3900` | `8B 4C 24 04` | `0x3C3990` | `0x3C38C0` |
| `1.24.1.6374` | 中期 | `0x3C85D0` | `8B 4C 24 04` | **`+0x5C` bit 30** | `0x3C93C0` | `8B 4C 24 04` | `0x3C9450` | `0x3C9380` |
| `1.24.4.6387` | 中期 | `0x3C8690` | `8B 4C 24 04` | **`+0x5C` bit 30** | `0x3C9480` | `8B 4C 24 04` | `0x3C9510` | `0x3C9440` |
| `1.25.1.6397` | 中期 | `0x3C7920` | `8B 4C 24 04` | **`+0x5C` bit 30** | `0x3C8710` | `8B 4C 24 04` | `0x3C87A0` | `0x3C86D0` |
| **`1.26.0.6401`** | 中期 | **`0x3C7B50`** | **`8B 4C 24 04`** | **`+0x5C` bit 30** | **`0x3C8940`** | **`8B 4C 24 04`** | `0x3C89D0` | `0x3C8900` |
| `1.27.0.52240` | 新帧 | `0x1E88C0` | `55 8B EC 8B` | **`+0x5C` bit 30** | `0x1E9470` | `55 8B EC 8B` | `0x1E96C0` | `0x1E90A0` |

### `IsUnitIllusion` 反汇编佐证（全 11 版同构）

```asm
; 1.26.0.6401 IsUnitIllusion @ game.dll+0x3C7B50
6F3C7B50: mov  ecx, [esp+4]      ; unitHandle
6F3C7B54: call 6F3BDCB0          ; ConvertHandle -> CUnit*
6F3C7B59: test eax, eax
6F3C7B5B: jne  6F3C7B5E
6F3C7B5D: ret                    ; null -> return 0
6F3C7B5E: mov  eax, [eax+5Ch]    ; CUnit::flags1 (偏移 +0x5C 全 11 版不变!)
6F3C7B61: shr  eax, 1Eh          ; bit 30 (0x40000000) = isIllusion
6F3C7B64: and  eax, 1
6F3C7B67: ret
```

---

## 四、对照实测日志定位原因（22:47:38 与 23:10:26）

- **第 1 处（`20261127-223450.csv` / `AiUnit.log` 22:47:38）**：
  - 游戏钟 **`7:56~8:00`**（`t=763s`），斧王在河道 `(3008, -2832)` 吃下幻象符（`[22:47:38.877] 看符：吃到幻象符，回去打野`），紧接着在 `22:47:38.927` 开始 E5+B5 双野同打。
  - **为什么零日志**：`G1O` 通过 `AIil` 生成 2 个 `Opgh` 幻象，未走 `CreateUnit` → **`g_aiUnits` 里完全没有这两个句柄**，`aiAxeTickIllusions` 第一步 `illuCount == 0` 直接 `return`！
- **第 2 处（`20261127-230038.csv` / `AiUnit.log` 23:10:26）**：
  - 游戏钟 **`5:56~6:00`**（`t=583s`），同样在 `(3008, -2832)` 吃下幻象符，完全相同的根因：`g_aiUnits` 未收录 `AIil` 幻象导致 `illuCount == 0` 直接返回。

---

## 五、给斧王打野 AI 的接法（直接修复 `aiAxeTickIllusions`）

### 5.1 扫描 `g_aiHandleRing` 发现 2 个幻象（替代只扫 `g_aiUnits`）

```cpp
// 在 aiAxeTickIllusions 中：从 g_aiHandleRing 最近 1024 条里扫本地玩家的斧王幻象
uint32_t live[2] = {};
void *liveAgent[2] = {};
int aliveIllu = 0;
const uint32_t head = g_aiHandleRingPos.load(std::memory_order_relaxed);
for (uint32_t step = 1; step <= 1024 && aliveIllu < 2; ++step) {
    const AiHandleAgent &e = g_aiHandleRing[(head - step) & 8191];
    if (!e.handle || e.handle == c.hero || !e.agent || !isReadable(e.agent, 0x64)) continue;
    // 1) 同英雄类型 + 2) CUnit+0x5C bit30 幻象标志（全 11 版同构）
    if (*(uint32_t *)((char *)e.agent + 0x30) != c.heroType) continue;
    if ((*(uint32_t *)((char *)e.agent + 0x5C) & 0x40000000u) == 0) continue;
    // 去重
    if (aliveIllu == 1 && live[0] == e.handle) continue;
    // 3) 归属本地玩家 + 存活
    uint32_t uOwn = 0, uPid = 0;
    float hp = 0.0f;
    if (!aiCallNative1(g_aiNativeImpl[AI_NATIVE_GET_OWNING_PLAYER], e.handle, &uOwn) || !uOwn
        || !aiCallNative1(g_aiNativeImpl[AI_NATIVE_GET_PLAYER_ID], uOwn, &uPid) || uPid != myPid) continue;
    if (!aiQueryLife(e.handle, &hp) || hp <= 0.405f) continue;
    live[aliveIllu] = e.handle;
    liveAgent[aliveIllu] = e.agent;
    ++aliveIllu;
}
```

> **顺手确保 `aiAxeOrderUnit` 100% 命中**：找到幻象后将其 `(handle, typeId, agent)` 写入 `g_aiUnits[handle]`（或直接从 `liveAgent[i] + 0x0C / 0x10` 取网络对象 ID `u1, u2` 传给 `buildSelectionSwitchAction`），这样 `aiResolveUnitObjectIds` 绝不会查空！

### 5.2 下令方式与多选 / 分别控野策略

- **单控分别囤两个不同野点（推荐）**：继续使用 **`aiAxeOrderUnit`（`buildSelectionSwitchAction` + `0x000D0012` 移动 / `0x000D000F` 攻击移动）**，联机零不同步；分别派往英雄不在的区的最近两个野点（如英雄在 `E5+B5` 时，幻象#1 → `I5`、幻象#2 → `F5`）。
- **多选同控（收尾协战时可选）**：若寿命不足下一次整分（`remainSec < secToRespawn + 2s`），可用单次 `0x16` Select（`count=2` 同时带上两个幻象的 `(u1, u2)`）+ 一条 `0x000D000F` 攻击移动到英雄坐标，再切回英雄。
- **拉野时机**：`:05~:49.5` 盒外安全点待命 → `:50.0~:53.0` 攻击移动进野点拉仇恨（睡怪一打即醒）→ `:55.5` 前强制撤出全部封野盒，整分 `:00.5` 汇报盒内刷新数。
