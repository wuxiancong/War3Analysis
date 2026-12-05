# Claude 任务：打野 AI 公共能力抽离、斧王状态机重构与录像 CSV v2 增强

- **起草人**：Gemini（基于 2026-12-04 连续 7 局实机测试与源码复盘）
- **派发对象**：Claude（Opus）
- **日期**：2026-12-04
- **目标**：
  1. 将 `hooker/war3hook_ai_axe_jungle.inl`（当前已膨胀至 **363 KB / 5,850+ 行**，超过 `war3hook_ai.cpp` 本身）中**非斧王专属的通用能力**抽离到公共 `.inl` 文件，供后续其他打野/游走英雄（谜团、陈、小鹿、狼人、拍拍熊、小狗等）直接复用；
  2. 将 `aiTickAxeJungle()`（单函数 2,200+ 行平铺 `if-return` 瀑布）收拢为**配置表 + 显式互斥状态机**，根治「改一处漏一处、多布尔位互踩、阈值隔 500 行倒挂」的结构性 Bug；
  3. 升级打野录像格式至 **CSV v2**，把 AI 状态、AI 发出的指令和关键决策事件直接落盘，让后续每一局测试都能 3 秒自动化定位根因，不再人工翻几千行 `AiUnit.log` 对齐时间。

---

## 1. 现状痛点（为什么必须现在重构）

2026-12-04 连续 7 局实机排障中，几乎所有反复出现的 Bug 都来自同一结构问题：

| 结构痛点 | 本轮实机真实案例 |
| :--- | :--- |
| **同一逻辑散落多处，改 A 漏 B** | 取消 P25 槽外强砍树时改了 `phase==2`，漏了 `phase==1`（继续在槽外 820 码卡 11s）；换区捡鞋保护加在常规换区，漏在 `:46 回右下`（把绿鞋遗落在 I5 往返白跑 40s） |
| **6 个并行布尔位互相抢权 / 死锁** | `resting / cutting / holdFight / pullStep / dualStep / tranqOnGround` 平行共存：F5 清完但 W5 在 700 码内导致空槽里来回抖动；战斗期间 `tranqPickStartAt` 未清导致 15s 误弃鞋；小鸡死后未清 `bootsLentToCourier` 导致整局不合绿鞋 |
| **阈值分散隔几百行导致倒挂** | `tranqNeed = 0.28f`（L4840）与 `dualArea0 = 0.30f`（L5345）隔 500 行，下调回血线意外把 E5+B5 双野同打锁死到 1% |
| **通用系统与斧王硬编码耦合** | 静谧鞋保护、小鸡买装/借鞋/囤野、野怪数据库、高坡看符、幻象刷野、砍树逃生、打野录像全部塞在 `war3hook_ai_axe_jungle.inl` 里，其他英雄完全无法复用 |
| **录像缺少 AI 内部决策信息** | `order` 只录真人操作不录 AI 指令；`trace` 不含 AI 状态；「迷雾右键捡鞋被忽略 65s」「睡怪贴脸僵直 26.6s」「破鞋元凶」都无法仅靠 CSV 定位 |

---

## 2. 模块拆分设计（公共模块 vs 斧王专属）

> 仍保持 `war3hook_ai.cpp` 单编译单元 `#include` 模式（零 CMake / 链接改动），但按职责拆分边界清晰、通过显式 `struct` 上下文通信，避免隐式访问 `g_aiAxe` 全局字段。

### 2.1 抽离到公共 `.inl` 的 6 个通用模块（全英雄可复用）

