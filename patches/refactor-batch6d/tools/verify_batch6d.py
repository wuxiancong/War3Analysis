#!/usr/bin/env python3
"""Six-gate static verifier for Refactor Batch 6d (RoomComponent.qml splits).

Automates every lesson from Batch 4a, 6b, and 6c; any gate failure exits non-zero:
  1. Line-by-line move equivalence & translated-string multiset (RHS-only replacements).
  2. LHS property-name multiset check (Batch 6c Lesson 3): forbids any accidental
     mutation of property names on the left-hand side of `:`.
  3. Bidirectional scope check (Batch 6b Lesson 2):
     - Forward: zero undeclared outer ids / root properties / functions / signals.
     - Reverse: zero bare inner ids remaining in modified parent file.
  4. `War3Launcher.*` import completeness check (Batch 6c Lesson 4): every
     `War3Launcher.<Name>` singleton/type referenced in `--after` must be imported.
  5. Strict `ListElement` constant check (Batch 6b Lesson 1): forbids `qsTranslate(`
     and non-constant expressions inside `ListElement { ... }`.
  6. Single root `id` check (Batch 4a Lesson 5): root element must have strictly 1 `id:`.
"""

import argparse
import collections
import difflib
import re
import sys
from pathlib import Path
from typing import Counter, List, Set, Tuple


QSTR_RE = re.compile(r'\bqsTr\s*\(\s*("(?:[^"\\]|\\.)*")')
QSTRANSLATE_RE = re.compile(r'\bqsTranslate\s*\(\s*"(?:[^"\\]|\\.)*"\s*,\s*("(?:[^"\\]|\\.)*")')
QT_TR_NOOP_RE = re.compile(r'\bQT_TR_NOOP\s*\(\s*("(?:[^"\\]|\\.)*")')
QT_TRANSLATE_NOOP_RE = re.compile(r'\bQT_TRANSLATE_NOOP\s*\(\s*"(?:[^"\\]|\\.)*"\s*,\s*("(?:[^"\\]|\\.)*")')

# Matches a QML property binding line `propName: rhs` (not `case x:` / `default:` / ternary)
LHS_BIND_RE = re.compile(r'^([A-Za-z_][\w.]*)(\s*:(?!:))(.*)$')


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


def replace_rhs_only(line: str, rules: List[Tuple[str, str]], tr_ctx: str) -> Tuple[str, bool, bool]:
    """Apply tr_ctx and regex rules ONLY to RHS of QML property bindings (never LHS key)."""
    m = LHS_BIND_RE.match(line)
    # Exclude JS switch labels (`default:`, `case ...:`) and property declarations (`property ... name:`)
    is_binding = (
        m is not None
        and m.group(1) != 'default'
        and not line.startswith('case ')
        and not line.startswith('property ')
        and not line.startswith('readonly property ')
        and not line.startswith('default property ')
    )
    if is_binding:
        prefix = m.group(1) + m.group(2)
        rhs = m.group(3)
    else:
        prefix = ''
        rhs = line

    cur = rhs
    tr_hit = False
    if tr_ctx:
        nxt = re.sub(r'\bqsTr\s*\(', f'qsTranslate("{tr_ctx}", ', cur)
        if nxt != cur:
            tr_hit = True
            cur = nxt
    before_ref = cur
    for old, new in rules:
        cur = re.sub(old, new, cur)
    ref_hit = (cur != before_ref)
    return prefix + cur, tr_hit, ref_hit


def extract_lhs_names(lines: List[str]) -> Counter[str]:
    """Extract multiset of all QML LHS property names (before `:`) in non-comment lines."""
    c: Counter[str] = collections.Counter()
    in_block_cmt = False
    for raw in lines:
        s = raw.strip()
        if in_block_cmt:
            if '*/' in s:
                in_block_cmt = False
            continue
        if s.startswith('/*'):
            if '*/' not in s:
                in_block_cmt = True
            continue
        if not s or s.startswith('//') or s.startswith('import '):
            continue
        if s.startswith(('property ', 'readonly property ', 'default property ', 'case ', 'default:', 'function ', 'signal ', 'component ')):
            continue
        # Strip inline // comments before checking
        m = LHS_BIND_RE.match(s)
        if m:
            lhs = m.group(1)
            # Ignore object literal keys or ternary fragments where lhs is a keyword
            if lhs not in ('return', 'var', 'let', 'const', 'if', 'else', 'for', 'while', 'switch'):
                c[lhs] += 1
    return c


