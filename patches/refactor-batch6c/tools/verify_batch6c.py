#!/usr/bin/env python3
"""Move-equivalence, ListElement, and bidirectional scope verifier for Refactor Batch 6c.

Checks performed:
  1. Line-by-line move equivalence & translated-string multiset check between
     `--before` slice(s) and `--after` file.
  2. Strict `ListElement` check (Batch 6b Lesson 1): scans every `ListElement { ... }`
     block in `--after` and `--parent-after`; fails if any property value uses
     `qsTranslate(...)` or any non-constant script/function call (only literals,
     `qsTr`, `QT_TR_NOOP`, `QT_TRANSLATE_NOOP` are permitted).
  3. Bidirectional scope check (Batch 6b Lesson 2):
     - Forward: outer ids / top-level properties / functions / signals from
       `--parent-orig` (outside `--before`) must NOT appear undeclared in `--after`
       (except documented C++ singletons / context properties in `--allow-global`).
     - Reverse: inner ids declared in `--before` (other than preserved root id)
       must NOT appear bare in `--parent-after`.
"""

import argparse
import collections
import difflib
import re
import sys
from pathlib import Path
from typing import List, Set, Tuple


QSTR_RE = re.compile(r'\bqsTr\s*\(\s*("(?:[^"\\]|\\.)*")')
QSTRANSLATE_RE = re.compile(r'\bqsTranslate\s*\(\s*"(?:[^"\\]|\\.)*"\s*,\s*("(?:[^"\\]|\\.)*")')
QT_TR_NOOP_RE = re.compile(r'\bQT_TR_NOOP\s*\(\s*("(?:[^"\\]|\\.)*")')
QT_TRANSLATE_NOOP_RE = re.compile(r'\bQT_TRANSLATE_NOOP\s*\(\s*"(?:[^"\\]|\\.)*"\s*,\s*("(?:[^"\\]|\\.)*")')


def read_file_lines(path: str) -> List[str]:
    return Path(path).read_bytes().replace(b'\r\n', b'\n').decode('utf-8').splitlines()


def parse_slice_spec(spec: str) -> Tuple[str, int, int]:
    if ':' in spec and re.search(r':\d+-\d+$', spec):
        p_str, rng = spec.rsplit(':', 1)
        a, b = map(int, rng.split('-'))
        return p_str, a, b
    lines = read_file_lines(spec)
    return spec, 1, len(lines)


def read_slice(spec: str) -> List[str]:
    p_str, a, b = parse_slice_spec(spec)
    return read_file_lines(p_str)[a - 1 : b]


def strip_comments_and_strings(txt: str) -> str:
    txt = re.sub(r'"(?:[^"\\]|\\.)*"', '""', txt)
    txt = re.sub(r"'(?:[^'\\]|\\.)*'", "''", txt)
    txt = re.sub(r'//.*', '', txt)
    txt = re.sub(r'/\*.*?\*/', '', txt, flags=re.S)
    return txt


def extract_tr_strings(lines: List[str]) -> collections.Counter:
    txt = '\n'.join(lines)
    c = collections.Counter(QSTR_RE.findall(txt))
    c.update(QSTRANSLATE_RE.findall(txt))
    c.update(QT_TR_NOOP_RE.findall(txt))
    c.update(QT_TRANSLATE_NOOP_RE.findall(txt))
    return c


def check_list_elements(path_label: str, lines: List[str]) -> List[str]:
    """Return list of violation messages inside ListElement { ... } blocks."""
    violations: List[str] = []
    in_le = False
    depth = 0
    for idx, raw in enumerate(lines, 1):
        # Strip // comments outside strings for brace tracking
        no_str = re.sub(r'"(?:[^"\\]|\\.)*"', '""', raw)
        no_cmt = re.sub(r'//.*', '', no_str)
        if not in_le:
            if re.search(r'\bListElement\s*\{', no_cmt):
                in_le = True
                depth = no_cmt.count('{') - no_cmt.count('}')
                # Check inline body on the same line after '{'
                after_brace = raw[raw.find('{') + 1 :]
                body_part = after_brace.rsplit('}', 1)[0] if depth == 0 else after_brace
                if body_part.strip():
                    violations.extend(_check_le_line(path_label, idx, body_part))
                if depth <= 0:
                    in_le = False
            continue
        depth += no_cmt.count('{') - no_cmt.count('}')
        body_part = raw.rsplit('}', 1)[0] if depth <= 0 else raw
        if body_part.strip():
            violations.extend(_check_le_line(path_label, idx, body_part))
        if depth <= 0:
            in_le = False
    return violations


