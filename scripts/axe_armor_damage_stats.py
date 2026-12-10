"""Axe armor value + item order analysis for DotA 6.83d."""
from __future__ import annotations
import csv, math, re, statistics
from pathlib import Path
from collections import defaultdict

OUT = Path(r"D:\Qt\workspace\War3Analysis\artifacts\axe-armor-item-order")
OUT.mkdir(parents=True, exist_ok=True)
REC = Path(r"C:\War3Run\War3Launcher\records\jungle\Opgh")

# --- constants from map ---
DEFENSE_ARMOR = 0.06  # engine default; NOT overridden in war3mapMisc.txt
AGI_DEF_BASE = -1.0
AGI_DEF_BONUS = 0.14
STR_HP = 19.0
STR0, STR_G = 25.0, 2.5
AGI0, AGI_G = 20.0, 2.2
HP_BASE = 150.0  # SLK HP; displayed = HP_BASE + STR*19
SPD_BASE = 290.0
BOOTS_MS = 50.0  # I02O

# Attack type vs hero armor (DamageBonus* index 5 = hero)
MULT = {
    "Normal": 0.75,
    "Pierce": 0.50,
    "Chaos": 1.00,
    "Magic": 0.75,
    "Siege": 0.75,
}

# Stout Shield I051 / A0EA
STOUT_CHANCE, STOUT_BLOCK = 0.60, 20.0  # melee only
# RoP I04U / AId3
ROP_ARMOR = 3.0
# RoR I04V / Arel
ROR_REGEN = 2.0
# Tranquil I0OG
TRANQ_ARMOR, TRANQ_REGEN, TRANQ_MS = 4.0, 12.0, 90.0

def reduction(armor: float) -> float:
    return DEFENSE_ARMOR * armor / (1.0 + DEFENSE_ARMOR * armor)

def agi(level: int) -> float:
    return AGI0 + (level - 1) * AGI_G

def strength(level: int) -> float:
    return STR0 + (level - 1) * STR_G

def base_armor(level: int) -> float:
    # def field empty → 0; DotA AgiDefenseBase/Bonus from war3mapMisc
    return AGI_DEF_BASE + agi(level) * AGI_DEF_BONUS

def hp(level: int) -> float:
    return HP_BASE + strength(level) * STR_HP

def ehp(level: int, extra_armor: float = 0.0) -> float:
    a = base_armor(level) + extra_armor
    return hp(level) / (1.0 - reduction(a))

def marginal_red_pct(level: int, extra: float = 0.0) -> float:
    """Absolute reduction% gained by +1 armor at current armor."""
    a = base_armor(level) + extra
    return (reduction(a + 1) - reduction(a)) * 100.0

def dmg_after(raw_avg: float, atk: str, armor: float, melee: bool) -> float:
    pre = raw_avg * MULT[atk]
    after_armor = pre * (1.0 - reduction(armor))
    if melee:
        # expected block after armor (Assk-style flat reduce)
        blocked = STOUT_CHANCE * min(STOUT_BLOCK, after_armor)
        return max(0.0, after_armor - blocked)
    return after_armor

# Creep table: id -> (name, atk_type, dmg_lo, dmg_hi, cool, melee)
# from dota-683d-courier-pull-safety.md
CREEPS = {
    "nkob": ("狗头人", "Normal", 10, 11, 1.35, True),
    "nkot": ("隧道工", "Normal", 14, 15, 1.35, True),
    "nkol": ("工头", "Normal", 24, 27, 1.35, True),
    "npfl": ("魔能兽", "Normal", 14, 15, 1.50, True),
    "ngh1": ("鬼魂", "Pierce", 30, 35, 1.00, False),
    "ngns": ("豺狼", "Pierce", 28, 36, 1.60, False),
    "nftb": ("巨魔狂战", "Pierce", 28, 37, 1.60, False),
    "nfsh": ("巨魔牧师", "Pierce", 25, 32, 1.80, False),
    "n0HW": ("鹰身侦察", "Pierce", 28, 37, 1.60, False),
    "n0HX": ("鹰身巫师", "Pierce", 30, 37, 1.60, False),
    "n026": ("泥土傀儡", "Normal", 29, 33, 1.35, True),
    "nogm": ("食人魔拳手", "Normal", 24, 27, 1.35, True),
    "nomg": ("食人魔法师", "Normal", 24, 27, 1.35, True),
    "nwlg": ("巨狼", "Pierce", 21, 24, 1.45, True),  # pierce melee; stout applies
    "n00S": ("头狼", "Normal", 30, 33, 1.35, True),  # +30% aura separately
    "nsat": ("萨特欺诈", "Pierce", 7, 10, 1.70, False),
    "nstl": ("萨特窃魂", "Normal", 24, 27, 1.35, True),
    "ncen": ("半人马先驱", "Normal", 18, 21, 1.30, True),
    "ncnk": ("半人马可汗", "Chaos", 49, 55, 1.50, True),
    "nfpc": ("熊怪勇士", "Chaos", 39, 44, 1.50, True),
    "nfpu": ("乌尔萨", "Chaos", 49, 55, 1.55, True),
    "nsth": ("萨特地狱", "Chaos", 49, 55, 1.35, True),
    "nowb": ("枭兽", "Normal", 20, 25, 1.35, True),
    "nowe": ("暴怒枭兽", "Chaos", 50, 56, 1.35, True),
    "ndtr": ("黑暗巨魔", "Pierce", 24, 27, 1.35, False),
    "ndtw": ("黑暗巨魔首领", "Pierce", 49, 54, 1.35, False),
}