def check_root_single_id(lines: List[str]) -> Tuple[int, List[str]]:
    """Count `id:` declarations directly inside the root QML element (depth == 1)."""
    depth = 0
    started = False
    root_ids: List[str] = []
    for raw in lines:
        no_str = re.sub(r'"(?:[^"\\]|\\.)*"', '""', raw)
        no_cmt = re.sub(r'//.*', '', no_str)
        if not started:
            if '{' in no_cmt:
                started = True
                depth += no_cmt.count('{') - no_cmt.count('}')
            continue
        if depth == 1:
            m = re.match(r'^\s*id:\s*(\w+)', no_cmt)
            if m:
                root_ids.append(m.group(1))
        depth += no_cmt.count('{') - no_cmt.count('}')
        if depth <= 0:
            break
    return len(root_ids), root_ids


def check_war3launcher_imports(parent_orig_path: str, after_lines: List[str]) -> List[str]:
    orig_txt = '\n'.join(read_file_lines(parent_orig_path)[:40])
    all_wl = sorted(set(re.findall(r'^import\s+War3Launcher\.(\w+)\s+1\.0', orig_txt, re.M)))
    after_txt = '\n'.join(after_lines)
    imported_wl = set(re.findall(r'^import\s+War3Launcher\.(\w+)\s+1\.0', after_txt, re.M))
    body_only = '\n'.join(ln for ln in after_lines if not ln.lstrip().startswith('import '))
    clean_body = strip_comments_and_strings(body_only)
    missing = [m for m in all_wl if re.search(rf'\b{re.escape(m)}\b', clean_body) and m not in imported_wl]
    return missing


def check_list_elements(path_label: str, lines: List[str]) -> List[str]:
    violations: List[str] = []
    in_le = False
    depth = 0
    for idx, raw in enumerate(lines, 1):
        no_str = re.sub(r'"(?:[^"\\]|\\.)*"', '""', raw)
        no_cmt = re.sub(r'//.*', '', no_str)
        if not in_le:
            if re.search(r'\bListElement\s*\{', no_cmt):
                in_le = True
                depth = no_cmt.count('{') - no_cmt.count('}')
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
    for part in segment.split(';'):
        s = part.strip()
        if not s or s.startswith('//') or ':' not in s:
            continue
        _, val = s.split(':', 1)
        val = re.sub(r'//.*', '', val).strip()
        if not val:
            continue
        if 'qsTranslate(' in val:
            errs.append(f'{path_label}:{lineno}: forbidden qsTranslate() in ListElement: {s}')
            continue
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


def extract_tr_strings(lines: List[str]) -> collections.Counter:
    txt = '\n'.join(lines)
    c = collections.Counter(QSTR_RE.findall(txt))
    c.update(QSTRANSLATE_RE.findall(txt))
    c.update(QT_TR_NOOP_RE.findall(txt))
    c.update(QT_TRANSLATE_NOOP_RE.findall(txt))
    return c


