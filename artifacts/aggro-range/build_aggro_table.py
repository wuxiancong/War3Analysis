"""Build complete DotA 6.83d Aggro Range Table JSON (aggro_table.json) from
War3 MPQ layers + DotA 6.83d SLK/Txt + game.dll 11-version RVA table + tree-LOS verification.

Outputs: D:\\Qt\\workspace\\War3Analysis\\artifacts\\aggro-range\\aggro_table.json
"""
import glob
import json
import math
import os
import re
import struct
import sys

sys.path.insert(0, r"D:\Qt\workspace\War3Analysis\artifacts\ability-orders")
import mpqread

MPQ_LAYERS = [
    r"C:\War3Run\iCCup Warcraft III\war3.mpq",
    r"C:\War3Run\iCCup Warcraft III\War3x.mpq",
    r"D:\Qt\workspace\War3Launcher\versions\1.27.0.52240\War3Patch.mpq",
]
MAP_DIR = r"D:\Qt\workspace\War3Analysis\artifacts\ward-deward\map"
RVAS_JSON = r"D:\Qt\workspace\War3Analysis\artifacts\aggro-range\gamedll_aggro_rvas.json"
OUT_JSON = r"D:\Qt\workspace\War3Analysis\artifacts\aggro-range\aggro_table.json"


class FastMpq:
    """Seek-based MPQ reader safe on 32-bit Python (does not read full 1GB archive into RAM)."""

    def __init__(self, path):
        self.f = open(path, "rb")
        off = 0
        while True:
            self.f.seek(off)
            sig = self.f.read(32)
            if len(sig) < 32:
                raise ValueError(f"No MPQ header in {path}")
            if sig[:4] == b"MPQ\x1a":
                hdr = struct.unpack_from("<4sIIHHIIII", sig, 0)
                break
            off += 512
        self.base = off
        _, _, _, _, sshift, htpos, btpos, htcount, btcount = hdr
        self.sector = 512 << sshift
        self.f.seek(off + htpos)
        ht = mpqread.decrypt(self.f.read(htcount * 16), mpqread.hs("(hash table)", 3))
        self.f.seek(off + btpos)
        bt = mpqread.decrypt(self.f.read(btcount * 16), mpqread.hs("(block table)", 3))
        self.ht = [struct.unpack_from("<IIHHI", ht, i * 16) for i in range(htcount)]
        self.bt = [struct.unpack_from("<IIII", bt, i * 16) for i in range(btcount)]

    def read(self, name):
        n = len(self.ht)
        i = mpqread.hs(name, 0) % n
        a, b = mpqread.hs(name, 1), mpqread.hs(name, 2)
        blk = None
        for _ in range(n):
            e = self.ht[i]
            if e[4] == 0xFFFFFFFF:
                break
            if e[0] == a and e[1] == b and e[4] != 0xFFFFFFFE:
                blk = self.bt[e[4]]
                break
            i = (i + 1) % n
        if not blk:
            return None
        pos, csize, fsize, flags = blk
        if not (flags & 0x80000000):
            return None
        self.f.seek(self.base + pos)
        raw = self.f.read(csize)
        key = 0
        if flags & 0x00010000:
            key = mpqread.hs(name.replace("/", "\\").split("\\")[-1], 3)
            if flags & 0x00020000:
                key = ((key + pos) ^ fsize) & 0xFFFFFFFF
        if flags & 0x01000000:
            return mpqread.Mpq._decomp(mpqread.decrypt(raw, key) if key else raw, fsize, flags)
        if not (flags & 0x00000300):
            return mpqread.decrypt(raw, key) if key else raw
        nsec = (fsize + self.sector - 1) // self.sector
        tbl = raw[: (nsec + 1) * 4]
        if key:
            tbl = mpqread.decrypt(tbl, (key - 1) & 0xFFFFFFFF)
        offs = struct.unpack("<%dI" % (nsec + 1), tbl)
        out = bytearray()
        for idx in range(nsec):
            chunk = raw[offs[idx] : offs[idx + 1]]
            if key:
                chunk = mpqread.decrypt(chunk, (key + idx) & 0xFFFFFFFF)
            out += mpqread.Mpq._decomp(chunk, min(self.sector, fsize - idx * self.sector), flags)
        return bytes(out)

    def close(self):
        self.f.close()


