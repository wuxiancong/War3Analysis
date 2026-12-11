#!/usr/bin/env python3
"""Verify G4 timeout/interval constant extraction patches preserve every numeric value.

Parses:
  1. Constant definitions in `include/protocol.h`, `include/timeouts.h`,
     `Protocol.h`, `shared/Timeouts.h` (from `+` lines in the G4 diffs).
  2. Every `-`/`+` hunk pair in the G4 diffs where a numeric literal was replaced
     by a named constant (`Protocol::*`, `BotTimeouts::*`, `LauncherTimeouts::*`),
     checking that the literal integer value equals the constant's evaluated value.
  3. Verifies `Protocol.h` diff hunk in War3Bot and War3Launcher are byte-identical.
"""

import argparse
import re
import sys
from pathlib import Path
from typing import Dict, List, Tuple


CONST_DEF_RE = re.compile(
    r'^\+\s*(?:static\s+)?constexpr\s+[\w\s]+?\b([A-Z][A-Z0-9_]+)\s*=\s*([0-9ULL\s\*\+]+);'
)
CONST_USE_RE = re.compile(r'\b(?:Protocol|BotTimeouts|LauncherTimeouts)::([A-Z][A-Z0-9_]+)\b')
INT_LIT_RE = re.compile(r'\b(\d+(?:\s*\*\s*\d+)*)(?:ULL|UL|U|LL|L)?\b')


def eval_int_expr(expr: str) -> int:
    clean = re.sub(r'(ULL|UL|LL|U|L)\b', '', expr.strip())
    parts = [int(p.strip()) for p in clean.split('*')]
    val = 1
    for p in parts:
        val *= p
    return val


def parse_diff(diff_path: Path) -> Tuple[Dict[str, int], List[Tuple[str, str, str]], List[str]]:
    """Return (const_values, [(file, minus_line, plus_line)], protocol_h_hunks)."""
    text = diff_path.read_bytes().replace(b'\r\n', b'\n').decode('utf-8', errors='replace')
    consts: Dict[str, int] = {}
    pairs: List[Tuple[str, str, str]] = []
    proto_added: List[str] = []

    cur_file = ''
    minus_buf: List[str] = []
    plus_buf: List[str] = []

    def flush_buffers():
        nonlocal minus_buf, plus_buf
        if minus_buf and plus_buf:
            # Pair lines that introduce a named constant with removed lines
            for pl in plus_buf:
                if CONST_USE_RE.search(pl):
                    # Try best matching removed line by common prefix/tokens
                    best_ml = minus_buf[0]
                    best_score = -1
                    p_tokens = set(re.findall(r'[A-Za-z_]\w*', pl))
                    for ml in minus_buf:
                        m_tokens = set(re.findall(r'[A-Za-z_]\w*', ml))
                        score = len(p_tokens & m_tokens)
                        if score > best_score:
                            best_score = score
                            best_ml = ml
                    pairs.append((cur_file, best_ml, pl))
        minus_buf = []
        plus_buf = []

    for line in text.splitlines():
        if line.startswith('diff --git '):
            flush_buffers()
            m = re.search(r' b/(.+)$', line)
            cur_file = m.group(1) if m else ''
            continue
        if line.startswith('+++ ') or line.startswith('--- ') or line.startswith('@@ '):
            flush_buffers()
            continue

        if line.startswith('+') and not line.startswith('+++'):
            if cur_file.lower().endswith('protocol.h'):
                proto_added.append(line)
            m = CONST_DEF_RE.match(line)
            if m:
                consts[m.group(1)] = eval_int_expr(m.group(2))
            plus_buf.append(line[1:])
        elif line.startswith('-') and not line.startswith('---'):
            minus_buf.append(line[1:])
        else:
            flush_buffers()
    flush_buffers()
    return consts, pairs, proto_added


def main() -> int:
    ap = argparse.ArgumentParser(description='Verify G4 timeout constant patches preserve exact numeric values.')
    ap.add_argument('--bot-diff', required=True, help='Path to g4-bot-timeouts.diff')
    ap.add_argument('--launcher-diff', required=True, help='Path to g4-launcher-timeouts.diff')
    args = ap.parse_args()

    bot_consts, bot_pairs, bot_proto = parse_diff(Path(args.bot_diff))
    lch_consts, lch_pairs, lch_proto = parse_diff(Path(args.launcher_diff))

    all_consts = {}
    all_consts.update(bot_consts)
    all_consts.update(lch_consts)

    print(f"Defined constants: War3Bot={len(bot_consts)}, War3Launcher={len(lch_consts)}")
    print(f"Protocol.h added lines: War3Bot={len(bot_proto)}, War3Launcher={len(lch_proto)}")

    errors = 0
    if bot_proto != lch_proto:
        print("ERROR: Protocol.h added lines differ between War3Bot and War3Launcher!")
        errors += 1
    else:
        print("Protocol.h diff sync: PASS (byte-identical)")

    checked = 0
    for repo_label, pairs in [('War3Bot', bot_pairs), ('War3Launcher', lch_pairs)]:
        for fname, ml, pl in pairs:
            if fname.endswith('timeouts.h') or fname.endswith('Timeouts.h') or fname.lower().endswith('protocol.h'):
                continue
            used = CONST_USE_RE.findall(pl)
            if not used:
                continue
            lits = [eval_int_expr(x) for x in INT_LIT_RE.findall(ml)]
            for cname in used:
                if cname not in all_consts:
                    print(f"ERROR [{repo_label}] {fname}: unknown constant {cname}")
                    errors += 1
                    continue
                cval = all_consts[cname]
                if cval not in lits:
                    print(f"ERROR [{repo_label}] {fname}: {cname}={cval} not found in removed literals {lits}")
                    print(f"   - {ml.strip()}")
                    print(f"   + {pl.strip()}")
                    errors += 1
                else:
                    checked += 1

    print(f"Verified constant replacements: {checked} (0 mismatches)" if errors == 0 else f"Verified: {checked}, Errors: {errors}")
    if errors:
        print("RESULT: FAIL")
        return 1
    print("RESULT: PASS (all timeout/interval values preserved 100%)")
    return 0


if __name__ == '__main__':
    sys.exit(main())