def normalize_after(lines: List[str], drop_after_lines: List[str], drop_res: List[re.Pattern]) -> List[str]:
    drop_counts = collections.Counter(s.strip() for s in drop_after_lines)
    out = []
    for ln in lines:
        s = ln.strip()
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

    after_ids = set(re.findall(r'^\s*id:\s*(\w+)', after_txt, re.M))
    after_props = set(re.findall(r'^\s*(?:readonly\s+|default\s+)?property\s+[\w.<>]+\s+(\w+)\s*:', after_txt, re.M))
    after_funcs = set(re.findall(r'^\s*function\s+(\w+)\s*\(', after_txt, re.M))
    after_sigs = set(re.findall(r'^\s*signal\s+(\w+)', after_txt, re.M))
    after_vars = set(re.findall(r'\b(?:var|let|const)\s+(\w+)\b', after_clean))
    after_declared = after_ids | after_props | after_funcs | after_sigs | after_vars

    outer_ids = set(re.findall(r'^\s*id:\s*(\w+)', outside_txt, re.M))
    outer_root_props = set(re.findall(r'^    (?:readonly\s+)?property\s+[\w.<>]+\s+(\w+)\s*:', outside_txt, re.M))
    outer_root_funcs = set(re.findall(r'^    function\s+(\w+)\s*\(', outside_txt, re.M))
    outer_root_sigs = set(re.findall(r'^    signal\s+(\w+)', outside_txt, re.M))

    qml_builtin_ignore = {'width', 'height', 'x', 'y', 'z', 'visible', 'opacity', 'enabled', 'color', 'text', 'value', 'index', 'model', 'count', 'running', 'focus', 'active', 'checked', 'spacing', 'padding', 'radius', 'title', 'source', 'anchors', 'parent', 'data'}

    after_expr = re.sub(r'(?<![\w.])\w+\s*:(?!\s*//)', ':', after_clean)
    fwd_candidates = (outer_ids | outer_root_props | outer_root_funcs | outer_root_sigs) - after_declared - allow_globals - qml_builtin_ignore
    fwd_hits = sorted(s for s in fwd_candidates if re.search(rf'(?<![.\w]){re.escape(s)}\b', after_expr))

    rev_hits: List[str] = []
    if parent_after_path:
        pa_lines = read_file_lines(parent_after_path)
        pa_clean = strip_comments_and_strings('\n'.join(pa_lines))
        pa_ids = set(re.findall(r'^\s*id:\s*(\w+)', '\n'.join(pa_lines), re.M))
        inner_ids = set(re.findall(r'^\s*id:\s*(\w+)', inside_txt, re.M))
        check_rev = inner_ids - ({preserved_root_id} if preserved_root_id else set()) - pa_ids
        rev_hits = sorted(s for s in check_rev if re.search(rf'(?<![.\w]){re.escape(s)}\b', pa_clean))

    return fwd_hits, rev_hits


