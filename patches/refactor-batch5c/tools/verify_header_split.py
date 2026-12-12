#!/usr/bin/env python3
"""Verify G4 war3hook_internal.h split + exact deduplication against war3hook.h.

Compares the union of all top-level C++ declarations (extern variables + function
prototypes) across:
  - Before: war3hook.h + war3hook_internal.h
  - After:  war3hook.h + war3hook_internal.h + war3hook_internal_*.h

Verifies:
  1. Combined union declaration set is 100% identical (0 missing, 0 extra).
  2. Reports exact count of declarations deduplicated out of war3hook_internal_*.h
     (every removed line must exist identically in war3hook.h).
"""

import argparse
import re
import sys
from pathlib import Path
from typing import Set, Tuple


def normalize_decl(s: str) -> str:
    s = re.sub(r'//[^\n]*', '', s)
    s = re.sub(r'/\*.*?\*/', '', s, flags=re.S)
    s = re.sub(r'\s+', ' ', s).strip()
    # Normalize pointer/ref spacing for comparison
    s = re.sub(r'\s*\*\s*', ' *', s)
    s = re.sub(r'\s*&\s*', ' &', s)
    s = re.sub(r'\s*\(\s*', '(', s)
    s = re.sub(r'\s*\)\s*', ')', s)
    s = re.sub(r'\s*,\s*', ', ', s)
    return s


def extract_declarations(path: Path) -> Set[str]:
    """Extract normalized top-level extern var & function declarations (excluding struct/class/enum/template bodies)."""
    text = path.read_bytes().replace(b'\r\n', b'\n').decode('utf-8', errors='replace')
    decls: Set[str] = set()
    brace_depth = 0
    buf = []

    for raw_line in text.splitlines():
        line = re.sub(r'//[^\n]*', '', raw_line).strip()
        if not line or line.startswith('#'):
            continue

        # Track brace depth (skip inside struct/class/function bodies)
        if brace_depth > 0:
            brace_depth += line.count('{') - line.count('}')
            continue

        if '{' in line:
            brace_depth += line.count('{') - line.count('}')
            buf.clear()
            continue

        if line.startswith('using ') or line.startswith('typedef ') or line.startswith('constexpr ') or line.startswith('const ') or line.startswith('inline ') or line.startswith('template'):
            buf.clear()
            continue

        buf.append(line)
        if line.endswith(';'):
            stmt = normalize_decl(' '.join(buf))
            buf.clear()
            if stmt.startswith('extern ') or '(' in stmt:
                decls.add(stmt)

    return decls


def main() -> int:
    ap = argparse.ArgumentParser(description='Verify war3hook_internal.h split preserves exact declaration set.')
    ap.add_argument('--before', nargs='+', required=True, help='Pre-G4 headers (war3hook.h, war3hook_internal.h)')
    ap.add_argument('--after', nargs='+', required=True, help='Post-G4 headers (war3hook.h, war3hook_internal*.h)')
    args = ap.parse_args()

    before_union: Set[str] = set()
    before_per_file = {}
    for p in args.before:
        d = extract_declarations(Path(p))
        before_per_file[Path(p).name] = d
        before_union |= d

    after_union: Set[str] = set()
    after_per_file = {}
    for p in args.after:
        d = extract_declarations(Path(p))
        after_per_file[Path(p).name] = d
        after_union |= d

    missing = sorted(before_union - after_union)
    extra = sorted(after_union - before_union)

    b_int = before_per_file.get('war3hook_internal.h', set())
    a_int = set()
    for k, v in after_per_file.items():
        if k.startswith('war3hook_internal'):
            a_int |= v
    deduped = sorted(b_int - a_int)

    print(f"Before union declarations: {len(before_union)}")
    print(f"After  union declarations: {len(after_union)}")
    print(f"Missing: {len(missing)}, Extra: {len(extra)}")
    print(f"Deduplicated from war3hook_internal_*.h (already in war3hook.h): {len(deduped)}")
    for k, v in sorted(after_per_file.items()):
        print(f"  {k}: {len(v)} declarations")

    if missing:
        print("ERROR: Missing declarations:")
        for m in missing[:20]:
            print("  -", m)
    if extra:
        print("ERROR: Extra declarations:")
        for e in extra[:20]:
            print("  +", e)

    if missing or extra:
        print("RESULT: FAIL")
        return 1
    print("RESULT: PASS (100% identical combined declaration set)")
    return 0


if __name__ == '__main__':
    sys.exit(main())
