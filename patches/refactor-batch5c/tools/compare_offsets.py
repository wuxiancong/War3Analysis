#!/usr/bin/env python3
"""Static cross-check of Hooker offset tables & signatures (Batch 5c G0/G1).

Parses:
  - Baseline (`--before`): `std::map<std::string, DWORD>`, `std::map<std::string, MultiLevelRVA>`,
    `std::map<std::string, std::vector<DWORD>>`, and `g_signFor*` from `war3hook_offsets.cpp` + `war3hook_jass.cpp`.
  - Refactored (`--after`): `VersionOffsetTable`, `VersionMultiLevelRvaTable`,
    `std::map<std::string, std::vector<DWORD>>`, and `g_signFor*` from `war3hook_offsets.cpp` + `war3hook_jass.cpp`.

Verifies 100% exact equality across all 11 War3 versions, explicitly distinguishing
absent entries (`kNoOffset`) from present-with-zero entries (`makeOffset(0x000000)`).
"""

import argparse
import re
import sys
from pathlib import Path
from typing import Dict, List, Tuple

VERSIONS = [
    "1.0.17.5988",
    "1.0.20.6048",
    "1.20.4.6074",
    "1.21.0.6263",
    "1.22.0.6328",
    "1.23.0.6352",
    "1.24.1.6374",
    "1.24.4.6387",
    "1.25.1.6397",
    "1.26.0.6401",
    "1.27.0.52240",
]


def find_matching_brace(text: str, open_pos: int) -> int:
    depth = 0
    i = open_pos
    n = len(text)
    in_str = False
    while i < n:
        c = text[i]
        if c == '"' and (i == 0 or text[i - 1] != '\\'):
            in_str = not in_str
        elif not in_str:
            if c == '/' and i + 1 < n and text[i + 1] == '/':
                nl = text.find('\n', i)
                i = n if nl == -1 else nl
            elif c == '/' and i + 1 < n and text[i + 1] == '*':
                end = text.find('*/', i + 2)
                i = n if end == -1 else end + 1
            elif c == '{':
                depth += 1
            elif c == '}':
                depth -= 1
                if depth == 0:
                    return i
        i += 1
    raise ValueError(f"Unmatched brace at {open_pos}")


def strip_comments(s: str) -> str:
    s = re.sub(r'//[^\n]*', '', s)
    s = re.sub(r'/\*.*?\*/', '', s, flags=re.S)
    return s