| 新文件（`War3Launcher/hooker/`） | 职责与抽离来源（原 `war3hook_ai_axe_jungle.inl`） | 公共接口 / 复用价值 |
| :--- | :--- | :--- |
| **`war3hook_ai_jungle_common.inl`** | **6.83d 野怪数据库 + 营地评估 + 封野盒几何**<br>- 野怪静态分/DPS/光环表、远程怪表 `aiIsRangedCreep683`、高速怪表 `aiIsFastCreep683`、熊怪/头狼/大野/牧师(`nfsh`) 判定<br>- 营地动态威胁分 `aiCampThreatScore`、TTK 战斗评估 `aiEvalCurrentFight`（含 1~3 级低血方差保护参数）<br>- 封野盒判定 `aiCampBoxAt`、安全出盒点 `aiCampSafeStand`、营地存活记忆 `aiCampAlive` | 所有打野英雄 & 对线拉野共用一套精确野怪/封野盒模型 |
| **`war3hook_ai_tranquil.inl`** | **静谧之鞋全自动保护模块**<br>- 地面物品扫描 `aiFindGroundTranq`（`I0OG / I0OI / I0OF`）<br>- 开打前放鞋 `aiTranqDrop`（近战 430 / 远程 560 / P25 480 / 敌方英雄 700 禁放 / 远程怪不做 `almostDeadSingle` 跳过）<br>- 脱战捡鞋 `aiTranqPickup`（**>420 码先 `Move` 进视野再右键防迷雾僵直 65s**；`seen==true` 绝不清零弃鞋；敌方英雄 1200 码最高优先级抢捡）<br>- 封装 `AiTranquilState`，对外提供 `isOnGround()` 门禁供换区/看符统一检查 | 斧王、人马、潮汐、沙王、拉席克等所有绿鞋英雄直接复用 |
| **`war3hook_ai_courier_common.inl`** | **通用信使买装 / 借鞋 / 安全送货 / 死鸡恢复**<br>- 远程购买确认状态机（`buyPending` 扣款核验、`h0BV` 泉水取货、真泉水 `nfoh` 定位）<br>- 基于英雄净掉血速率的**预测买大药**（`hpLossRate` + 信使往返耗时）<br>- 送货全图避怪保命、英雄看符/卡位时小鸡安全藏树林<br>- 借鞋囤野调度（`tier <= 1` 禁拉 `n00S/nwlg/ncen` 等高速怪、与 `war3hook_ai_courier_pull.inl` 衔接）<br>- **死鸡自动重置状态 + 标记 `stashHasItems=true` 复活秒补送** | 全英雄通用信使自动化内核（不再绑死斧王出装表，出装队列通过配置数组传入） |
| **`war3hook_ai_rune_vision.inl`** | **零开图高坡看符 + 神符决策 + 幻象控野**<br>- E5 / I5 昼夜高坡窥符点与视野判定（绝不读不可见神符）<br>- 恢复符延迟吃（`<45%` 打架中也去吃）、双倍/金币/急速符路线<br>- 幻象独立刷小野 / 拉野控制 `aiTickJungleIllusions` | 所有打野/中单英雄通用看符与幻象运营 |
| **`war3hook_ai_treecut.inl`** | **补刀斧 / 吃树开路与残血卡位逃生**<br>- `aiHasTreeTool`、`aiStartCutTrees`、`aiCutNearMarkedTree`<br>- 残血被野怪堵路自动寻最近可砍树逃生 | 通用树林开路 / 逃生工具 |
| **`war3hook_ai_jungle_rec.inl`** | **增强版打野录像 CSV v2 + 榜单持久化**<br>- 从 `war3hook_ai_axe_jungle.inl` 尾部抽离，支持任意英雄录制（`-rec jungle` / `-rec stop`）<br>- 详见第 4 节 CSV v2 规范 | 所有英雄统一录制与自动化离线分析 |

### 2.2 精简后的斧王专属文件：`war3hook_ai_axe_jungle.inl`（目标 `< 1,500` 行）