def _check_le_line(path_label: str, lineno: int, segment: str) -> List[str]:
    errs: List[str] = []
    # Split semicolon-separated properties on one line
    for part in segment.split(';'):
        s = part.strip()
        if not s or s.startswith('//'):
            continue
        if ':' not in s:
            continue
        _, val = s.split(':', 1)
        val = re.sub(r'//.*', '', val).strip()
        if not val:
            continue
        if 'qsTranslate(' in val:
            errs.append(f'{path_label}:{lineno}: forbidden qsTranslate() in ListElement: {s}')
            continue
        # Allowed: string/number/bool/null/array-of-literals, or qsTr/QT_TR_NOOP/QT_TRANSLATE_NOOP(...)
        allowed = (
            re.fullmatch(r'"(?:[^"\\]|\\.)*"', val)
            or re.fullmatch(r"'(?:[^'\\]|\\.)*'", val)
            or re.fullmatch(r'-?\d+(?:\.\d+)?', val)
            or val in ('true', 'false', 'null')
            or re.fullmatch(r'qsTr\s*\(\s*"(?:[^"\\]|\\.)*"\s*\)', val)
            or re.fullmatch(r'QT_TR_NOOP\s*\(\s*"(?:[^"\\]|\\.)*"\s*\)', val)
            or re.fullmatch(r'QT_TRANSLATE_NOOP\s*\(\s*"(?:[^"\\]|\\.)*"\s*,\s*"(?:[^"\\]|\\.)*"\s*\)', val)
        )
        if not allowed:
            errs.append(f'{path_label}:{lineno}: non-constant expression in ListElement: {s}')
    return errs


def normalize_after(lines: List[str], drop_after_lines: List[str], drop_res: List[re.Pattern], strip_inline_comps: List[str]) -> List[str]:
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
        if not s or s.startswith('import '):
            continue
        if drop_counts[s] > 0:
            drop_counts[s] -= 1
            continue
        if any(r.search(s) for r in drop_res):
            continue
        out.append(s)
    return out


def run_scope_checks(
    parent_orig_path: str,
    before_specs: List[str],
    after_lines: List[str],
    parent_after_path: str,
    preserved_root_id: str,
    allow_globals: Set[str],
) -> Tuple[List[str], List[str]]:
    orig_lines = read_file_lines(parent_orig_path)
    excluded_line_nums: Set[int] = set()
    for spec in before_specs:
        _, a, b = parse_slice_spec(spec)
        excluded_line_nums.update(range(a, b + 1))

    outside_lines = [orig_lines[i - 1] for i in range(1, len(orig_lines) + 1) if i not in excluded_line_nums]
    inside_lines = [orig_lines[i - 1] for i in range(1, len(orig_lines) + 1) if i in excluded_line_nums]

    outside_txt = '\n'.join(outside_lines)
    inside_txt = '\n'.join(inside_lines)
    after_txt = '\n'.join(after_lines)
    after_clean = strip_comments_and_strings(after_txt)

    # Identifiers declared inside the new file (ids, properties, functions, signals, local vars, params)
    after_ids = set(re.findall(r'^\s*id:\s*(\w+)', after_txt, re.M))
    after_props = set(re.findall(r'^\s*(?:readonly\s+|default\s+)?property\s+[\w.<>]+\s+(\w+)\s*:', after_txt, re.M))
    after_funcs = set(re.findall(r'^\s*function\s+(\w+)\s*\(', after_txt, re.M))
    after_sigs = set(re.findall(r'^\s*signal\s+(\w+)', after_txt, re.M))
    after_vars = set(re.findall(r'\b(?:var|let|const)\s+(\w+)\b', after_clean))
    after_declared = after_ids | after_props | after_funcs | after_sigs | after_vars

    # Outer symbols declared outside the slice in parent_orig
    outer_ids = set(re.findall(r'^\s*id:\s*(\w+)', outside_txt, re.M))
    outer_root_props = set(re.findall(r'^    (?:readonly\s+)?property\s+[\w.<>]+\s+(\w+)\s*:', outside_txt, re.M))
    outer_root_funcs = set(re.findall(r'^    function\s+(\w+)\s*\(', outside_txt, re.M))
    outer_root_sigs = set(re.findall(r'^    signal\s+(\w+)', outside_txt, re.M))

    # Exclude common QML built-in property names that naturally appear as `name:` bindings
    qml_builtin_ignore = {'width', 'height', 'x', 'y', 'z', 'visible', 'opacity', 'enabled', 'color', 'text', 'value', 'index', 'model', 'count', 'running', 'focus', 'active', 'checked', 'spacing', 'padding', 'radius', 'title', 'source', 'anchors', 'parent', 'data'}

    # Strip `propName:` binding keys and `function foo(param1, param2)` parameter lists from after_clean before scanning
    after_expr = re.sub(r'(?<![\w.])\w+\s*:(?!\s*//)', ':', after_clean)

    fwd_candidates = (outer_ids | outer_root_props | outer_root_funcs | outer_root_sigs) - after_declared - allow_globals - qml_builtin_ignore
    fwd_hits = sorted(s for s in fwd_candidates if re.search(rf'(?<![.\w]){re.escape(s)}\b', after_expr))

    # Reverse check: inner ids appearing bare in parent_after
    rev_hits: List[str] = []
    if parent_after_path:
        pa_lines = read_file_lines(parent_after_path)
        pa_clean = strip_comments_and_strings('\n'.join(pa_lines))
        pa_ids = set(re.findall(r'^\s*id:\s*(\w+)', '\n'.join(pa_lines), re.M))
        inner_ids = set(re.findall(r'^\s*id:\s*(\w+)', inside_txt, re.M))
        # Remove preserved root id and any id that legitimately still exists in parent_after
        check_rev = inner_ids - ({preserved_root_id} if preserved_root_id else set()) - pa_ids
        rev_hits = sorted(s for s in check_rev if re.search(rf'(?<![.\w]){re.escape(s)}\b', pa_clean))

    return fwd_hits, rev_hits


