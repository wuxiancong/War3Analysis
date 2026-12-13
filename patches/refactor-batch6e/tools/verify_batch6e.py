#!/usr/bin/env python3
"""Four-gate C++ equivalence verifier for Refactor Batch 6e (E1 & E2).

Any gate failure exits non-zero:
  1. Line-by-line move equivalence (after mechanical `return X;` -> `reply = X; return true;`
     and `ctx.` rewrites, plus stripping declared scaffold headers/calls).
  2. String-literal multiset parity (all "..." / L"..." literals including inside
     QStringLiteral / QLatin1String / tr).
  3. Command branch-order sequence parity (exact ordered list of matched command
     strings across all branches in execution order).
  4. Preprocessor block parity (exact `#ifdef`/`#if`/`#else` guard stack enclosing
     every command branch).
"""

import argparse
import collections
import difflib
import re
import sys
from pathlib import Path
from typing import Counter, List, Tuple


STR_LIT_RE = re.compile(r'L?"(?:[^"\\]|\\.)*"')
CMD_CMP_RE = re.compile(
    r'\b(?:head|cmd|bare|sub|action)\s*==\s*(?:QLatin1String|QStringLiteral)?\s*\(?\s*("(?:[^"\\]|\\.)*")'
    r'|\b(?:head|cmd|bare)\.(?:startsWith|compare)\s*\(\s*(?:QLatin1String|QStringLiteral)?\s*\(?\s*("(?:[^"\\]|\\.)*")'
)


def read_slice(spec: str) -> List[str]:
    if ':' in spec and re.search(r':\d+-\d+$', spec):
        p_str, rng = spec.rsplit(':', 1)
        a, b = map(int, rng.split('-'))
        lines = Path(p_str).read_bytes().replace(b'\r\n', b'\n').decode('utf-8', errors='replace').splitlines()
        return lines[a - 1 : b]
    return Path(spec).read_bytes().replace(b'\r\n', b'\n').decode('utf-8', errors='replace').splitlines()


CHAR_LIT_RE = re.compile(r"'(?:[^'\\]|\\.)*'")


def strip_comments(text: str) -> str:
    out = []
    i = 0
    n = len(text)
    while i < n:
        c = text[i]
        if c == "'":
            m = CHAR_LIT_RE.match(text, i)
            if m:
                out.append(m.group(0))
                i = m.end()
                continue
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


def extract_strings(lines: List[str], ignore_strs: Counter[str]) -> Counter[str]:
    clean = strip_comments('\n'.join(lines))
    body = '\n'.join(ln for ln in clean.splitlines() if not ln.lstrip().startswith('#include'))
    # Replace char literals like '"' before matching string literals
    body = CHAR_LIT_RE.sub("''", body)
    c = collections.Counter(STR_LIT_RE.findall(body))
    for k, v in ignore_strs.items():
        if c[k] >= v:
            c[k] -= v
            if c[k] == 0:
                del c[k]
    return c


def extract_branches_and_pp(lines: List[str]) -> List[Tuple[str, Tuple[str, ...]]]:
    """Return ordered list of (cmd_literal, active_pp_stack) across the code."""
    stack: List[str] = []
    result: List[Tuple[str, Tuple[str, ...]]] = []
    for raw in lines:
        s = raw.strip()
        if s.startswith('#'):
            if s.startswith('#ifdef ') or s.startswith('#ifndef ') or s.startswith('#if '):
                stack.append(re.sub(r'\s+', ' ', s))
            elif s.startswith('#else'):
                if stack:
                    stack[-1] = 'ELSE:' + stack[-1]
            elif s.startswith('#elif '):
                if stack:
                    stack[-1] = re.sub(r'\s+', ' ', s)
            elif s.startswith('#endif'):
                if stack:
                    stack.pop()
            continue
        # Strip inline // comments outside strings
        code = strip_comments(s)
        for m in CMD_CMP_RE.finditer(code):
            lit = m.group(1) or m.group(2)
            if lit:
                result.append((lit, tuple(stack)))
    return result


