#!/usr/bin/env python3
"""Behavior-equivalence checker for Refactor Batch 6a (L1, L2, B1, B2).

Two independent checks:
  1. String-literal multiset comparison (all narrow "..." and wide L"..." literals)
     between the original function slice (`--before-slice`) and the refactored
     function/file(s) (`--after`). Every log message, format string, emoji, tree
     prefix, and packet name must match 1-to-1 with exact count.
  2. Statement-multiset comparison (stripping indentation, comments, blank lines,
     extracted helper headers/braces/dispatch calls) to verify zero dropped or
     silently altered statements.
"""

import argparse
import collections
import re
import sys
from pathlib import Path
from typing import Counter, List


STR_LIT_RE = re.compile(r'L?"(?:[^"\\]|\\.)*"')


def read_slice(spec: str) -> str:
    """spec is either `path` or `path:start-end` (1-based inclusive)."""
    if ':' in spec and re.search(r':\d+-\d+$', spec):
        p_str, rng = spec.rsplit(':', 1)
        a, b = map(int, rng.split('-'))
        lines = Path(p_str).read_bytes().replace(b'\r\n', b'\n').decode('utf-8', errors='replace').splitlines()
        return '\n'.join(lines[a - 1 : b])
    return Path(spec).read_bytes().replace(b'\r\n', b'\n').decode('utf-8', errors='replace')


def strip_comments(text: str) -> str:
    # Preserve string literals while stripping // and /* */ comments
    out = []
    i = 0
    n = len(text)
    while i < n:
        c = text[i]
        if c == '"' or (c == 'L' and i + 1 < n and text[i + 1] == '"'):
            m = STR_LIT_RE.match(text, i)
            if m:
                out.append(m.group(0))
                i = m.end()
                continue
        if c == '/' and i + 1 < n and text[i + 1] == '/':
            nl = text.find('\n', i)
            i = n if nl == -1 else nl
            continue
        if c == '/' and i + 1 < n and text[i + 1] == '*':
            end = text.find('*/', i + 2)
            i = n if end == -1 else end + 2
            continue
        out.append(c)
        i += 1
    return ''.join(out)


def extract_string_literals(text: str) -> Counter[str]:
    clean = strip_comments(text)
    # Ignore #include "..." lines
    lines = [ln for ln in clean.splitlines() if not ln.lstrip().startswith('#include')]
    return collections.Counter(STR_LIT_RE.findall('\n'.join(lines)))


def extract_statements(text: str, ignore_patterns: List[re.Pattern]) -> Counter[str]:
    clean = strip_comments(text)
    stmts: Counter[str] = collections.Counter()
    for raw in clean.splitlines():
        s = re.sub(r'\s+', ' ', raw).strip()
        if not s:
            continue
        if s in ('{', '}', '};', 'do {', '} while (false);', 'break;'):
            continue
        if s.startswith('#'):
            continue
        if any(p.search(s) for p in ignore_patterns):
            continue
        stmts[s] += 1
    return stmts


def main() -> int:
    ap = argparse.ArgumentParser(description='Batch 6a string-literal & statement-multiset equivalence checker.')
    ap.add_argument('--name', required=True, help='Label (e.g. L1, L2, B1, B2)')
    ap.add_argument('--before', nargs='+', required=True, help='Before file or file:start-end')
    ap.add_argument('--after', nargs='+', required=True, help='After file or file:start-end')
    ap.add_argument('--ignore-stmt', action='append', default=[], help='Regex for scaffold statements to ignore')
    ap.add_argument('--ignore-str', action='append', default=[], help='Exact string literals allowed as scaffold')
    args = ap.parse_args()

    before_txt = '\n'.join(read_slice(s) for s in args.before)
    after_txt = '\n'.join(read_slice(s) for s in args.after)

    # 1. String literal multiset check
    b_str = extract_string_literals(before_txt)
    a_str = extract_string_literals(after_txt)
    for lit in args.ignore_str:
        b_str.pop(lit, None)
        a_str.pop(lit, None)

    str_missing = b_str - a_str
    str_extra = a_str - b_str
    print(f"[{args.name}] String literals: before={sum(b_str.values())} ({len(b_str)} unique), after={sum(a_str.values())} ({len(a_str)} unique)")
    if str_missing:
        print(f"  ERROR: {sum(str_missing.values())} missing string literal(s):")
        for k, v in list(str_missing.items())[:15]:
            print(f"    - ({v}x) {k}")
    if str_extra:
        print(f"  ERROR: {sum(str_extra.values())} extra string literal(s):")
        for k, v in list(str_extra.items())[:15]:
            print(f"    + ({v}x) {k}")

    # 2. Statement multiset check
    ign = [re.compile(p) for p in args.ignore_stmt]
    b_st = extract_statements(before_txt, ign)
    a_st = extract_statements(after_txt, ign)
    st_missing = b_st - a_st
    st_extra = a_st - b_st
    print(f"[{args.name}] Statements:      before={sum(b_st.values())}, after={sum(a_st.values())}, missing={sum(st_missing.values())}, extra={sum(st_extra.values())}")
    if st_missing:
        print("  Missing statements (top 20):")
        for k, v in list(st_missing.items())[:20]:
            print(f"    - ({v}x) {k}")
    if st_extra:
        print("  Extra statements (top 20):")
        for k, v in list(st_extra.items())[:20]:
            print(f"    + ({v}x) {k}")

    if str_missing or str_extra:
        print(f"[{args.name}] RESULT: FAIL (string literal mismatch)")
        return 1
    if st_missing or st_extra:
        print(f"[{args.name}] RESULT: WARN/DIFF (statements differ — review scaffold diffs above)")
        return 2
    print(f"[{args.name}] RESULT: PASS (100% identical string literals & statements)")
    return 0


if __name__ == '__main__':
    sys.exit(main())
