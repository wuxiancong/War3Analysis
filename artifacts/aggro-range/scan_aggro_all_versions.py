"""Scan all 11 Warcraft III game.dll versions (1.0.17.5988 .. 1.27.0.52240)
for CAbilityAttack & CUnit aggro/target-acquisition RVAs and string xrefs.

Outputs: D:\\Qt\\workspace\\War3Analysis\\artifacts\\aggro-range\\gamedll_aggro_rvas.json
Pure Python stdlib (no pefile/capstone dependency; safe on 32-bit Python).
"""
import glob
import json
import os
import struct

VERSIONS_DIR = r"D:\Qt\workspace\War3Launcher\versions"
OUT_JSON = r"D:\Qt\workspace\War3Analysis\artifacts\aggro-range\gamedll_aggro_rvas.json"


def load_pe(path):
    with open(path, "rb") as f:
        data = f.read()
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    opt = struct.unpack_from("<H", data, pe + 20)[0]
    image_base = struct.unpack_from("<I", data, pe + 24 + 28)[0]
    secs = []
    so = pe + 24 + opt
    for i in range(nsec):
        nm, vs, va, rs, rp = struct.unpack_from("<8sIIII", data, so + i * 40)
        secs.append((nm.rstrip(b"\x00").decode("ascii", "replace"), va, vs, rp, rs))
    return data, image_base, secs


def rva_of_file_off(off, secs):
    for _, va, vs, rp, rs in secs:
        if rp <= off < rp + rs:
            return va + (off - rp)
    return None


def find_string_xrefs(data, ib, secs, txt, t_va, s_bytes):
    """Find all `push <va>` (0x68 <imm32>) xrefs in .text to exact null-terminated string."""
    s_vas = []
    pos = 0
    while True:
        idx = data.find(s_bytes, pos)
        if idx < 0:
            break
        if idx == 0 or data[idx - 1] == 0:
            rva = rva_of_file_off(idx, secs)
            if rva is not None:
                s_vas.append(ib + rva)
        pos = idx + 1
    xrefs = []
    for sva in s_vas:
        pat = b"\x68" + struct.pack("<I", sva)
        p2 = 0
        while True:
            ix = txt.find(pat, p2)
            if ix < 0:
                break
            xrefs.append(t_va + ix)
            p2 = ix + 1
    return sorted(set(xrefs))


def find_enclosing_func_start(txt, t_va, rva, max_back=0x1400):
    """Walk backwards from rva in .text to find the function prologue after CC/90 padding."""
    off = rva - t_va
    start_min = max(0, off - max_back)
    for i in range(off, start_min, -1):
        if i == 0:
            return t_va
        prev = txt[i - 1]
        if prev in (0xCC, 0x90):
            # Guard against FF 90 xx xx xx xx (`call dword ptr [eax+disp32]`)
            if prev == 0x90 and i >= 2 and txt[i - 2] == 0xFF:
                continue
            is_pad = (
                (i >= 2 and txt[i - 2] in (0xCC, 0x90))
                or (prev == 0xCC and ((t_va + i) & 0xF) == 0)
                or (i >= 2 and txt[i - 2] == 0xC3)
                or (i >= 4 and txt[i - 4] == 0xC2 and txt[i - 2] == 0x00)
            )
            if is_pad and txt[i] not in (0xCC, 0x90):
                b0, b1 = txt[i], txt[i + 1] if i + 1 < len(txt) else 0
                if (
                    (b0 == 0x55 and b1 == 0x8B)
                    or (b0 == 0x6A and b1 == 0xFF)
                    or (b0 in (0x83, 0x81) and b1 == 0xEC)
                    or b0 in (0x51, 0x53, 0x56, 0x57, 0x8B, 0xA1, 0xB8, 0x33, 0xF6, 0xF7, 0x64, 0x8D)
                ):
                    return t_va + i
    return None