# Camp compositions (equal weight)
CAMPS = {
    "B5": [
        [("ngh1",1),("npfl",2)],
        [("nftb",2),("nkol",1)],
        [("ngns",3)],
        [("nkol",1),("nkob",3),("nkot",1)],
        [("nftb",2),("nfsh",1)],
        [("n0HW",2),("n0HX",1)],
    ],
    "E5": [  # same as F5 mid pool
        [("n026",2)],
        [("nogm",2),("nomg",1)],
        [("nstl",2),("nsat",2)],
        [("nwlg",2),("n00S",1)],
        [("ncen",1),("ncnk",1)],
    ],
    "F5": None,  # alias
    "I5": [
        [("nfpc",1),("nfpu",1)],
        [("nsth",1),("nstl",1),("nsat",1)],
        [("nowe",1),("nowb",2)],
        [("ndtr",2),("ndtw",1)],
        [("ncen",1),("ncnk",1)],
    ],
    "W5": None,
}
CAMPS["F5"] = CAMPS["E5"]
CAMPS["W5"] = CAMPS["I5"]

def camp_dps(camp_comps, level: int, extra_armor: float, wolf_aura: bool = False) -> float:
    """Expected DPS across compositions (equal weight)."""
    armor = base_armor(level) + extra_armor
    totals = []
    for comp in camp_comps:
        dps = 0.0
        has_alpha = any(cid == "n00S" for cid, _ in comp)
        for cid, n in comp:
            name, atk, lo, hi, cool, melee = CREEPS[cid]
            raw = (lo + hi) / 2.0
            if has_alpha and cid in ("nwlg", "n00S"):
                raw *= 1.30  # command aura
            # ignore crit for expected (20% * 2x on alpha) → +0.2 expected on alpha only
            if cid == "n00S":
                raw *= (0.8 + 0.2 * 2.0)
            per = dmg_after(raw, atk, armor, melee)
            dps += n * per / cool
        totals.append(dps)
    return sum(totals) / len(totals)

def main_theory():
    lines = []
    lines.append("## Theory tables\n")
    lines.append("### Axe level armor / HP / EHP / +1 armor marginal\n")
    lines.append("| Lv | AGI | Armor | Red% | HP | EHP | +1arm Δred% | +1arm ΔEHP | +3arm(RoP) ΔEHP | EHP w/ RoP |\n|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for lv in range(1, 9):
        a = base_armor(lv)
        red = reduction(a) * 100
        h = hp(lv)
        e0 = ehp(lv)
        e1 = ehp(lv, 1)
        e3 = ehp(lv, ROP_ARMOR)
        lines.append(
            f"| {lv} | {agi(lv):.1f} | {a:.2f} | {red:.2f}% | {h:.0f} | {e0:.0f} | "
            f"{marginal_red_pct(lv):.3f}% | {e1-e0:.1f} | {e3-e0:.1f} | {e3:.0f} |"
        )

    lines.append("\n### Camp expected DPS vs Axe (with Stout) and RoP savings\n")
    lines.append("| Camp | Lv | DPS noRoP | DPS +RoP | Saved HP/s | vs RoR +2HP/s | vs Tranq combat (armor only +4, regen broken) |\n|---:|---:|---:|---:|---:|---|---|")
    for camp, comps in CAMPS.items():
        if comps is None:
            continue
        for lv in (1, 3, 5, 7):
            d0 = camp_dps(comps, lv, 0)
            d3 = camp_dps(comps, lv, ROP_ARMOR)
            d4 = camp_dps(comps, lv, TRANQ_ARMOR)  # tranquil armor while broken still keeps +4
            saved = d0 - d3
            lines.append(
                f"| {camp} | {lv} | {d0:.1f} | {d3:.1f} | {saved:.1f} | "
                f"{'armor>' if saved > ROR_REGEN else 'regen>='} RoR | "
                f"Tranq armor DPS {d4:.1f} (save {d0-d4:.1f}) |"
            )

    # Cumulative 1:00-6:00 estimate
    lines.append("\n### Rough cumulative value 60s–360s (assumptions)\n")
    lines.append("Assumptions: fight 35% of time, rest/walk 65%; avg camp mix E5/B5 early then +F5/I5; level curve 1→6.\n")
    # simplified timeline gold for purchases
    # Passive ~1.0g/s early + farm ~2-3g/s when clearing → rough buy times from recordings filled later
    orders = {
        "A_Boots_RoP_RoR": [("boots", 130), ("rop", 200), ("ror", 280)],  # clock sec estimates
        "B_RoR_Boots_RoP": [("ror", 90), ("boots", 200), ("rop", 280)],
        "C_RoP_RoR_Boots": [("rop", 70), ("ror", 160), ("boots", 280)],
    }
    # Will refine with recordings
    path = OUT / "theory_tables.md"
    path.write_text("\n".join(lines), encoding="utf-8")
    print("Wrote", path)
    print("\n".join(lines[:40]))

    # print quick comparison numbers
    print("\n=== Quick L3 E5 ===")
    for extra, label in [(0,"base"), (3,"+RoP"), (4,"+TranqArmor")]:
        print(label, f"DPS={camp_dps(CAMPS['E5'],3,extra):.1f}")
    print("L1 B5", camp_dps(CAMPS['B5'],1,0), "vs", camp_dps(CAMPS['B5'],1,3))
    print("L5 I5", camp_dps(CAMPS['I5'],5,0), "vs", camp_dps(CAMPS['I5'],5,3))

if __name__ == "__main__":
    main_theory()