def normalize_lines(lines: List[str], ignore_res: List[re.Pattern], rewrite_rules: List[Tuple[str, str]]) -> List[str]:
    clean = strip_comments('\n'.join(lines))
    out: List[str] = []
    for raw in clean.splitlines():
        s = re.sub(r'\s+', ' ', raw).strip()
        if not s or s in ('{', '}', '};'):
            continue
        if s.startswith('#include'):
            continue
        if any(r.search(s) for r in ignore_res):
            continue
        for old, new in rewrite_rules:
            s = re.sub(old, new, s)
        # Canonicalize `{ reply = X; return true; }` (standalone or after `if (...)` / `else`) -> `return X;`
        s = re.sub(r'\{\s*reply\s*=\s*(.+?);\s*return true;\s*\}', r'return \1;', s)
        if s == 'return true;' or s == 'return false;':
            continue
        elif s.startswith('reply = '):
            s = 'return ' + s[len('reply = '):]
        out.append(s)
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description='Batch 6e four-gate C++ equivalence verifier.')
    ap.add_argument('--name', required=True)
    ap.add_argument('--before', nargs='+', required=True, help='Before file:start-end slice(s)')
    ap.add_argument('--after', nargs='+', required=True, help='After file:start-end slice(s) in execution order')
    ap.add_argument('--ignore-stmt', action='append', default=[], help='Regex for scaffold line to ignore in Gate 1')
    ap.add_argument('--rewrite', action='append', default=[], help='Mechanical rewrite old=>new applied in Gate 1')
    ap.add_argument('--ignore-str', action='append', default=[], help='Exact string literal allowed once in --after (e.g. LOG_TAG)')
    args = ap.parse_args()

    before_lines: List[str] = []
    for spec in args.before:
        before_lines.extend(read_slice(spec))
    after_lines: List[str] = []
    for spec in args.after:
        after_lines.extend(read_slice(spec))

    failed = False

    # Gate 1: Line-by-line move equivalence
    ign_res = [re.compile(p) for p in args.ignore_stmt]
    rewrites = [tuple(r.split('=>', 1)) for r in args.rewrite]
    b_norm = normalize_lines(before_lines, ign_res, [])
    a_norm = normalize_lines(after_lines, ign_res, rewrites)
    diff = list(difflib.unified_diff(b_norm, a_norm, fromfile='before', tofile='after', n=0, lineterm=''))
    diff_body = [d for d in diff if (d.startswith('+') or d.startswith('-')) and not d.startswith('+++') and not d.startswith('---')]
    print(f'[{args.name}] Gate 1 Move equiv:   before={len(b_norm)}, after={len(a_norm)}, unexpected_diff_lines={len(diff_body)}')
    if diff_body:
        for d in diff_body[:24]:
            print(f'    {d}')
        failed = True

    # Gate 2: String-literal multiset
    ign_strs = collections.Counter(args.ignore_str)
    b_str = extract_strings(before_lines, collections.Counter())
    a_str = extract_strings(after_lines, ign_strs)
    str_missing = b_str - a_str
    str_extra = a_str - b_str
    print(f'[{args.name}] Gate 2 Str literals: before={sum(b_str.values())} ({len(b_str)} unique), after={sum(a_str.values())} ({len(a_str)} unique), missing={sum(str_missing.values())}, extra={sum(str_extra.values())}')
    if str_missing or str_extra:
        for k, v in list(str_missing.items())[:10]:
            print(f'    - ({v}x) {k}')
        for k, v in list(str_extra.items())[:10]:
            print(f'    + ({v}x) {k}')
        failed = True

    # Gate 3 & 4: Branch order & preprocessor block parity
    b_br = extract_branches_and_pp(before_lines)
    a_br = extract_branches_and_pp(after_lines)
    b_cmds = [x[0] for x in b_br]
    a_cmds = [x[0] for x in a_br]
    order_ok = (b_cmds == a_cmds)
    pp_ok = (b_br == a_br)
    print(f'[{args.name}] Gate 3 Branch order: before={len(b_cmds)}, after={len(a_cmds)}, exact_match={order_ok}')
    if not order_ok:
        for d in list(difflib.unified_diff(b_cmds, a_cmds, n=1, lineterm=''))[:20]:
            print(f'    {d}')
        failed = True
    print(f'[{args.name}] Gate 4 Preproc blks: exact_match={pp_ok}')
    if not pp_ok:
        b_pp = [f'{c} @ {list(p)}' for c, p in b_br]
        a_pp = [f'{c} @ {list(p)}' for c, p in a_br]
        for d in list(difflib.unified_diff(b_pp, a_pp, n=1, lineterm=''))[:20]:
            print(f'    {d}')
        failed = True

    if failed:
        print(f'[{args.name}] RESULT: FAIL')
        return 1
    print(f'[{args.name}] RESULT: PASS (ALL 4 GATES PASSED)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