def find_all_bytes(txt, t_va, pat):
    res = []
    pos = 0
    while True:
        ix = txt.find(pat, pos)
        if ix < 0:
            break
        res.append(t_va + ix)
        pos = ix + 1
    return res


def find_jass_native_rva(data, ib, secs, txt, t_va, name_bytes):
    """Find JASS native registration via closest .text imm32 near reference to name_bytes."""
    s_vas = []
    pos = 0
    while True:
        idx = data.find(name_bytes, pos)
        if idx < 0:
            break
        if idx == 0 or data[idx - 1] == 0:
            rva = rva_of_file_off(idx, secs)
            if rva is not None:
                s_vas.append(ib + rva)
        pos = idx + 1
    for sva in s_vas:
        packed = struct.pack("<I", sva)
        p2 = 0
        while True:
            ix = txt.find(packed, p2)
            if ix < 0:
                break
            w0 = max(0, ix - 16)
            w1 = min(len(txt), ix + 20)
            win = txt[w0:w1]
            cands = []
            for j in range(len(win) - 5):
                op = win[j]
                if op in (0x68, 0xBA, 0xB9, 0xB8, 0xBB, 0xBE, 0xBF):
                    val = struct.unpack_from("<I", win, j + 1)[0]
                    if val != sva and ib + t_va <= val < ib + t_va + len(txt):
                        dist = abs((w0 + j + 1) - ix)
                        cands.append((dist, val - ib))
            if cands:
                cands.sort()
                return cands[0][1]
            p2 = ix + 1
    return None