def parse_slk(raw):
    rows, headers = {}, {}
    cur_y = cur_x = 0
    for line in raw.decode("utf-8", errors="replace").splitlines():
        line = line.strip()
        if not line.startswith(("C;", "F;")):
            continue
        has_k, k_val = False, None
        for p in line.split(";")[1:]:
            if p.startswith("Y"):
                cur_y = int(p[1:])
            elif p.startswith("X"):
                cur_x = int(p[1:])
            elif p.startswith("K"):
                has_k = True
                v = p[1:]
                if v.startswith('"') and v.endswith('"'):
                    v = v[1:-1]
                k_val = v
        if has_k:
            if cur_y == 1:
                headers[cur_x] = k_val
            else:
                rows.setdefault(cur_y, {})[headers.get(cur_x, f"c{cur_x}")] = k_val
    out = {}
    for r in rows.values():
        uid = (
            r.get("unitBalanceID")
            or r.get("unitWeapID")
            or r.get("unitID")
            or r.get("unitAbilID")
            or r.get("unitUIID")
        )
        if uid:
            out[uid] = r
    return out


def parse_ini_sections(txt):
    out = {}
    cur = None
    for ln in txt.splitlines():
        ln = ln.strip()
        if not ln or ln.startswith("//"):
            continue
        if ln.startswith("[") and ln.endswith("]"):
            cur = ln[1:-1]
            out.setdefault(cur, {})
        elif cur and "=" in ln:
            k, v = ln.split("=", 1)
            out[cur][k.strip()] = v.strip().strip('"')
    return out


def to_float(v, default=0.0):
    if v is None or v in ("", "-", "_"):
        return default
    try:
        return float(v)
    except ValueError:
        return default


def to_int(v, default=0):
    if v is None or v in ("", "-", "_"):
        return default
    try:
        return int(float(v))
    except ValueError:
        return default


def load_all_slk_and_txt():
    slk_specs = [
        ("bal", r"Units\UnitBalance.slk", "Units_UnitBalance.slk"),
        ("weap", r"Units\UnitWeapons.slk", "Units_UnitWeapons.slk"),
        ("data", r"Units\UnitData.slk", "Units_UnitData.slk"),
        ("abil", r"Units\UnitAbilities.slk", "Units_UnitAbilities.slk"),
        ("ui", r"Units\UnitUI.slk", "Units_UnitUI.slk"),
    ]
    merged = {k: {} for k, _, _ in slk_specs}
    func_txt = {}
    str_txt = {}

    for lp in MPQ_LAYERS:
        mpq = FastMpq(lp)
        for k, in_mpq, _ in slk_specs:
            raw = mpq.read(in_mpq)
            if raw:
                for uid, row in parse_slk(raw).items():
                    merged[k].setdefault(uid, {}).update(row)
        for race in ("Human", "Orc", "NightElf", "Undead", "Neutral", "Campaign"):
            for suffix, dst in (("UnitFunc.txt", func_txt), ("UnitStrings.txt", str_txt)):
                raw = mpq.read(f"Units\\{race}{suffix}")
                if raw:
                    for sec, kv in parse_ini_sections(raw.decode("utf-8", errors="replace")).items():
                        dst.setdefault(sec, {}).update(kv)
        mpq.close()

    # Map layer (DotA 6.83d) overrides everything
    for k, _, map_fn in slk_specs:
        raw = open(os.path.join(MAP_DIR, map_fn), "rb").read()
        for uid, row in parse_slk(raw).items():
            merged[k].setdefault(uid, {}).update(row)
    for fn in glob.glob(os.path.join(MAP_DIR, "Units_*UnitFunc.txt")):
        for sec, kv in parse_ini_sections(open(fn, "r", encoding="utf-8", errors="replace").read()).items():
            func_txt.setdefault(sec, {}).update(kv)
    for fn in glob.glob(os.path.join(MAP_DIR, "Units_*UnitStrings.txt")):
        for sec, kv in parse_ini_sections(open(fn, "r", encoding="utf-8", errors="replace").read()).items():
            str_txt.setdefault(sec, {}).update(kv)

    return merged, func_txt, str_txt