只保留真正属于斧王的策略：
1. **集中配置表 `struct AxeJungleConfig`**（所有阈值放在文件顶部 40 行内，注释标明相互约束，如 `tranqNeed >= dualArea0Hp + 0.10f` 防止再次倒挂）；
2. **斧王专属出装序列 & 技能释放**（狂战士之吼、淘汰之刃 6 级斩杀大野触发加速）；
3. **E5+B5 / P25 / I5 区域选区与双野/窄槽战术**（含 P25 南槽内就近砍两棵树、`:55~:58` 深入一步拉双野、W5 拉至 `(-2250,-3850)`）；
4. **显式互斥状态机 `enum class AxeState`**（见第 3 节）。

---

## 3. 斧王主循环状态机重构设计

将原 `aiTickAxeJungle()` 的 2,200 行平铺 `if-return` 收拢为**显式状态机**，任何时刻只有一个活跃主状态：

```cpp
enum class AxeState : int {
    Opening = 0,     // 开局买装、0:00 抢符、奔赴初始区
    TravelArea,      // 跨区赶路（进入前强制保证 !tranq.isOnGround()）
    Rest,            // 回血点回血 / 等大药生效
    PickupTranq,     // 捡回地上静谧鞋（高优先级，进入前不换区）
    CutTree,         // 补刀斧/吃树砍通道树或残血逃生树
    CheckRune,       // 高坡窥符 / 下河道吃符
    StackPull,       // :47.5~:00.5 囤野拉怪出盒
    DualPull,        // E5+B5 / P25 双野拉怪汇合
    ChokeFight,      // P25 南/北窄槽单怪卡位打野（槽内就近砍树 + 营地清空即退）
    Fight,           // 常规打野（含优先集火 nfsh、夜间睡怪 2.8s 无伤害唤醒兜底）
    Retreat          // 残血撤退到本区回血点（含 2.5s 逃不掉回头拼）
};
```

### 强制不变量（写在统一入口 `setState(next, reason)` 中，永不再漏）
1. **换区门禁**：任何尝试切入 `TravelArea` 或 `CheckRune` 的迁移，只要 `tranq.isOnGround()` 为真，一律自动重定向为 `PickupTranq`（根治 055213 局遗落绿鞋往返 40s）。
2. **状态退出自动清理**：离开 `ChokeFight` / `DualPull` / `StackPull` / `CutTree` 时自动清零对应的子步进、计时器和目标句柄，绝不残留脏标志。
3. **单点日志与录像打点**：每次 `setState(prev -> next, reason)` 自动向 CSV v2 写一条 `event` 记录（`STATE,Fight->Retreat,hp=19`），天然零遗漏。
4. **顺手合入 `062652` 局最后 2 条微调**：
   - E5+B5 有绿鞋时 `retreatHp` 从 `0.16f` 提至 `0.20f`（防 16% 过晚撤退被狼群秒杀）；
   - 刚捡回绿鞋且 `lifeRatio < 0.36f` 时，强制进 `Rest` 回血到 `tranqNeed`（~6s）再允许丢鞋开打，杜绝 25% 血刚捡鞋 0.7s 后秒重丢暴毙。

---

## 4. 录像 CSV v2 增强规范（向后兼容旧解析脚本）

当前文件头与列保持**前缀完全兼容**（现有 `analyze_*.py` 脚本无需修改即可继续跑），仅在行尾追加新列并新增 2 种记录类型：

### 4.1 现有行追加字段（行尾追加，兼容旧列下标）
- **`trace` 行**：
  - 原格式：`trace,t,clock,heroX,heroY,lifeRatio,mana,level,gold,neutrals`
  - v2 格式：`trace,t,clock,heroX,heroY,lifeRatio,mana,level,gold,neutrals,aiState`
  - `aiState` 示例：`a0:FIGHT:tGnd=1:tBrk=0:tgt=nfsh`（当前区号 : 状态名 : 鞋在地上 : 鞋破碎 : 当前目标类型）
- **`courier` 行**：
  - 原格式：`courier,t,clock,cx,cy,chp,items,target`
  - v2 格式：`courier,t,clock,cx,cy,chp,items,target,cState`
  - `cState` 示例：`stg=0:stk=2:boot=1:camp=F5`（送货阶段 : 囤野步进 : 鞋档位 : 目标野点）
