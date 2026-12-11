#!/usr/bin/env python3
"""Verify pure-move file splits (G2 War3Bot client_slots.cpp & G5 War3Launcher NetworkManager_*.cpp).

Compares top-level class member function definitions (Class::func(...)) between
a set of "before" source files and "after" source files:
  1. The set of function signatures is identical (no lost/added/renamed functions).
  2. Every function body is 100% byte-for-byte identical (after normalizing CRLF -> LF).
  3. Reports moved vs stayed function counts and exits 0 only on exact match.
"""

import argparse
import hashlib
import re
import sys
from pathlib import Path
from typing import Dict, List, Tuple


def strip_comments_and_strings_for_braces(text: str) -> str:
    """Replace string/char literals and comments with spaces (preserving length and newlines)."""
    out = list(text)
    n = len(text)
    i = 0
    while i < n:
        c = text[i]
        # Line comment
        if c == '/' and i + 1 < n and text[i + 1] == '/':
            while i < n and text[i] != '\n':
                out[i] = ' '
                i += 1
            continue
        # Block comment
        if c == '/' and i + 1 < n and text[i + 1] == '*':
            out[i] = ' '
            out[i + 1] = ' '
            i += 2
            while i < n:
                if text[i] == '*' and i + 1 < n and text[i + 1] == '/':
                    out[i] = ' '
                    out[i + 1] = ' '
                    i += 2
                    break
                if text[i] != '\n':
                    out[i] = ' '
                i += 1
            continue
        # Raw string literal R"delim(...)delim"
        if c == 'R' and i + 1 < n and text[i + 1] == '"':
            j = i + 2
            while j < n and text[j] != '(' and text[j] != '\n':
                j += 1
            if j < n and text[j] == '(':
                delim = text[i + 2 : j]
                end_seq = ')' + delim + '"'
                k = text.find(end_seq, j + 1)
                if k != -1:
                    end = k + len(end_seq)
                    for idx in range(i, end):
                        if out[idx] != '\n':
                            out[idx] = ' '
                    i = end
                    continue
        # String or char literal
        if c in ('"', "'"):
            quote = c
            out[i] = ' '
            i += 1
            while i < n:
                if text[i] == '\\' and i + 1 < n:
                    if out[i] != '\n':
                        out[i] = ' '
                    if out[i + 1] != '\n':
                        out[i + 1] = ' '
                    i += 2
                    continue
                if text[i] == quote:
                    out[i] = ' '
                    i += 1
                    break
                if out[i] != '\n':
                    out[i] = ' '
                i += 1
            continue
        i += 1
    return ''.join(out)


def extract_class_functions(path: Path, class_name: str) -> Dict[str, Tuple[str, str]]:
    """Return {signature: (filename, full_definition_text)} for all top-level Class::func definitions."""
    raw = path.read_bytes().replace(b'\r\n', b'\n').decode('utf-8', errors='replace')
    masked = strip_comments_and_strings_for_braces(raw)

    # Track brace depth at every character offset
    n = len(masked)
    funcs: Dict[str, Tuple[str, str]] = {}
    pattern = re.compile(
        r'(?m)^[^\S\n]*'
        r'(?:(?:inline|static|virtual|explicit|constexpr)\s+)*'
        r'(?:[A-Za-z_][\w:<>,\s\*&]*?\s+)?'
        + re.escape(class_name) + r'::(~?[A-Za-z_]\w*)\s*\('
    )

    # Precompute brace depth at line starts
    depth = 0
    line_depths: Dict[int, int] = {}
    line_start = 0
    for idx, ch in enumerate(masked):
        if idx == line_start:
            line_depths[idx] = depth
        if ch == '{':
            depth += 1
        elif ch == '}':
            depth -= 1
        elif ch == '\n':
            line_start = idx + 1

    for m in pattern.finditer(masked):
        pos = m.start()
        # Must be at top level (brace depth 0)
        ls = masked.rfind('\n', 0, pos) + 1
        if line_depths.get(ls, -1) != 0:
            continue

        # Find matching ')' for parameter list
        paren_open = masked.find('(', m.end() - 1)
        pdepth = 0
        i = paren_open
        while i < n:
            if masked[i] == '(':
                pdepth += 1
            elif masked[i] == ')':
                pdepth -= 1
                if pdepth == 0:
                    i += 1
                    break
            i += 1
        if pdepth != 0:
            continue

        # Advance to opening '{' (skip const, noexcept, override, initializer list)
        j = i
        while j < n and masked[j] not in '{;':
            j += 1
        if j >= n or masked[j] != '{':
            continue

        # Find matching '}'
        bdepth = 0
        k = j
        while k < n:
            if masked[k] == '{':
                bdepth += 1
            elif masked[k] == '}':
                bdepth -= 1
                if bdepth == 0:
                    k += 1
                    break
            k += 1
        if bdepth != 0:
            continue

        full_text = raw[pos:k]
        # Normalized signature key = header before '{' with collapsed whitespace
        sig = re.sub(r'\s+', ' ', raw[pos:j]).strip()
        if sig in funcs:
            # Disambiguate if overloaded identically (shouldn't happen)
            sig = f"{sig}@{pos}"
        funcs[sig] = (path.name, full_text)

    return funcs