def dmg_mult_vs_medium(atk_type):
    # From DotA 6.83d war3mapMisc.txt (DamageBonus* vs Medium armor = index 1)
    # Normal: 1.50, Pierce: 0.75, Siege: 0.50, Magic: 1.00, Chaos: 1.00, Hero: 1.00
    t = (atk_type or "").lower()
    if t == "normal":
        return 1.50
    if t == "pierce":
        return 0.75
    if t == "siege":
        return 0.50
    return 1.00


def build_unit_record(uid, M, func_txt, str_txt, extra=None):
    b = M["bal"].get(uid, {})
    w = M["weap"].get(uid, {})
    d = M["data"].get(uid, {})
    ab = M["abil"].get(uid, {})
    f = func_txt.get(uid, {})
    s = str_txt.get(uid, {})

    weaps_on = to_int(w.get("weapsOn"), 0)
    # Active primary weapon index: if weapsOn==2 use slot 2; otherwise slot 1 (if weapsOn in (1,3))
    slot = "2" if weaps_on == 2 else "1"
    slk_acq = to_float(w.get("acquire"), 0.0)
    slk_rng = to_float(w.get(f"rangeN{slot}"), 0.0)
    rng_buff = to_float(w.get(f"RngBuff{slot}"), 250.0) if weaps_on > 0 else 0.0
    weap_tp = w.get(f"weapTp{slot}", "")
    atk_type = w.get(f"atkType{slot}", "")
    targs = w.get(f"targs{slot}", "")
    cool = to_float(w.get(f"cool{slot}"), 0.0)
    dmgpt = to_float(w.get(f"dmgpt{slot}"), 0.0)
    backsw = to_float(w.get(f"backSw{slot}"), 0.0)
    dice = to_int(w.get(f"dice{slot}"), 0)
    sides = to_int(w.get(f"sides{slot}"), 0)
    dmgplus = to_int(w.get(f"dmgplus{slot}"), 0)
    dmg_min = dmgplus + dice if weaps_on > 0 else 0
    dmg_max = dmgplus + dice * sides if weaps_on > 0 else 0

    # Missile speed from *UnitFunc.txt (Missilespeed=v1,v2)
    ms_raw = f.get("Missilespeed", "")
    ms_parts = [x.strip() for x in ms_raw.split(",") if x.strip()]
    if weaps_on == 2 and len(ms_parts) >= 2:
        missile_spd = to_int(ms_parts[1], 0)
    elif ms_parts:
        missile_spd = to_int(ms_parts[0], 0)
    else:
        missile_spd = 0

    # Engine CAbilityAttack::InitWeapon (1.27: 0x47F60C..0x47F659) clamps weaponRange to acquireRange when rangeN > acquire!
    eff_rng = min(slk_rng, slk_acq) if (weaps_on > 0 and slk_acq > 0.0 and slk_rng > slk_acq) else slk_rng
    range_clamped = bool(weaps_on > 0 and slk_acq > 0.0 and slk_rng > slk_acq + 0.001)

    coll = to_float(b.get("collision"), 0.0)
    spd = to_float(b.get("spd"), 0.0)
    hp = to_int(b.get("HP"), 0)
    armor = to_float(b.get("def"), 0.0)
    def_type = b.get("defType", "")
    sight_day = to_int(b.get("sight"), 0)
    sight_night = to_int(b.get("nsight"), 0)
    unit_type = b.get("type", "")
    can_sleep = to_int(d.get("canSleep"), 0)
    movetp = d.get("movetp", "")
    targ_type = d.get("targType", "")
    turn_rate = to_float(d.get("turnRate"), 0.0)
    prio = to_int(d.get("prio"), 0)

    is_ranged = weaps_on > 0 and (weap_tp.lower() != "normal" or eff_rng >= 200.0)
    mult_med = dmg_mult_vs_medium(atk_type)

    rec = {
        "id": uid,
        "name_en": s.get("Name", ""),
        "weapsOn": weaps_on,
        "active_weapon_slot": int(slot) if weaps_on > 0 else 0,
        "attack_mode": "none" if weaps_on == 0 else ("ranged" if is_ranged else "melee"),
        "weapTp": weap_tp,
        "atkType": atk_type,
        "targs": targs,
        "slk_acquire": slk_acq,
        "slk_range": slk_rng,
        "effective_attack_range": eff_rng,
        "range_clamped_by_acquire": range_clamped,
        "range_buff": rng_buff,
        "collision": coll,
        "spd_base": spd,
        "hp": hp,
        "armor": armor,
        "defType": def_type,
        "sight_day": sight_day,
        "sight_night": sight_night,
        "canSleep": bool(can_sleep),
        "movetp": movetp,
        "targType": targ_type,
        "unit_type": unit_type,
        "turnRate": turn_rate,
        "prio": prio,
        "cool": cool,
        "dmgpt": dmgpt,
        "backSw": backsw,
        "missile_speed": missile_spd,
        "dmg_min": dmg_min,
        "dmg_max": dmg_max,
        "dmg_vs_ground_courier_min": round(dmg_min * mult_med, 1),
        "dmg_vs_ground_courier_max": round(dmg_max * mult_med, 1),
        "abilList": ab.get("abilList", ""),
        # Engine-derived center-to-center thresholds:
        # Auto-acquire (EnumUnitsInRange): d_center <= acquire + target.collision
        "aggro_dist_vs_ground_courier_c2c": round(slk_acq + 16.0, 1) if weaps_on > 0 else 0.0,
        "aggro_dist_vs_flying_courier_c2c": round(slk_acq + 8.0, 1) if weaps_on > 0 else 0.0,
        "aggro_dist_vs_hero_c2c": round(slk_acq + 24.0, 1) if weaps_on > 0 else 0.0,
        # Weapon swing start (0x03E3A0): d_center <= max(effective_range, 32) + attacker.coll + target.coll
        "hit_start_vs_ground_courier_c2c": round(max(eff_rng, 32.0) + coll + 16.0, 1) if weaps_on > 0 else 0.0,
        "hit_start_vs_hero_c2c": round(max(eff_rng, 32.0) + coll + 24.0, 1) if weaps_on > 0 else 0.0,
        # Melee/ranged swing completion motion buffer (+ RngBuff1)
        "hit_finish_vs_ground_courier_c2c": round(max(eff_rng, 32.0) + coll + 16.0 + rng_buff, 1) if weaps_on > 0 else 0.0,
    }
    if extra:
        rec.update(extra)
    return rec


