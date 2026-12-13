#!/usr/bin/env python3
"""Line-by-line move-equivalence verifier for Refactor Batch 6b (QML page splits).

Compares an extracted QML file (`--after`) against the original slice in the
parent QML file (`--before file:start-end`), verifying that:
  1. After stripping the outer `Component { id: ... }` wrapper from `--before`
     and stripping `import` / newly added root interface lines from `--after`,
     every single body line matches 1-to-1 once the explicitly declared
     scope/translation substitutions (`--replace old=>new`) are applied.
  2. Every translated string literal (`qsTr("...")` -> `qsTranslate("ctx", "...")`)
     is preserved character-for-character with identical multiset counts.
"""

import argparse
import collections
import difflib
import re
import sys
from pathlib import Path
from typing import List, Tuple


QSTR_RE = re.compile(r'\bqsTr\s*\(\s*("(?:[^"\\]|\\.)*")')
QSTRANSLATE_RE = re.compile(r'\bqsTranslate\s*\(\s*"(?:[^"\\]|\\.)*"\s*,\s*("(?:[^"\\]|\\.)*")')


def read_slice(spec: str) -> List[str]:
    if ':' in spec and re.search(r':\d+-\d+$', spec):
        p_str, rng = spec.rsplit(':', 1)
        a, b = map(int, rng.split('-'))
        lines = Path(p_str).read_bytes().replace(b'\r\n', b'\n').decode('utf-8').splitlines()
        return lines[a - 1 : b]
    return Path(spec).read_bytes().replace(b'\r\n', b'\n').decode('utf-8').splitlines()


def extract_tr_strings(lines: List[str]) -> collections.Counter:
    txt = '\n'.join(lines)
    c = collections.Counter(QSTR_RE.findall(txt))
    c.update(QSTRANSLATE_RE.findall(txt))
    return c


def normalize_before(lines: List[str], strip_component_wrapper: bool) -> List[str]:
    out = list(lines)
    if strip_component_wrapper:
        # Drop leading `Component {`, `id: xxxComponent`, optional blank lines, and trailing `}`
        while out and not out[0].strip():
            out.pop(0)
        if out and out[0].strip() == 'Component {':
            out.pop(0)
        if out and re.match(r'^id:\s*\w+$', out[0].strip()):
            out.pop(0)
        while out and not out[0].strip():
            out.pop(0)
        while out and not out[-1].strip():
            out.pop()
        if out and out[-1].strip() == '}':
            out.pop()
    return [ln.strip() for ln in out if ln.strip()]


def normalize_after(lines: List[str], drop_after_lines: List[str], strip_inline_comps: List[str]) -> List[str]:
    drop_counts = collections.Counter(s.strip() for s in drop_after_lines)
    comp_re = re.compile(r'^component\s+(' + '|'.join(re.escape(c) for c in strip_inline_comps) + r')\s*:') if strip_inline_comps else None
    out = []
    skipping_depth = 0
    for ln in lines:
        s = ln.strip()
        if skipping_depth > 0:
            skipping_depth += s.count('{') - s.count('}')
            continue
        if comp_re and comp_re.match(s):
            skipping_depth = s.count('{') - s.count('}')
            continue
        if not s:
            continue
        if s.startswith('import '):
            continue
        if drop_counts[s] > 0:
            drop_counts[s] -= 1
            continue
        out.append(s)
    return out


def apply_replacements(lines: List[str], rules: List[Tuple[str, str]], tr_ctx: str) -> Tuple[List[str], int, int]:
    tr_changes = 0
    ref_changes = 0
    out = []
    for ln in lines:
        cur = ln
        if tr_ctx:
            nxt = re.sub(r'\bqsTr\s*\(', f'qsTranslate("{tr_ctx}", ', cur)
            if nxt != cur:
                tr_changes += 1
                cur = nxt
        before_ref = cur
        for old, new in rules:
            cur = re.sub(old, new, cur)
        if cur != before_ref:
            ref_changes += 1
        out.append(cur)
    return out, tr_changes, ref_changes


def main() -> int:
    ap = argparse.ArgumentParser(description='Batch 6b QML line-by-line move-equivalence checker.')
    ap.add_argument('--name', required=True)
    ap.add_argument('--before', nargs='+', required=True, help='One or more orig.qml:start-end slices')
    ap.add_argument('--after', required=True, help='extracted.qml')
    ap.add_argument('--strip-component', action='store_true', help='Strip outer Component { id: ... } wrapper from --before')
    ap.add_argument('--tr-context', default='', help='Expected qsTr -> qsTranslate("<ctx>", ...) context')
    ap.add_argument('--replace', action='append', default=[], help='Regex replacement rule old=>new applied to --before')
    ap.add_argument('--drop-after', action='append', default=[], help='Exact stripped line allowed as new interface header in --after')
    ap.add_argument('--drop-after-re', action='append', default=[], help='Regex for stripped line allowed as new interface header in --after')
    ap.add_argument('--strip-inline-component', action='append', default=[], help='Inline component name (e.g. CusButton) to strip from --after')
    args = ap.parse_args()

    before_raw: List[str] = []
    for spec in args.before:
        before_raw.extend(read_slice(spec))
    after_raw = read_slice(args.after)

    # 1. Translation string multiset check
    b_tr = extract_tr_strings(before_raw)
    a_tr = extract_tr_strings(after_raw)
    tr_missing = b_tr - a_tr
    tr_extra = a_tr - b_tr
    print(f'[{args.name}] Translated strings: before={sum(b_tr.values())} ({len(b_tr)} unique), after={sum(a_tr.values())} ({len(a_tr)} unique)')
    if tr_missing or tr_extra:
        print(f'  ERROR: missing={sum(tr_missing.values())}, extra={sum(tr_extra.values())}')
        for k, v in list(tr_missing.items())[:10]:
            print(f'    - ({v}x) {k}')
        for k, v in list(tr_extra.items())[:10]:
            print(f'    + ({v}x) {k}')
        return 1

    # 2. Line-by-line body comparison
    rules: List[Tuple[str, str]] = []
    for r in args.replace:
        old, new = r.split('=>', 1)
        rules.append((old, new))

    b_norm = normalize_before(before_raw, args.strip_component)
    b_trans, tr_cnt, ref_cnt = apply_replacements(b_norm, rules, args.tr_context)
    a_norm = normalize_after(after_raw, args.drop_after, args.strip_inline_component)
    if args.drop_after_re:
        drop_res = [re.compile(p) for p in args.drop_after_re]
        a_norm = [ln for ln in a_norm if not any(r.search(ln) for r in drop_res)]

    diff = list(difflib.unified_diff(b_trans, a_norm, fromfile='before(normalized)', tofile='after(normalized)', n=0, lineterm=''))
    diff_body = [d for d in diff if (d.startswith('+') or d.startswith('-')) and not d.startswith('+++') and not d.startswith('---')]

    print(f'[{args.name}] Non-empty lines:    before={len(b_trans)}, after={len(a_norm)}, tr_lines={tr_cnt}, ref_lines={ref_cnt}, unexpected_diff_lines={len(diff_body)}')
    if diff_body:
        print('  Unexpected diffs (first 30):')
        for d in diff_body[:30]:
            print(f'    {d}')
        return 2

    print(f'[{args.name}] RESULT: PASS (0 unexpected line diffs, 100% translation strings preserved)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