def scan_version(dll_path):
    ver = os.path.basename(os.path.dirname(dll_path))
    data, ib, secs = load_pe(dll_path)
    txt_sec = [s for s in secs if s[0] == ".text"][0]
    t_va, t_vs, t_rp, t_rs = txt_sec[1:]
    txt = data[t_rp: t_rp + t_rs]

    # 1. String xrefs
    str_keys = [
        "GuardDistance",
        "MaxGuardDistance",
        "GuardReturnTime",
        "CreepCallForHelp",
        "CallForHelp",
        "ReactionDelay",
        "AttackNotifyRange",
    ]
    xrefs = {
        k: find_string_xrefs(data, ib, secs, txt, t_va, (k + "\x00").encode("ascii"))
        for k in str_keys
    }

    # 2. Identify core functions from xrefs & unique event/fourcc signatures
    # Note: In 1.22..1.26, there is a small static getter/init block at 0xC4xxx (1.22~1.26)
    # and the real usage in CAbilityAttack methods at 0xC8xxx..0xD1xxx.
    # Pick the largest/non-getter xref for each CAbilityAttack method.
    def pick_func_from_xrefs(xlist, prefer_last=True):
        if not xlist:
            return None, None
        chosen = xlist[-1] if prefer_last else xlist[0]
        fn = find_enclosing_func_start(txt, t_va, chosen)
        return fn, chosen

    # GuardDistance: in 1.27 two xrefs (0x47b8a2 getter, 0x47f3d5 InitWeapon); in 1.22~1.26 (0xc4xxx, 0xd0xxx/0xd1xxx); in 1.17~1.21 (0x54bxxx/0x550xxx)
    init_weapon_fn, init_weapon_xr = pick_func_from_xrefs(xrefs["GuardDistance"], prefer_last=True)

    # MaxGuardDistance: in 1.27 (0x476039 AcquireTarget, 0x47caa2 getter) -> prefer_last=False for 1.27, prefer_last=True for 1.22~1.26!
    if ver.startswith("1.27"):
        acq_target_fn, acq_target_xr = pick_func_from_xrefs(xrefs["MaxGuardDistance"], prefer_last=False)
        guard_ret_fn, guard_ret_xr = pick_func_from_xrefs(xrefs["GuardReturnTime"], prefer_last=False)
        reaction_fn, reaction_xr = pick_func_from_xrefs(xrefs["ReactionDelay"], prefer_last=True)
    else:
        acq_target_fn, acq_target_xr = pick_func_from_xrefs(xrefs["MaxGuardDistance"], prefer_last=True)
        guard_ret_fn, guard_ret_xr = pick_func_from_xrefs(xrefs["GuardReturnTime"], prefer_last=True)
        reaction_fn, reaction_xr = pick_func_from_xrefs(xrefs["ReactionDelay"], prefer_last=True)

    # CreepCallForHelp: GetCallForHelpRange is the xref that has CallForHelp within +/- 0x80 bytes!
    cfh_range_fn, cfh_range_xr = None, None
    for xr in xrefs["CreepCallForHelp"]:
        if any(abs(xr - cx) < 0x80 for cx in xrefs["CallForHelp"]):
            cfh_range_xr = xr
            cfh_range_fn = find_enclosing_func_start(txt, t_va, xr)
            break
    if cfh_range_fn is None:
        cfh_range_fn, cfh_range_xr = pick_func_from_xrefs(xrefs["CreepCallForHelp"], prefer_last=True)

    # IssueCallForHelp: anchored by event 0xD01B3 (B3 01 0D 00) near CallForHelp / CUnit
    d01b3_hits = find_all_bytes(txt, t_va, b"\xB3\x01\x0D\x00")
    issue_cfh_fn = None
    for h in d01b3_hits:
        fn = find_enclosing_func_start(txt, t_va, h)
        if fn and cfh_range_fn and abs(fn - cfh_range_fn) < 0x40000:
            issue_cfh_fn = fn
            break

    # OnAcquireTimer: anchored by event 0xD01C1 (C1 01 0D 00) inside CAbilityAttack!
    d01c1_hits = find_all_bytes(txt, t_va, b"\xC1\x01\x0D\x00")
    on_acq_timer_funcs = sorted(set(
        fn for h in d01c1_hits
        for fn in [find_enclosing_func_start(txt, t_va, h)]
        if fn is not None and acq_target_fn and abs(fn - acq_target_fn) < 0x20000
    ))

    # ComputeTargetPriority: uniquely anchored by 'osp1' (31 70 73 6F) + 'osp2' (32 70 73 6F) within 0x20 bytes!
    osp1_hits = find_all_bytes(txt, t_va, b"1pso")
    prio_fn = None
    for h in osp1_hits:
        off = h - t_va
        if b"2pso" in txt[off: off + 0x30]:
            prio_fn = find_enclosing_func_start(txt, t_va, h, max_back=0x1800)
            break

    # RallyAndWakeCampAllies: uniquely anchored by `push 8Ah` (68 8A 00 00 00) + `cmp eax, 2Eh` (83 F8 2E) inside CAbilityAttack
    p8a_hits = find_all_bytes(txt, t_va, b"\x68\x8A\x00\x00\x00")
    wake_allies_fn = None
    for h in p8a_hits:
        if acq_target_fn and abs(h - acq_target_fn) < 0x20000:
            off = h - t_va
            if b"\x83\xF8\x2E" in txt[off: off + 0x20]:
                wake_allies_fn = find_enclosing_func_start(txt, t_va, h, max_back=0x300)
                break

    # CanAcquireTarget: anchored by `test [reg+20h], 200h` (00 02 00 00) OR `test byte [reg+21h], 2` (F6 46 21 02 / F6 47 21 02) preceded by `cmp eax, 0Ch` (83 F8 0C) inside CAbilityAttack
    can_acq_fn = None
    for pat in (b"\x00\x02\x00\x00", b"\xF6\x46\x21\x02", b"\xF6\x47\x21\x02", b"\xF6\x43\x21\x02", b"\xF6\x45\x21\x02"):
        for h in find_all_bytes(txt, t_va, pat):
            if acq_target_fn and abs(h - acq_target_fn) < 0x20000:
                off = h - t_va
                win = txt[max(0, off - 0xA0): off]
                if b"\x83\xF8\x0C" in win:
                    can_acq_fn = find_enclosing_func_start(txt, t_va, h, max_back=0x400)
                    break
        if can_acq_fn:
            break
    # Fallback for 1.0.17~1.21.0: `test byte [reg+60h], 1` (F6 46 60 01 / F6 47 60 01) + `83 F8 0C` within +0xC0 bytes inside CAbilityAttack
    if not can_acq_fn:
        for pat in (b"\xF6\x46\x60\x01", b"\xF6\x47\x60\x01", b"\xF6\x43\x60\x01"):
            for h in find_all_bytes(txt, t_va, pat):
                if acq_target_fn and abs(h - acq_target_fn) < 0x20000:
                    off = h - t_va
                    win = txt[off: min(len(txt), off + 0xE0)]
                    if b"\x83\xF8\x0C" in win:
                        can_acq_fn = find_enclosing_func_start(txt, t_va, h, max_back=0x300)
                        break
            if can_acq_fn:
                break

    # AttackNotifyRange UI function (proves UI-only)
    atk_notify_fn, atk_notify_xr = pick_func_from_xrefs(xrefs["AttackNotifyRange"], prefer_last=False)

    # JASS GetUnitAcquireRange native registration
    get_acq_native = find_jass_native_rva(data, ib, secs, txt, t_va, b"GetUnitAcquireRange\x00")

    def hx(v):
        return f"0x{v:X}" if v is not None else None

    return {
        "version": ver,
        "image_base": hx(ib),
        "string_xrefs": {k: [hx(x) for x in v] for k, v in xrefs.items()},
        "functions": {
            "CAbilityAttack_InitWeapon_RangeClamp": hx(init_weapon_fn),
            "CAbilityAttack_AcquireTarget": hx(acq_target_fn),
            "CAbilityAttack_OnAcquireTimer_0xD01C1_funcs": [hx(x) for x in on_acq_timer_funcs],
            "CAbilityAttack_CanAcquireTarget": hx(can_acq_fn),
            "CAbilityAttack_ComputeTargetPriority": hx(prio_fn),
            "CAbilityAttack_StartGuardReturnTimer": hx(guard_ret_fn),
            "CAbilityAttack_StartReactionDelay": hx(reaction_fn),
            "CAbilityAttack_WakeCampAllies_Asla": hx(wake_allies_fn),
            "CUnit_GetCallForHelpRange": hx(cfh_range_fn),
            "CUnit_IssueCallForHelp_0xD01B3": hx(issue_cfh_fn),
            "JASS_GetUnitAcquireRange": hx(get_acq_native),
            "UI_MinimapAttackNotify": hx(atk_notify_fn),
        },
    }


def main():
    dlls = sorted(glob.glob(os.path.join(VERSIONS_DIR, "*", "game.dll")))
    results = []
    for dll in dlls:
        r = scan_version(dll)
        results.append(r)
        fn = r["functions"]
        missing = [k for k, v in fn.items() if not v]
        print(f"{r['version']}: missing={missing} | acq={fn['CAbilityAttack_AcquireTarget']} canAcq={fn['CAbilityAttack_CanAcquireTarget']} prio={fn['CAbilityAttack_ComputeTargetPriority']} wake={fn['CAbilityAttack_WakeCampAllies_Asla']} cfh={fn['CUnit_GetCallForHelpRange']} jassAcq={fn['JASS_GetUnitAcquireRange']}")
    os.makedirs(os.path.dirname(OUT_JSON), exist_ok=True)
    with open(OUT_JSON, "w", encoding="utf-8") as f:
        json.dump({"versions_count": len(results), "versions": results}, f, indent=2, ensure_ascii=False)
    print(f"Wrote {OUT_JSON} ({len(results)} versions)")


if __name__ == "__main__":
    main()
