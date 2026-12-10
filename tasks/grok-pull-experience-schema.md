# 拉野经验持久化 Schema（`ai_pull_exp`）

- **分析模型**：Grok 4.7
- **分析目的**：给正式版 `hook.dll` 一个可跨局累积的拉野经验库。离线脚本 `scripts/pull_exp_analyze.py` 读录像；在线选路读本表，不再只靠当次 `pull_success.csv`。
- **命名方式**：沿用录像字段 `camp` / `who` / `outcome` / `hit_sec` / `dir` / `creep_mask` / `skill_mask`。执行者 `hero` / `courier` / `illusion`。结果 `ok` / `fail` / `old_dead`。
- **分析时间**：2026-12-09
- **不改**：`hooker/war3hook_ai_jungle_axe.inl`（Gemini 在调）。本文件只是接入草案。

库文件放在 hook 同目录 `pull_exp.db`（与现在的 `pull_success.csv` 同一位置，`aiMarkSiblingPath`）。`map_ver` 用地图版本（DotA 6.83d 写 `dota683d`），`rule_ver` 用打野规则版本（当前写 `pull-exp-1`）。规则一改，旧行自然不再被选中。

## 掩码

与 `war3hook_ai_jungle_common.inl` 里 `aiJungleWaveArm` 一致，并补上任务约定的多波位：

| 掩码 | 位 | 含义 |
| --- | --- | --- |
| `creep_mask` | bit0 | 黑暗巨魔慢跟（`ndtr` / `ndtw`） |
| | bit1 | 远程野怪 |
| | bit2 | 魔免石头人（`n026`） |
| | bit3 | 高速高伤大野（`ncnk` / `nfpu` / `nfpc` / `n00S` / `nsth`） |
| | bit4 | 多波，`waves >= 2`。现有落盘不一定置这位，入库前按 `waves` 补上 |
| `skill_mask` | bit0 | Q 战吼 |
| | bit1 | W 点灯 |
| | bit2 | R 大招 |
| | bit3 | 小鸡切指环 |

`old_dead` 是老怪被打死、只正常刷新，不算拉失败，不进入失败 EMA。

## 表

聚合表给在线选路读。原始表留下每一分钟，才能算 E5+B5 双拉，也能重算 EMA。

```sql
CREATE TABLE IF NOT EXISTS ai_pull_exp (
    map_ver       TEXT    NOT NULL,
    rule_ver      TEXT    NOT NULL,
    hero          TEXT    NOT NULL,          -- 英雄四字码，如 Opgh
    camp          TEXT    NOT NULL,
    who           TEXT    NOT NULL CHECK (who IN ('hero', 'courier', 'illusion')),
    dir           TEXT    NOT NULL,
    creep_mask    INTEGER NOT NULL,
    skill_mask    INTEGER NOT NULL,
    n             INTEGER NOT NULL DEFAULT 0,
    n_ok          INTEGER NOT NULL DEFAULT 0,
    n_fail        INTEGER NOT NULL DEFAULT 0,
    n_old_dead    INTEGER NOT NULL DEFAULT 0,
    n_hero_die    INTEGER NOT NULL DEFAULT 0,
    n_courier_die INTEGER NOT NULL DEFAULT 0,
    ema_ok        REAL    NOT NULL DEFAULT 0, -- 成功指示的 EMA，见下方公式
    ema_fail      REAL    NOT NULL DEFAULT 0,
    ema_hero_die  REAL    NOT NULL DEFAULT 0,
    ema_courier_die REAL  NOT NULL DEFAULT 0,
    hit_sec_ema   REAL,                       -- 只在 outcome=ok 时更新
    exit_x_ema    REAL,
    exit_y_ema    REAL,
    path          TEXT,                       -- 最近一次成功路径 x:y@sec>x:y@sec
    risk_score    REAL    NOT NULL DEFAULT 0,
    updated_unix  INTEGER NOT NULL,
    PRIMARY KEY (map_ver, rule_ver, hero, camp, who, dir, creep_mask, skill_mask)
);

CREATE INDEX IF NOT EXISTS idx_ai_pull_exp_lookup
    ON ai_pull_exp (map_ver, rule_ver, hero, camp, who);

CREATE TABLE IF NOT EXISTS ai_pull_exp_event (
    id           INTEGER PRIMARY KEY AUTOINCREMENT,
    map_ver      TEXT    NOT NULL,
    rule_ver     TEXT    NOT NULL,
    hero         TEXT    NOT NULL,
    clock        REAL    NOT NULL,
    minute       INTEGER NOT NULL,            -- 拉野所属分钟，不是结果写出的那一分钟
    camp         TEXT    NOT NULL,
    who          TEXT    NOT NULL,
    outcome      TEXT    NOT NULL CHECK (outcome IN ('ok', 'fail', 'old_dead')),
    hit_sec      REAL    NOT NULL,
    dir          TEXT    NOT NULL,
    start_x      REAL,
    start_y      REAL,
    exit_x       REAL,
    exit_y       REAL,
    waves        INTEGER,
    creep_mask   INTEGER NOT NULL,
    skill_mask   INTEGER NOT NULL,
    creeps       TEXT,
    hero_die     INTEGER NOT NULL DEFAULT 0,  -- 出手前 3 秒到结果后 3 秒内有 HERO_DIE
    courier_die  INTEGER NOT NULL DEFAULT 0,
    path         TEXT,
    created_unix INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_ai_pull_exp_event_minute
    ON ai_pull_exp_event (map_ver, rule_ver, hero, minute, camp);
```