def parse_file(path: Path):
    text = path.read_bytes().replace(b'\r\n', b'\n').decode('utf-8', errors='replace')
    dword_tables: Dict[str, Dict[str, int]] = {}
    ml_tables: Dict[str, Dict[str, Tuple[int, int]]] = {}
    signs: Dict[str, List[str]] = {}

    # Track duplicate symbol names (e.g. #ifdef USE_REAL_MAP_LOAD_PROGRESS / #else)
    seen_counts: Dict[str, int] = {}

    def unique_key(name: str) -> str:
        c = seen_counts.get(name, 0)
        seen_counts[name] = c + 1
        return name if c == 0 else f"{name}#alt{c}"

    # 1. std::map<std::string, DWORD>
    pat_map_dw = re.compile(
        r'(?m)^\s*(?:static\s+)?(?:const\s+)?std::map<std::string,\s*DWORD>\s+(g_offsetsFor\w+)(\[2\])?\s*=\s*\{'
    )
    for m in pat_map_dw.finditer(text):
        name = unique_key(m.group(1))
        is_arr2 = bool(m.group(2))
        cb = find_matching_brace(text, m.end() - 1)
        body = text[m.end() : cb]
        if is_arr2:
            sub_idx = 0
            i = 0
            while i < len(body):
                if body[i] == '{':
                    eb = find_matching_brace(body, i)
                    clean = strip_comments(body[i + 1 : eb])
                    d = {}
                    for em in re.finditer(r'\{\s*"([^"]+)"\s*,\s*(0x[0-9A-Fa-f]+|\d+)\s*\}', clean):
                        d[em.group(1)] = int(em.group(2), 0)
                    dword_tables[f"{name}[{sub_idx}]"] = d
                    sub_idx += 1
                    i = eb + 1
                else:
                    i += 1
        else:
            clean = strip_comments(body)
            d = {}
            for em in re.finditer(r'\{\s*"([^"]+)"\s*,\s*(0x[0-9A-Fa-f]+|\d+)\s*\}', clean):
                d[em.group(1)] = int(em.group(2), 0)
            dword_tables[name] = d

    # 2. VersionOffsetTable
    pat_vt_dw = re.compile(
        r'(?m)^\s*(?:static\s+)?(?:constexpr\s+|const\s+)+VersionOffsetTable\s+(g_offsetsFor\w+)(\[2\])?\s*=\s*\{'
    )
    for m in pat_vt_dw.finditer(text):
        name = unique_key(m.group(1))
        is_arr2 = bool(m.group(2))
        cb = find_matching_brace(text, m.end() - 1)
        body = text[m.end() : cb]

        def parse_vt_entries(blk: str) -> Dict[str, int]:
            clean = strip_comments(blk)
            toks = re.findall(r'makeOffset\(\s*(0x[0-9A-Fa-f]+|\d+)\s*\)|kNoOffset', clean)
            assert len(toks) == len(VERSIONS), f"{name}: expected {len(VERSIONS)} entries, got {len(toks)}"
            d = {}
            for idx, tok in enumerate(toks):
                if tok:
                    d[VERSIONS[idx]] = int(tok, 0)
            return d

        if is_arr2:
            sub_idx = 0
            i = 0
            while i < len(body):
                if body[i] == '{':
                    eb = find_matching_brace(body, i)
                    dword_tables[f"{name}[{sub_idx}]"] = parse_vt_entries(body[i + 1 : eb])
                    sub_idx += 1
                    i = eb + 1
                else:
                    i += 1
        else:
            dword_tables[name] = parse_vt_entries(body)

    # 3. std::map<std::string, MultiLevelRVA>
    pat_map_ml = re.compile(
        r'(?m)^\s*(?:static\s+)?(?:const\s+)?std::map<std::string,\s*MultiLevelRVA>\s+(g_offsetsFor\w+)\s*=\s*\{'
    )
    for m in pat_map_ml.finditer(text):
        name = unique_key(m.group(1))
        cb = find_matching_brace(text, m.end() - 1)
        clean = strip_comments(text[m.end() : cb])
        d = {}
        for em in re.finditer(r'\{\s*"([^"]+)"\s*,\s*\{\s*(0x[0-9A-Fa-f]+|\d+)\s*,\s*(0x[0-9A-Fa-f]+|\d+)\s*\}\s*\}', clean):
            d[em.group(1)] = (int(em.group(2), 0), int(em.group(3), 0))
        ml_tables[name] = d

    # 4. VersionMultiLevelRvaTable
    pat_vt_ml = re.compile(
        r'(?m)^\s*(?:static\s+)?(?:constexpr\s+|const\s+)+VersionMultiLevelRvaTable\s+(g_offsetsFor\w+)\s*=\s*\{'
    )
    for m in pat_vt_ml.finditer(text):
        name = unique_key(m.group(1))
        cb = find_matching_brace(text, m.end() - 1)
        clean = strip_comments(text[m.end() : cb])
        toks = re.findall(r'makeMultiLevelRva\(\s*(0x[0-9A-Fa-f]+|\d+)\s*,\s*(0x[0-9A-Fa-f]+|\d+)\s*\)|(kNoMultiLevelRva)', clean)
        assert len(toks) == len(VERSIONS), f"{name}: expected {len(VERSIONS)} entries, got {len(toks)}"
        d = {}
        for idx, (b, f, no) in enumerate(toks):
            if not no:
                d[VERSIONS[idx]] = (int(b, 0), int(f, 0))
        ml_tables[name] = d

    # 5. Signatures (vector<string> and string)
    pat_sig_vec = re.compile(
        r'(?m)^\s*(?:static\s+)?(?:const\s+)?std::vector<std::string>\s+(g_signFor\w+)\s*=\s*\{'
    )
    for m in pat_sig_vec.finditer(text):
        name = unique_key(m.group(1))
        cb = find_matching_brace(text, m.end() - 1)
        clean = strip_comments(text[m.end() : cb])
        signs[name] = re.findall(r'"((?:[^"\\]|\\.)*)"', clean)

    pat_sig_str = re.compile(
        r'(?m)^\s*(?:static\s+)?(?:const\s+)?std::string\s+(g_signFor\w+)\s*=\s*"((?:[^"\\]|\\.)*)"\s*;'
    )
    for m in pat_sig_str.finditer(text):
        name = unique_key(m.group(1))
        signs[name] = [m.group(2)]

    return dword_tables, ml_tables, signs


def main() -> int:
    ap = argparse.ArgumentParser(description='Compare Hooker offset tables & signatures before/after G1.')
    ap.add_argument('--before', nargs='+', required=True, help='Baseline .cpp files (war3hook_offsets.cpp, war3hook_jass.cpp)')
    ap.add_argument('--after', nargs='+', required=True, help='Refactored .cpp files')
    args = ap.parse_args()

    b_dw, b_ml, b_sg = {}, {}, {}
    for p in args.before:
        d, m, s = parse_file(Path(p))
        b_dw.update(d); b_ml.update(m); b_sg.update(s)

    a_dw, a_ml, a_sg = {}, {}, {}
    for p in args.after:
        d, m, s = parse_file(Path(p))
        a_dw.update(d); a_ml.update(m); a_sg.update(s)

    errors = 0
    for label, b_dict, a_dict in [
        ('DWORD tables', b_dw, a_dw),
        ('MultiLevelRVA tables', b_ml, a_ml),
        ('Signatures', b_sg, a_sg),
    ]:
        bk, ak = set(b_dict.keys()), set(a_dict.keys())
        missing = sorted(bk - ak)
        extra = sorted(ak - bk)
        diffs = []
        for k in sorted(bk & ak):
            if b_dict[k] != a_dict[k]:
                diffs.append(k)
        print(f"{label}: before={len(bk)}, after={len(ak)}, missing={len(missing)}, extra={len(extra)}, diff={len(diffs)}")
        for x in missing: print(f"  MISSING: {x}"); errors += 1
        for x in extra: print(f"  EXTRA:   {x}"); errors += 1
        for x in diffs:
            print(f"  DIFF:    {x}")
            print(f"    before={b_dict[x]}")
            print(f"    after ={a_dict[x]}")
            errors += 1

    total_entries = sum(len(v) for v in a_dw.values()) + sum(len(v) for v in a_ml.values())
    print(f"Total verified offset entries across 11 versions: {total_entries}")
    if errors:
        print(f"RESULT: FAIL ({errors} errors)")
        return 1
    print("RESULT: PASS (100% exact match across all 11 versions, tables & signatures)")
    return 0


if __name__ == '__main__':
    sys.exit(main())