def verify_flyby_tree_los():
    """Verify War3 tree line-of-sight occlusion along the 2026-11-29 F5 (229) & E5 (~230) fly-by segments."""
    sys.path.insert(0, r"D:\Qt\workspace\War3Analysis\artifacts\stealth-rune-route")
    try:
        from analyze_stealth_routes import DotaMap
    except Exception as e:
        return {"error": str(e)}

    dm = DotaMap()
    # Test segments:
    # 1) F5 spawn (-416, -3584): compare open NE mouth route vs north-edge chord at d=229
    # 2) E5 spawn (3072, -3712): compare open SW route vs south/west tree-grazing chord at d=230
    def analyze_chord(name, sx, sy, ax, ay, bx, by, spd=350.0, acq_r=316.0):
        dist_ab = math.hypot(bx - ax, by - ay)
        steps = max(20, int(dist_ab / 8.0))
        in_acq = 0
        in_acq_los = 0
        max_contig_los = 0
        cur_contig = 0
        min_d = 1e9
        min_d_los = 1e9
        for i in range(steps + 1):
            t = i / steps
            x = ax + (bx - ax) * t
            y = ay + (by - ay) * t
            d = math.hypot(x - sx, y - sy)
            min_d = min(min_d, d)
            vis, _ = dm.has_los(sx, sy, x, y, 800.0)
            if d <= acq_r:
                in_acq += 1
                if vis:
                    in_acq_los += 1
                    cur_contig += 1
                    max_contig_los = max(max_contig_los, cur_contig)
                    min_d_los = min(min_d_los, d)
                else:
                    cur_contig = 0
            else:
                cur_contig = 0
        dt_step = (dist_ab / steps) / spd
        return {
            "name": name,
            "spawn": [sx, sy],
            "segment": [[ax, ay], [bx, by]],
            "min_dist_to_spawn": round(min_d, 1),
            "min_los_dist_to_spawn": round(min_d_los, 1) if min_d_los < 1e8 else None,
            "time_in_316_sec": round(in_acq * dt_step, 3),
            "time_in_316_with_los_sec": round(in_acq_los * dt_step, 3),
            "max_continuous_los_in_316_sec": round(max_contig_los * dt_step, 3),
        }

    # Check both open NE mouth and north-edge chords around F5, and SW/SE around E5
    return {
        "F5_north_edge_chord": analyze_chord("F5 north-edge chord (behind trees)", -416, -3584, 240, -3152, -560, -3184),
        "F5_open_NE_mouth": analyze_chord("F5 open NE mouth (P->E)", -416, -3584, 240, -3152, -190, -3470),
        "E5_south_tree_chord": analyze_chord("E5 south chord", 3072, -3712, 2544, -4240, 3344, -4048),
        "E5_open_SW_mouth": analyze_chord("E5 open SW mouth", 3072, -3712, 2544, -4240, 2944, -3952),
    }