`minute` 的算法和离线脚本相同：结果行的游戏钟落在下一分钟的前 45 秒时，归到上一分钟。这样 E5 与 B5 能按「同一分钟」对齐。

## EMA 与风险分

新行插入时若主键不存在，计数值为 0，`ema_*` 用这次观测初始化（等价于先验样本数为 0）。之后每次观测：

```
alpha   = 0.15
o_ok    = 1 if outcome == 'ok' else 0
o_fail  = 1 if outcome == 'fail' else 0
o_hd    = 1 if 窗口内英雄阵亡 else 0
o_cd    = 1 if 窗口内小鸡阵亡 else 0

ema_ok        = alpha * o_ok   + (1 - alpha) * ema_ok
ema_fail      = alpha * o_fail + (1 - alpha) * ema_fail
ema_hero_die  = alpha * o_hd   + (1 - alpha) * ema_hero_die
ema_courier_die = alpha * o_cd + (1 - alpha) * ema_courier_die
```

`alpha = 0.15` 大约对应 12 次量级的滑动窗口：新失败压得过旧成功，但一局噪声不会把库打穿。

成功时才滑动出手和出口，避免失败落点把推荐出口拉偏：

```
hit_sec_ema = alpha * hit_sec + (1 - alpha) * hit_sec_ema
exit_x_ema  = alpha * exit_x  + (1 - alpha) * exit_x_ema
exit_y_ema  = alpha * exit_y  + (1 - alpha) * exit_y_ema
path        = 本次成功路径
```

风险惩罚（写入 `risk_score`，范围大约 0–1）：

```
die = min(1, ema_hero_die + ema_courier_die)
risk_score = 0.65 * ema_fail + 0.35 * die
```

在线选路在同一 `(map_ver, rule_ver, hero, camp, who)` 下给每一行打分，取得分最高且过门槛的一行：

```
utility = ema_ok - 0.50 * risk_score - 0.15 * ema_hero_die
```

门槛：`n >= 3` 且 `risk_score < 0.55`。过了才采用该行的 `hit_sec_ema`、`exit_*_ema`、`path`。查找顺序：

1. `dir + creep_mask + skill_mask` 全中
2. 放宽技能掩码（怪组成和方位仍要中）
3. 再放宽方位

没有过门槛的行就继续用现有写死路线，不用半成品统计硬改。

E5→B5 双拉不进聚合主键。需要微调 `e5HitSec` 时查 `ai_pull_exp_event`：同一 `hero`、同一 `minute` 同时有 `camp=E5` 和 `camp=B5`，按双成功 / 仅 E5 / 仅 B5 / 双失败分组，取 E5 的 `hit_sec` 中位数。这和离线脚本第四段是同一套判定。

## C++ 读写草案

hook 目前不链 SQLite。接入时把 sqlite3 amalgamation 编进 `hook.dll`，只在判定出结果的那一次（现在写 `pull_success.csv` 的 `aiJungleSavePullSuccess`）调用，不要放进 250ms 的 trace。下面是接口形状，不是要现在改斧王文件。

```cpp
struct AiPullExpObs {
    const char *mapVer;     // "dota683d"
    const char *ruleVer;    // "pull-exp-1"
    const char *hero;       // "Opgh"
    const char *camp;
    int who;                // 0 英雄 1 小鸡 2 幻象
    const char *outcome;    // ok / fail / old_dead
    float hitSec;
    const char *dir;
    float startX, startY, exitX, exitY;
    int waves;
    uint16_t creepMask;     // 调用前若 waves>=2 则 |= 0x10
    uint8_t skillMask;
    const char *creeps;
    const char *path;
    float clock;
    int minute;
    int heroDie;            // 0/1，窗口见上
    int courierDie;
};

struct AiPullExpAdvice {
    float hitSec;
    float exitX, exitY;
    float utility;
    float risk;
    int n;
    char path[512];
};

// 打开 hook 同目录 pull_exp.db。建表用上面的 DDL。失败只记日志，拉野逻辑照旧。
bool aiPullExpOpen(const wchar_t *dbPath);
void aiPullExpClose();

// 插 ai_pull_exp_event，再按主键更新 ai_pull_exp 的计数和 EMA。单事务。
bool aiPullExpObserve(const AiPullExpObs *obs);

// 按上一节的三级查找和 utility 取一条建议。没有过门槛的行返回 false。
bool aiPullExpAdvise(const char *mapVer, const char *ruleVer, const char *hero,
                     const char *camp, int who, uint16_t creepMask, uint8_t skillMask,
                     AiPullExpAdvice *out);
```

`aiPullExpObserve` 内部用准备好的语句，不要拼接 SQL。EMA 在读出行之后于进程内算完再 `UPDATE`，避免把公式散落在多处 SQL 里。库文件和现有 csv 一样只追加统计，不在对局里做 `VACUUM`。