def main() -> int:
    ap = argparse.ArgumentParser(description='Batch 6c QML move-equiv + ListElement + bidirectional scope verifier.')
    ap.add_argument('--name', required=True)
    ap.add_argument('--before', nargs='+', required=True, help='One or more orig.qml:start-end slices')
    ap.add_argument('--after', required=True, help='Extracted QML file')
    ap.add_argument('--parent-orig', default='', help='Original parent QML file for scope check')
    ap.add_argument('--parent-after', default='', help='Modified parent QML file for reverse scope + ListElement check')
    ap.add_argument('--preserved-root-id', default='', help='Root id preserved on instantiation in parent')
    ap.add_argument('--allow-global', action='append', default=[], help='Allowed C++ singleton / context property / local param')
    ap.add_argument('--tr-context', default='', help='Expected qsTr -> qsTranslate("<ctx>", ...) context (Launcher only)')
    ap.add_argument('--replace', action='append', default=[], help='Regex replacement rule old=>new applied to --before')
    ap.add_argument('--drop-after', action='append', default=[], help='Exact stripped line allowed as new interface header in --after')
    ap.add_argument('--drop-after-re', action='append', default=[], help='Regex for stripped line allowed as new interface header in --after')
    ap.add_argument('--strip-inline-component', action='append', default=[], help='Inline component name to strip from --after')
    args = ap.parse_args()

    before_raw: List[str] = []
    for spec in args.before:
        before_raw.extend(read_slice(spec))
    after_raw = read_file_lines(args.after)

    failed = False

    # 1. Translated strings multiset check
    b_tr = extract_tr_strings(before_raw)
    a_tr = extract_tr_strings(after_raw)
    tr_missing = b_tr - a_tr
    tr_extra = a_tr - b_tr
    print(f'[{args.name}] Translated strings: before={sum(b_tr.values())} ({len(b_tr)} unique), after={sum(a_tr.values())} ({len(a_tr)} unique)')
    if tr_missing or tr_extra:
        print(f'  ERROR: missing={sum(tr_missing.values())}, extra={sum(tr_extra.values())}')
        failed = True

    # 2. Line-by-line body comparison
    rules: List[Tuple[str, str]] = [tuple(r.split('=>', 1)) for r in args.replace]
    b_norm = [ln.strip() for ln in before_raw if ln.strip()]
    tr_cnt = 0
    ref_cnt = 0
    b_trans = []
    for ln in b_norm:
        cur = ln
        if args.tr_context:
            nxt = re.sub(r'\bqsTr\s*\(', f'qsTranslate("{args.tr_context}", ', cur)
            if nxt != cur:
                tr_cnt += 1
                cur = nxt
        before_ref = cur
        for old, new in rules:
            cur = re.sub(old, new, cur)
        if cur != before_ref:
            ref_cnt += 1
        b_trans.append(cur)

    drop_res = [re.compile(p) for p in args.drop_after_re]
    a_norm = normalize_after(after_raw, args.drop_after, drop_res, args.strip_inline_component)

    diff = list(difflib.unified_diff(b_trans, a_norm, fromfile='before', tofile='after', n=0, lineterm=''))
    diff_body = [d for d in diff if (d.startswith('+') or d.startswith('-')) and not d.startswith('+++') and not d.startswith('---')]
    print(f'[{args.name}] Non-empty lines:    before={len(b_trans)}, after={len(a_norm)}, tr_lines={tr_cnt}, ref_lines={ref_cnt}, unexpected_diff_lines={len(diff_body)}')
    if diff_body:
        for d in diff_body[:20]:
            print(f'    {d}')
        failed = True

    # 3. ListElement check (Lesson 1)
    le_errs = check_list_elements(Path(args.after).name, after_raw)
    if args.parent_after:
        le_errs.extend(check_list_elements(Path(args.parent_after).name, read_file_lines(args.parent_after)))
    print(f'[{args.name}] ListElement check:  violations={len(le_errs)}')
    for e in le_errs[:20]:
        print(f'  ERROR: {e}')
    if le_errs:
        failed = True

    # 4. Bidirectional scope check (Lesson 2)
    if args.parent_orig:
        fwd_hits, rev_hits = run_scope_checks(
            args.parent_orig,
            args.before,
            after_raw,
            args.parent_after,
            args.preserved_root_id,
            set(args.allow_global),
        )
        print(f'[{args.name}] Scope check:        forward_undeclared={len(fwd_hits)} {fwd_hits}, reverse_bare_ids={len(rev_hits)} {rev_hits}')
        if fwd_hits or rev_hits:
            failed = True

    if failed:
        print(f'[{args.name}] RESULT: FAIL')
        return 1
    print(f'[{args.name}] RESULT: PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