def main() -> int:
    ap = argparse.ArgumentParser(description='Batch 6d six-gate QML verifier.')
    ap.add_argument('--name', required=True)
    ap.add_argument('--before', nargs='+', required=True, help='One or more orig.qml:start-end slices')
    ap.add_argument('--after', required=True, help='Extracted QML file')
    ap.add_argument('--parent-orig', required=True, help='Original parent QML file')
    ap.add_argument('--parent-after', required=True, help='Modified parent QML file')
    ap.add_argument('--preserved-root-id', default='', help='Root id preserved on instantiation in parent')
    ap.add_argument('--allow-global', action='append', default=[], help='Allowed global/local identifier')
    ap.add_argument('--allow-lhs', action='append', default=[], help='Expected new LHS property binding on child instantiations')
    ap.add_argument('--tr-context', default='RoomComponent', help='Expected qsTr -> qsTranslate("<ctx>", ...)')
    ap.add_argument('--replace', action='append', default=[], help='Regex rule old=>new applied to RHS only')
    ap.add_argument('--drop-after', action='append', default=[], help='Exact stripped line allowed as new interface header')
    ap.add_argument('--drop-after-re', action='append', default=[], help='Regex for stripped line allowed as new interface header')
    args = ap.parse_args()

    before_raw: List[str] = []
    for spec in args.before:
        before_raw.extend(read_slice(spec))
    after_raw = read_file_lines(args.after)

    failed = False

    # Gate 1: Translated strings & line-by-line move equivalence (RHS-only)
    b_tr = extract_tr_strings(before_raw)
    a_tr = extract_tr_strings(after_raw)
    print(f'[{args.name}] Gate 1a Tr strings:  before={sum(b_tr.values())} ({len(b_tr)} unique), after={sum(a_tr.values())} ({len(a_tr)} unique)')
    if b_tr != a_tr:
        print(f'  ERROR: missing={b_tr - a_tr}, extra={a_tr - b_tr}')
        failed = True

    rules: List[Tuple[str, str]] = [tuple(r.split('=>', 1)) for r in args.replace]
    b_norm = [ln.strip() for ln in before_raw if ln.strip()]
    tr_cnt = 0
    ref_cnt = 0
    b_trans = []
    for ln in b_norm:
        out_ln, tr_hit, ref_hit = replace_rhs_only(ln, rules, args.tr_context)
        if tr_hit:
            tr_cnt += 1
        if ref_hit:
            ref_cnt += 1
        b_trans.append(out_ln)

    drop_res = [re.compile(p) for p in args.drop_after_re]
    a_norm = normalize_after(after_raw, args.drop_after, drop_res)
    diff = list(difflib.unified_diff(b_trans, a_norm, fromfile='before', tofile='after', n=0, lineterm=''))
    diff_body = [d for d in diff if (d.startswith('+') or d.startswith('-')) and not d.startswith('+++') and not d.startswith('---')]
    print(f'[{args.name}] Gate 1b Move equiv:  before={len(b_trans)}, after={len(a_norm)}, tr_lines={tr_cnt}, ref_lines={ref_cnt}, unexpected_diff_lines={len(diff_body)}')
    if diff_body:
        for d in diff_body[:20]:
            print(f'    {d}')
        failed = True

    # Gate 2: LHS property-name multiset check (Lesson 3)
    b_lhs = extract_lhs_names(before_raw)
    a_lhs = extract_lhs_names(after_raw)
    for k in args.allow_lhs:
        if a_lhs[k] > b_lhs[k]:
            a_lhs[k] -= 1
            if a_lhs[k] == 0:
                del a_lhs[k]
    lhs_missing = b_lhs - a_lhs
    lhs_extra = a_lhs - b_lhs
    print(f'[{args.name}] Gate 2  LHS props:   before={sum(b_lhs.values())}, after={sum(a_lhs.values())}, missing={dict(lhs_missing)}, extra={dict(lhs_extra)}')
    if lhs_missing or lhs_extra:
        failed = True

    # Gate 3: Bidirectional scope check (Lesson 2)
    fwd_hits, rev_hits = run_scope_checks(
        args.parent_orig, args.before, after_raw, args.parent_after, args.preserved_root_id, set(args.allow_global)
    )
    print(f'[{args.name}] Gate 3  Scope:       forward_undeclared={len(fwd_hits)} {fwd_hits}, reverse_bare_ids={len(rev_hits)} {rev_hits}')
    if fwd_hits or rev_hits:
        failed = True

    # Gate 4: War3Launcher.* import completeness check (Lesson 4)
    missing_imports = check_war3launcher_imports(args.parent_orig, after_raw)
    print(f'[{args.name}] Gate 4  Imports:     missing_war3launcher_imports={len(missing_imports)} {missing_imports}')
    if missing_imports:
        failed = True

    # Gate 5: ListElement check (Lesson 1)
    le_errs = check_list_elements(Path(args.after).name, after_raw)
    le_errs.extend(check_list_elements(Path(args.parent_after).name, read_file_lines(args.parent_after)))
    print(f'[{args.name}] Gate 5  ListElement: violations={len(le_errs)}')
    for e in le_errs[:20]:
        print(f'  ERROR: {e}')
    if le_errs:
        failed = True

    # Gate 6: Single root id check (Lesson 5)
    root_id_cnt, root_ids = check_root_single_id(after_raw)
    print(f'[{args.name}] Gate 6  Root id:     count={root_id_cnt} {root_ids}')
    if root_id_cnt != 1:
        failed = True

    if failed:
        print(f'[{args.name}] RESULT: FAIL')
        return 1
    print(f'[{args.name}] RESULT: PASS (ALL 6 GATES PASSED)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