def main():
    M, func_txt, str_txt = load_all_slk_and_txt()
    rvas = json.load(open(RVAS_JSON, "r", encoding="utf-8"))

    # Discover Fountains & Super/Mega Lane Creeps & Flying Couriers dynamically from merged SLKs/Strings
    fountains = []
    flying_couriers = []
    lane_upgraded = []
    for uid, b in M["bal"].items():
        s = str_txt.get(uid, {})
        nm = s.get("Name", "")
        low = nm.lower()
        w = M["weap"].get(uid, {})
        d = M["data"].get(uid, {})
        if ("fountain" in low or "生命之泉" in nm) and to_int(w.get("weapsOn"), 0) > 0:
            fountains.append(uid)
        if d.get("movetp") == "fly" and to_int(w.get("weapsOn"), 0) == 0 and to_int(b.get("HP"), 0) == 150 and to_float(b.get("spd"), 0) >= 350.0:
            flying_couriers.append(uid)
        if to_float(b.get("spd"), 0) == 325.0 and to_int(b.get("sight"), 0) == 850 and to_int(w.get("weapsOn"), 0) > 0:
            lane_upgraded.append(uid)

    # Also check any fountain by weap range >= 750 & cool <= 0.25 (DotA Fountain has ~0.15s BAT & 800/1100 range!)
    for uid, w in M["weap"].items():
        if to_int(w.get("weapsOn"), 0) > 0:
            c1 = to_float(w.get("cool1"), 99.0)
            c2 = to_float(w.get("cool2"), 99.0)
            r1 = to_float(w.get("rangeN1"), 0.0)
            r2 = to_float(w.get("rangeN2"), 0.0)
            if (c1 <= 0.25 and r1 >= 700) or (c2 <= 0.25 and r2 >= 700):
                if uid not in fountains:
                    fountains.append(uid)

    print("Discovered fountains:", [(u, str_txt.get(u, {}).get("Name")) for u in fountains])
    print("Discovered flying_couriers:", flying_couriers[:20], "count=", len(flying_couriers))
    print("Discovered lane creeps (spd=325):", sorted(lane_upgraded))

    # 36 Neutral Camp Creeps metadata (Chinese name, tier, aura effective speed)
    neutral_meta = [
        ("nkob", "狗头人", "小", 302.4),
        ("nkot", "狗头人隧道工", "小", 302.4),
        ("nkol", "狗头人工头", "小", 369.6),
        ("npfl", "魔能野兽", "小", 350.0),
        ("ngh1", "鬼魂", "小", 320.0),
        ("ngns", "豺狼刺客", "小", 270.0),
        ("nftb", "森林巨魔狂战士", "小", 270.0),
        ("nfsh", "森林巨魔牧师", "小", 290.0),
        ("n0HW", "鹰身女妖侦察者", "小", 280.0),
        ("n0HX", "鹰身女妖风暴巫师", "小", 310.0),
        ("n026", "泥土傀儡", "中", 270.0),
        ("nogm", "食人魔拳手", "中", 270.0),
        ("nomg", "食人魔魔法师", "中", 270.0),
        ("nwlg", "巨狼", "中", 350.0),
        ("n00S", "头狼", "中", 350.0),
        ("nsat", "萨特欺诈者", "中/大", 330.0),
        ("nstl", "萨特窃魂者", "中/大", 270.0),
        ("ncen", "半人马先行者", "中/大", 350.0),
        ("ncnk", "半人马可汗", "中/大", 320.0),
        ("nfpc", "极地熊怪勇士", "大", 320.0),
        ("nfpu", "极地熊怪乌尔萨战士", "大", 320.0),
        ("nsth", "萨特地狱使者", "大", 290.0),
        ("nowb", "枭兽", "大", 300.0),
        ("nowe", "暴怒的枭兽", "大", 320.0),
        ("ndtr", "黑暗巨魔", "大", 270.0),
        ("ndtw", "黑暗巨魔首领", "大", 320.0),
        ("njg1", "丛林捕猎者", "远古", 320.0),
        ("njga", "丛林捕猎者长老", "远古", 320.0),
        ("nbds", "蓝龙人巫师", "远古", 270.0),
        ("nbdo", "蓝龙人监工", "远古", 300.0),
        ("nbdk", "黑蜉蝣", "远古", 350.0),
        ("nbwm", "黑龙", "远古", 300.0),
        ("ngst", "岩石傀儡", "远古", 270.0),
        ("nggr", "宝石傀儡", "远古", 270.0),
        ("n0LD", "雷霆蜥蜴（小）", "远古", 270.0),
        ("n0LC", "雷霆蜥蜴（大）", "远古", 270.0),
    ]

    neutral_creeps = []
    for uid, cn, tier, spd_eff in neutral_meta:
        rec = build_unit_record(uid, M, func_txt, str_txt, {
            "name_cn": cn,
            "camp_tier": tier,
            "spd_effective_with_camp_aura": spd_eff,
            "leash_guard_distance": 600.0,
            "leash_max_guard_distance": 600.0,
            "leash_return_time_sec": 3.0,
            "camp_call_for_help_radius": 600.0,
            "aggro_ground_courier_day": True,
            "aggro_ground_courier_night_idle": (not bool(to_int(M["data"].get(uid, {}).get("canSleep"), 0))),
            "aggro_flying_courier_idle": False,
            "aggro_flying_courier_provoked_3s": ("air" in (M["weap"].get(uid, {}).get("targs1", "").lower())),
        })
        neutral_creeps.append(rec)

    roshan = build_unit_record("n00L", M, func_txt, str_txt, {
        "name_cn": "肉山 (Roshan)",
        "camp_tier": "Boss",
        "aggro_ground_courier_day": True,
        "aggro_ground_courier_night_idle": True,
        "aggro_flying_courier_idle": False,
        "note": "永不睡觉；巢穴边界由地图脚本强制拉回（不离开肉山坑）",
    })

    tower_meta = [
        ("e00R", "近卫一塔 (T1)", "Sentinel", "T1"),
        ("e011", "近卫二塔 (T2)", "Sentinel", "T2"),
        ("e00S", "近卫三塔 (T3)", "Sentinel", "T3"),
        ("e019", "近卫四塔/基地塔 (T4)", "Sentinel", "T4"),
        ("u00M", "天灾一塔 (T1)", "Scourge", "T1"),
        ("u00D", "天灾二塔 (T2)", "Scourge", "T2"),
        ("u00N", "天灾三塔 (T3)", "Scourge", "T3"),
        ("u00T", "天灾四塔/基地塔 (T4)", "Scourge", "T4"),
    ]
    towers = [
        build_unit_record(uid, M, func_txt, str_txt, {
            "name_cn": cn,
            "faction": fac,
            "tier": tier,
            "attacks_ground_courier": True,
            "attacks_flying_courier": True,
            "call_for_help_radius": 600.0,
            "priority_note": "武装敌军攻击友军/塔 > 射程内武装小兵/英雄 > 无武装信使（无武装目标缺 0x400000 威胁位）",
        })
        for uid, cn, fac, tier in tower_meta
    ]

    fountain_recs = [
        build_unit_record(uid, M, func_txt, str_txt, {
            "name_cn": "近卫泉水" if uid.startswith("e") else ("天灾泉水" if uid.startswith("u") else "泉水"),
            "attacks_ground_courier": True,
            "attacks_flying_courier": True,
        })
        for uid in sorted(set(fountains))
    ]

    lane_meta = [
        ("esen", "近卫近战兵（普通）", "Sentinel", "melee", "normal"),
        ("edry", "近卫远程兵（普通）", "Sentinel", "ranged", "normal"),
        ("ebal", "近卫攻城车（普通）", "Sentinel", "siege", "normal"),
        ("ugho", "天灾近战兵（普通）", "Scourge", "melee", "normal"),
        ("unec", "天灾远程兵（普通）", "Scourge", "ranged", "normal"),
        ("umtw", "天灾攻城车（普通）", "Scourge", "siege", "normal"),
    ]
    known_lane = {x[0] for x in lane_meta}
    for uid in sorted(lane_upgraded):
        if uid not in known_lane:
            fac = "Sentinel" if uid.startswith("e") else "Scourge"
            w = M["weap"].get(uid, {})
            r1 = to_float(w.get("rangeN1"), 0.0)
            role = "siege" if r1 >= 600 else ("ranged" if r1 >= 300 else "melee")
            lane_meta.append((uid, f"{'近卫' if fac=='Sentinel' else '天灾'}{role}升级兵 ({uid})", fac, role, "super_or_mega"))

    lane_creeps = [
        build_unit_record(uid, M, func_txt, str_txt, {
            "name_cn": cn,
            "faction": fac,
            "role": role,
            "upgrade_tier": utier,
            "hero_aggro_script_radius": 0.0 if role == "siege" else 500.0,
            "hero_aggro_script_duration_sec": 0.0 if role == "siege" else 2.0,
            "attacks_ground_courier": True,
            "attacks_flying_courier": (role == "ranged"),
        })
        for uid, cn, fac, role, utier in lane_meta
    ]

    ground_courier_skins = [
        "n00I", "n00M", "n021", "n022", "n023", "n024", "n025",
        "n0HV", "n0KY", "n0KZ", "n0L0", "n0L1", "n0LE", "n0LS", "n0M4",
    ]
    targets = {
        "ground_courier": build_unit_record("n00I", M, func_txt, str_txt, {
            "name_cn": "动物信使（地面小鸡）",
            "all_skin_ids": ground_courier_skins,
            "spd_with_boots": 400.0,
            "spd_with_tranquils": 440.0,
            "turn_180_sec_approx": 0.19,
        }),
        "flying_courier": build_unit_record("e01H" if "e01H" in M["bal"] else (flying_couriers[0] if flying_couriers else "e01H"), M, func_txt, str_txt, {
            "name_cn": "飞行信使",
            "discovered_flying_ids": sorted(set(flying_couriers)),
            "immune_to_idle_neutral_aggro": True,
            "immune_reason": "game.dll CanAcquireTarget (1.27: 0x47841C): owner>=12 && target.isFlying(flags_5C&0x20000000) && !target.hasWeapon && !timer_3D8 -> return 0",
        }),
        "observer_ward": build_unit_record("o004", M, func_txt, str_txt, {"name_cn": "侦察守卫（假眼）"}),
        "sentry_ward": build_unit_record("oeye", M, func_txt, str_txt, {"name_cn": "岗哨守卫（真眼）"}),
        "hero_axe": build_unit_record("Opgh", M, func_txt, str_txt, {"name_cn": "斧王 (示例英雄)"}),
        "hero_cm": build_unit_record("Hjai", M, func_txt, str_txt, {"name_cn": "水晶室女 (示例英雄)"}),
    }

    los_check = verify_flyby_tree_los()
    print("LOS check:", json.dumps(los_check, ensure_ascii=False))

    out = {
        "schema_version": "1.0",
        "map_version": "DotA v6.83d",
        "engine_versions_covered": [v["version"] for v in rvas["versions"]],
        "engine_mechanics": {
            "idle_acquire_scan_interval_sec": 0.50,
            "idle_acquire_initial_phase": "Uniform(0, 0.50s) via RNG stream 2",
            "engaged_rescan_interval_sec": 1.00,
            "engaged_rescan_radius_formula": "max(0.5 * acquireRange, effectiveWeaponRange)",
            "reaction_delay_sec": "Uniform(0, 0.25s) via RNG stream 9 (MiscData.txt ReactionDelay=0.25)",
            "combat_alert_timer_sec": 3.0,
            "auto_acquire_distance_formula": "centerDist(attacker, target) <= acquireRange + target.collision (requires IsUnitVisible LOS)",
            "weapon_attack_start_formula": "centerDist(attacker, target) <= max(min(SLK_rangeN, acquireRange), 32.0) + attacker.collision + target.collision",
            "weapon_swing_finish_formula": "hit_start_dist + RngBuff (250.0) once 0xD01B1 dmgpt windup starts",
            "range_clamp_rule": "CAbilityAttack::InitWeapon (1.27: 0x47F60C..0x47F659) clamps weapon->range = acquireRange whenever SLK rangeN > acquireRange",
            "neutral_unarmed_air_immunity": "owner >= 12 ignores flying (flags_5C & 0x20000000) unarmed (!(flags_20 & 0x200)) targets unless combat timer_3D8 (3.0s) is active",
            "sleep_rule": "CAbilitySleepAlways ('Asla') increments CAbilityAttack+0x220 disable counter; proximity cannot wake sleeping creeps; only damage or camp-ally rally (0x47A160) wakes them",
        },
        "gameplay_constants": {
            "GuardDistance": {"stock": 600, "dota_683d": 600},
            "MaxGuardDistance": {"stock": 1000, "dota_683d": 600},
            "GuardReturnTime": {"stock": 5.0, "dota_683d": 3.0},
            "CreepCallForHelp": {"stock": 600, "dota_683d": 600},
            "CallForHelp": {"stock": 600, "dota_683d": 600},
            "CallForHelpCooldown": {"engine_const": 0.50},
            "CreepCampPathingCellDistance": {"stock": 26, "world_units": 832},
            "ReactionDelay": {"stock": 0.25, "dota_683d": 0.25},
            "AttackNotifyRange": {"stock": 1250, "dota_683d": 1000, "effect": "UI minimap alert only (NOT creep aggro)"},
            "DotA_CH2_LaneHeroAggroRadius": 500,
            "DotA_CH2_LaneHeroAggroDurationSec": 2.0,
        },
        "gamedll_rvas_ref": "gamedll_aggro_rvas.json",
        "reference_targets": targets,
        "neutral_creeps": neutral_creeps,
        "roshan": roshan,
        "towers": towers,
        "fountains": fountain_recs,
        "lane_creeps": lane_creeps,
        "flyby_los_verification": los_check,
    }

    with open(OUT_JSON, "w", encoding="utf-8") as f:
        json.dump(out, f, indent=2, ensure_ascii=False)
    print(f"Wrote {OUT_JSON}: {len(neutral_creeps)} neutrals, {len(towers)} towers, {len(fountain_recs)} fountains, {len(lane_creeps)} lane creeps")


if __name__ == "__main__":
    main()