def main() -> int:
    ap = argparse.ArgumentParser(description='Verify pure-move C++ function split byte-identity.')
    ap.add_argument('--class', dest='class_name', required=True, help='C++ class name (e.g. Client or NetworkManager)')
    ap.add_argument('--before', nargs='+', required=True, help='Before .cpp file(s)')
    ap.add_argument('--after', nargs='+', required=True, help='After .cpp file(s)')
    ap.add_argument('--allow-promoted', nargs='*', default=[], help='File-static helper names promoted to Class::static')
    args = ap.parse_args()

    before_map: Dict[str, Tuple[str, str]] = {}
    for f in args.before:
        before_map.update(extract_class_functions(Path(f), args.class_name))

    after_map: Dict[str, Tuple[str, str]] = {}
    for f in args.after:
        after_map.update(extract_class_functions(Path(f), args.class_name))

    before_keys = set(before_map.keys())
    after_keys = set(after_map.keys())

    missing = sorted(before_keys - after_keys)
    extra = sorted(after_keys - before_keys)

    # Verify any promoted file-static helper has an identical body in --before
    promoted_verified = []
    if args.allow_promoted and extra:
        before_raw = '\n'.join(
            Path(f).read_bytes().replace(b'\r\n', b'\n').decode('utf-8', errors='replace')
            for f in args.before
        )
        remaining_extra = []
        for sig in extra:
            matched_promo = False
            for name in args.allow_promoted:
                if f"{args.class_name}::{name}(" in sig:
                    body = after_map[sig][1]
                    brace_idx = body.find('{')
                    body_block = body[brace_idx:]
                    if body_block in before_raw:
                        promoted_verified.append(f"{name} (promoted to {args.class_name}::{name}, body byte-identical)")
                        matched_promo = True
                        break
            if not matched_promo:
                remaining_extra.append(sig)
        extra = remaining_extra

    mismatched: List[str] = []
    moved_counts: Dict[str, int] = {}
    stayed = 0
    for sig in sorted(before_keys & after_keys):
        bf_file, bf_body = before_map[sig]
        af_file, af_body = after_map[sig]
        if bf_body != af_body:
            mismatched.append(f"{sig} ({bf_file} -> {af_file})")
        if bf_file != af_file:
            moved_counts[af_file] = moved_counts.get(af_file, 0) + 1
        else:
            stayed += 1

    print(f"Class: {args.class_name}")
    print(f"Before functions: {len(before_keys)}")
    print(f"After  functions: {len(after_keys)}")
    print(f"Stayed identical: {stayed}")
    for dst, cnt in sorted(moved_counts.items()):
        print(f"Moved  -> {dst}: {cnt} (100% byte-identical)")
    for p in promoted_verified:
        print(f"Promoted: {p}")

    if missing:
        print(f"ERROR: {len(missing)} missing function(s):")
        for s in missing:
            print(f"  - {s}")
    if extra:
        print(f"ERROR: {len(extra)} extra function(s):")
        for s in extra:
            print(f"  + {s}")
    if mismatched:
        print(f"ERROR: {len(mismatched)} modified function body(ies):")
        for s in mismatched:
            print(f"  ! {s}")

    if missing or extra or mismatched:
        return 1

    # Print combined digest of all function bodies for auditability
    h = hashlib.sha256()
    for sig in sorted(after_keys):
        h.update(sig.encode('utf-8'))
        h.update(b'\0')
        h.update(after_map[sig][1].encode('utf-8'))
    print(f"Combined function-set SHA256: {h.hexdigest()}")
    print("RESULT: PASS (100% byte-identical function bodies & exact function set)")
    return 0


if __name__ == '__main__':
    sys.exit(main())