- **`camp` 行**：
  - 原格式：`camp,t,clock,idx,alive,sumMaxLife,x,y`
  - v2 格式：`camp,t,clock,idx,alive,sumMaxLife,x,y,stacks`（追加当前已知囤野波数）

### 4.2 新增 2 种行类型（按变化/事件写入，增量 < 5% 体积）
1. **`ai_order` 行（AI 指令流）**：
   - 格式：`ai_order,t,clock,actor,cmd,x,y,targetType,reason`
   - `actor`：`hero` 或 `courier`
   - `cmd`：`MOVE / ATTACK / HOLD / DROP_TRANQ / PICK_TRANQ / CAST / CUT_TREE / USE_ITEM / BUY`
   - 节流策略：仅当 `cmd`、`targetType` 变化，或坐标变化 `> 60` 码，或距上次同类指令 `> 1.5s` 时写入。
   - **直接收益**：迷雾右键捡鞋无响应、空槽 Move/Hold 抖动、夜间睡怪未唤醒等卡顿，从 CSV 3 秒即可定位。
2. **`event` 行（关键决策与异常事件）**：
   - 格式：`event,t,clock,tag,detail`
   - 必录 `tag` 清单：
     - `STATE`：主状态机切换（如 `Fight->Retreat|hp=19`）
     - `AREA`：换区（如 `0->1|lv=5|f5stk=2`）
     - `TRANQ_DROP` / `TRANQ_PICK` / `TRANQ_BROKEN`（记录打碎绿鞋时最近野怪 `type:dist`）
     - `EVAL_WIN`（血拼到底判定：`hp=29|heroTtk=2.1|creepTtk=8.4|rem=195`）
     - `STACK_DONE`（英雄或小鸡囤野结果：`courier|F5|ok=1|inBox=0`）
     - `RUNE`（看符/吃符结果：`4:00|bounty|taken`）
     - `HERO_DIE` / `COURIER_DIE`（附带附近野怪列表与当时状态）

---

## 5. 建议实施步骤与验收标准

### 推荐分两阶段提交（每阶段独立编译验证，风险最低）

- **Phase 1：先抽离录像 `war3hook_ai_jungle_rec.inl` 并落地 CSV v2**
  - 编译 `War3Hook`（MSVC x86 Release）通过；
  - 跑 1 局确认新 CSV 包含 `aiState`、`ai_order`、`event` 且旧统计脚本兼容。
- **Phase 2：抽离其余 5 个公共 `.inl` + 斧王状态机重构 + 合入 2 条残血保护**
  - 编译 `War3Hook` 零警告/零错误；
  - `war3hook_ai_axe_jungle.inl` 行数从 5,850+ 降至 **< 1,800 行**；
  - 连续跑 **3 局标准 5v5 AI 实机测试**（`start hold` → 逐槽 `/comp` → `startgame`），验收目标：
    1. **0 小鸡死亡、0 英雄非必要死亡**；
    2. **5:00~10:00 绿鞋破鞋耗时 `< 15s`、无遗落弃鞋、无 >10s 异常发呆**；
    3. **3 局中至少 2 局在 10:00 内买出跳刀（`I04H`，2250g）**，其余局 `10:00 >= 2000g`。

---

## 6. 红线与注意事项

- 严禁使用任何不可见信息（敌方英雄/未探索神符/迷雾野怪均须遵守玩家视野规则）；
- 公共 `.inl` 不得反向依赖 `g_aiAxe` 全局变量，统一通过状态结构体指针/引用传参，确保后续接入第二个打野英雄时零耦合；
- 编译仅需构建 `War3Hook` 目标（`hook.dll`）并部署到 `C:\War3Run\War3Launcher\hook.dll` 即可实机验证，无需动 `main.cpp` / QML。

---

## 完成记录
