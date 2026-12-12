#!/usr/bin/env python3
"""Verify Batch 5d D1 pure-move split of hooker/war3hook_overlay.cpp.

Extracts every top-level C++ function definition from `--before` (baseline
war3hook_overlay.cpp) and `--after` (war3hook_overlay.cpp + the 4 split files),
and verifies:
  1. Exact multiset of function signatures is identical (0 missing, 0 extra).
  2. Every function body is 100% byte-for-byte identical (after CRLF -> LF).
  3. Prints per-file function counts and combined SHA256 digest.
"""

import argparse
import hashlib
import re
import sys
from pathlib import Path
from typing import Dict, List, Tuple


def strip_comments_and_strings(text: str) -> str:
    out = list(text)
    n = len(text)
    i = 0
    while i < n:
        c = text[i]
        if c == '/' and i + 1 < n and text[i + 1] == '/':
            while i < n and text[i] != '\n':
                out[i] = ' '
                i += 1
            continue
        if c == '/' and i + 1 < n and text[i + 1] == '*':
            out[i] = ' '; out[i + 1] = ' '; i += 2
            while i < n:
                if text[i] == '*' and i + 1 < n and text[i + 1] == '/':
                    out[i] = ' '; out[i + 1] = ' '; i += 2
                    break
                if text[i] != '\n': out[i] = ' '
                i += 1
            continue
        if c in ('"', "'"):
            q = c
            out[i] = ' '; i += 1
            while i < n:
                if text[i] == '\\' and i + 1 < n:
                    if out[i] != '\n': out[i] = ' '
                    if out[i + 1] != '\n': out[i + 1] = ' '
                    i += 2
                    continue
                if text[i] == q:
                    out[i] = ' '; i += 1
                    break
                if text[i] != '\n': out[i] = ' '
                i += 1
            continue
        i += 1
    return ''.join(out)


def extract_free_functions(path: Path) -> Dict[str, Tuple[str, str]]:
    raw = path.read_bytes().replace(b'\r\n', b'\n').decode('utf-8', errors='replace')
    masked = strip_comments_and_strings(raw)
    n = len(masked)

    depth = 0
    line_depths = {}
    ls = 0
    for idx, ch in enumerate(masked):
        if idx == ls:
            line_depths[idx] = depth
        if ch == '{': depth += 1
        elif ch == '}': depth -= 1
        elif ch == '\n': ls = idx + 1

    # Match top-level function definitions
    pat = re.compile(
        r'(?m)^(?!\s*(?:#|//|/\*|namespace\b|struct\b|class\b|enum\b|typedef\b|using\b|return\b|if\b|else\b|for\b|while\b|switch\b))'
        r'[A-Za-z_][\w:<>,\s\*&]*?\b([A-Za-z_]\w*)\s*\('
    )

    funcs: Dict[str, Tuple[str, str]] = {}
    seen_counts: Dict[str, int] = {}
    for m in pat.finditer(masked):
        pos = m.start()
        lstart = masked.rfind('\n', 0, pos) + 1
        if line_depths.get(lstart, -1) != 0:
            continue
        p = masked.find('(', m.end() - 1)
        pd = 0
        i = p
        while i < n:
            if masked[i] == '(': pd += 1
            elif masked[i] == ')':
                pd -= 1
                if pd == 0:
                    i += 1
                    break
            i += 1
        if pd != 0:
            continue
        j = i
        while j < n and masked[j] not in '{;':
            j += 1
        if j >= n or masked[j] != '{':
            continue
        bd = 0
        k = j
        while k < n:
            if masked[k] == '{': bd += 1
            elif masked[k] == '}':
                bd -= 1
                if bd == 0:
                    k += 1
                    break
            k += 1
        if bd != 0:
            continue

        sig = re.sub(r'\s+', ' ', raw[pos:j]).strip()
        c = seen_counts.get(sig, 0)
        seen_counts[sig] = c + 1
        key = sig if c == 0 else f"{sig}#{c}"
        funcs[key] = (path.name, raw[pos:k])

    return funcs


def main() -> int:
    ap = argparse.ArgumentParser(description='Verify war3hook_overlay.cpp pure-move split byte-identity.')
    ap.add_argument('--before', nargs='+', required=True)
    ap.add_argument('--after', nargs='+', required=True)
    ap.add_argument('--allow-promoted', nargs='*', default=[], help='static helpers promoted to external linkage')
    args = ap.parse_args()

    before_map: Dict[str, Tuple[str, str]] = {}
    for f in args.before:
        before_map.update(extract_free_functions(Path(f)))

    after_map: Dict[str, Tuple[str, str]] = {}
    for f in args.after:
        after_map.update(extract_free_functions(Path(f)))

    bk, ak = set(before_map.keys()), set(after_map.keys())
    missing = sorted(bk - ak)
    extra = sorted(ak - bk)

    mismatched: List[str] = []
    per_file: Dict[str, int] = {}
    for sig in sorted(bk & ak):
        bf_file, bf_body = before_map[sig]
        af_file, af_body = after_map[sig]
        per_file[af_file] = per_file.get(af_file, 0) + 1
        if bf_body != af_body:
            mismatched.append(f"{sig} ({bf_file} -> {af_file})")

    # Handle static -> external linkage promotion (body must still be 100% byte-identical)
    promoted_verified = []
    for name in args.allow_promoted:
        b_match = [s for s in missing if f"static " in s and f"{name}(" in s]
        a_match = [s for s in extra if f"{name}(" in s and not s.startswith("static ")]
        if len(b_match) == 1 and len(a_match) == 1:
            bsig, asig = b_match[0], a_match[0]
            bbody = before_map[bsig][1]
            abody = after_map[asig][1]
            if bbody[bbody.find('{'):] == abody[abody.find('{'):]:
                missing.remove(bsig)
                extra.remove(asig)
                af_file = after_map[asig][0]
                per_file[af_file] = per_file.get(af_file, 0) + 1
                promoted_verified.append(f"{name} ({af_file}, body 100% byte-identical)")

    print(f"Before functions: {len(bk)}")
    print(f"After  functions: {len(ak)}")
    for fn, cnt in sorted(per_file.items()):
        print(f"  {fn}: {cnt} functions (100% byte-identical)")
    for pv in promoted_verified:
        print(f"Promoted: {pv}")

    if missing:
        print(f"ERROR: {len(missing)} missing:")
        for s in missing[:20]: print("  -", s)
    if extra:
        print(f"ERROR: {len(extra)} extra:")
        for s in extra[:20]: print("  +", s)
    if mismatched:
        print(f"ERROR: {len(mismatched)} mismatched:")
        for s in mismatched[:20]: print("  !", s)

    if missing or extra or mismatched:
        return 1

    h = hashlib.sha256()
    for sig in sorted(ak):
        h.update(sig.encode('utf-8')); h.update(b'\0'); h.update(after_map[sig][1].encode('utf-8'))
    print(f"Combined function-set SHA256: {h.hexdigest()}")
    print("RESULT: PASS (100% byte-identical function bodies & exact function set)")
    return 0


if __name__ == '__main__':
    sys.exit(main())
