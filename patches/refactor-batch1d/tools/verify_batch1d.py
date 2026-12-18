#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Grok Batch 1d equivalence gates for the StatsPage.qml inline-component split.

Fails with a non-zero exit if any requested gate fails.
"""
from __future__ import annotations

import argparse
import collections
import re
import subprocess
import sys
from pathlib import Path

NAMES = ("HeroSkillEquipPanel", "PacketStreamPanel", "TrajMap")
ROOT_ID = {
    "HeroSkillEquipPanel": "hsep",
    "PacketStreamPanel": "psp",
    "TrajMap": "tm",
}
COMMENT = [
    "    // 外层颜色和窗口原来靠内联作用域看见。",
    "    // 拆出后改成根属性并绑到 page，page 为空时沿用 StatsPage 的初始值。",
]
PROP_LINE = {
    "clrBorder": '    readonly property color clrBorder: page ? page.clrBorder : "#2D2D2D"',
    "clrPrimary": '    readonly property color clrPrimary: page ? page.clrPrimary : "#4CAF50"',
    "clrTextMain": '    readonly property color clrTextMain: page ? page.clrTextMain : "#EEEEEE"',
    "clrTextDim": '    readonly property color clrTextDim: page ? page.clrTextDim : "#999999"',
    "rootWindow": "    property var rootWindow: page ? page.rootWindow : null",
}
CONTEXT_PROPS = {"war3bot", "logger", "matchStats", "dbAdmin", "testResults"}
ITEM_API = {
    "x", "y", "z", "width", "height", "implicitWidth", "implicitHeight",
    "visible", "opacity", "enabled", "clip", "scale", "rotation", "anchors",
    "parent", "children", "focus", "activeFocus", "objectName", "state",
}
QMLLINT = Path(r"D:\Qt\5.15.2\msvc2019\bin\qmllint.exe")
WORD_RE = re.compile(r"\b[A-Za-z_]\w*\b")


def read_lines(path: Path):
    blob = path.read_bytes()
    if blob.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"BOM in {path}")
    return blob.decode("utf-8").splitlines(), blob


def strip_code(text: str) -> str:
    out = []
    i = 0
    while i < len(text):
        if text.startswith("//", i):
            break
        if text[i] == '"':
            out.append(" ")
            i += 1
            while i < len(text) and text[i] != '"':
                if text[i] == "\\":
                    i += 2
                    continue
                i += 1
            i += 1
            continue
        out.append(text[i])
        i += 1
    return "".join(out)


def brace_end(lines, start):
    depth = 0
    seen = False
    for i in range(start, len(lines)):
        text = strip_code(lines[i])
        for ch in text:
            if ch == "{":
                depth += 1
                seen = True
            elif ch == "}":
                depth -= 1
                if seen and depth == 0:
                    return i
    raise SystemExit(f"no closing brace from {start + 1}")


def find_component(lines, name):
    prefix = f"component {name}:"
    for i, ln in enumerate(lines):
        if prefix in ln and ln.strip().startswith("component "):
            return i, brace_end(lines, i)
    raise SystemExit(f"baseline missing {name}")


def dedent_component(lines, name):
    start, end = find_component(lines, name)
    first = lines[start]
    m = re.match(r"\s*component\s+" + name + r"\s*:\s*(.+)$", first)
    if not m:
        raise SystemExit(f"bad header {first}")
    body = [m.group(1)]
    for ln in lines[start + 1 : end + 1]:
        if ln.strip() == "":
            body.append("")
        elif ln.startswith("    "):
            body.append(ln[4:])
        else:
            raise SystemExit(f"short indent in {name}: {ln}")
    return body


def new_body(lines, name):
    allowed = set(COMMENT)
    allowed.update(PROP_LINE.values())
    start = next(i for i, ln in enumerate(lines) if ln.startswith("Rectangle {"))
    kept = []
    removed = []
    for ln in lines[start:]:
        if ln in allowed:
            removed.append(ln)
            continue
        kept.append(ln)
    return kept, removed


def outer_names(lines):
    ranges = []
    for name in NAMES:
        ranges.append(find_component(lines, name))
    def inside(i):
        return any(a <= i <= b for a, b in ranges)
    names = set()
    prop_re = re.compile(r"^    (?:readonly\s+|default\s+)?property\s+\S+\s+(\w+)")
    fn_re = re.compile(r"^    function\s+(\w+)")
    sig_re = re.compile(r"^    signal\s+(\w+)")
    for i, ln in enumerate(lines):
        if inside(i):
            continue
        for rx in (prop_re, fn_re, sig_re):
            m = rx.match(ln)
            if m:
                names.add(m.group(1))
        m = re.search(r"\bid\s*:\s*(\w+)", ln)
        if m:
            names.add(m.group(1))
    return names


def local_names(lines):
    names = set()
    prop_re = re.compile(r"(?:readonly\s+|default\s+)?property\s+\S+\s+(\w+)")
    for ln in lines:
        code = strip_code(ln)
        m = prop_re.search(code)
        if m:
            names.add(m.group(1))
        m = re.search(r"\bfunction\s+(\w+)\s*\(([^)]*)\)", code)
        if m:
            names.add(m.group(1))
            for part in m.group(2).split(","):
                tok = part.strip().split(" ")[-1].strip()
                if tok:
                    names.add(tok)
        m = re.search(r"\bsignal\s+(\w+)", code)
        if m:
            names.add(m.group(1))
        m = re.search(r"\bid\s*:\s*(\w+)", code)
        if m:
            names.add(m.group(1))
        for m in re.finditer(r"\b(?:var|let|const)\s+(\w+)", code):
            names.add(m.group(1))
    return names


def unqualified_hits(lines, banned):
    hits = []
    for idx, ln in enumerate(lines, 1):
        code = strip_code(ln)
        for m in WORD_RE.finditer(code):
            word = m.group(0)
            if word not in banned:
                continue
            prev = code[: m.start()].rstrip()
            if prev.endswith("."):
                continue
            hits.append((idx, word, ln.strip()[:160]))
    return hits


def root_api(lines):
    api = set(ITEM_API)
    prop_re = re.compile(r"^    (?:readonly\s+|default\s+)?property\s+\S+\s+(\w+)")
    for ln in lines:
        m = prop_re.match(ln)
        if m:
            api.add(m.group(1))
        m = re.match(r"    function\s+(\w+)", ln)
        if m:
            api.add(m.group(1))
        m = re.match(r"    signal\s+(\w+)", ln)
        if m:
            api.add(m.group(1))
    return api


def instantiation_blocks(lines):
    blocks = []
    i = 0
    while i < len(lines):
        m = re.match(r"(\s*)(?:[\w.]+\s*:\s*)?(HeroSkillEquipPanel|PacketStreamPanel|TrajMap)\s*\{", lines[i])
        if not m:
            i += 1
            continue
        end = brace_end(lines, i)
        blocks.append((m.group(2), lines[i : end + 1], len(m.group(1))))
        i = end + 1
    return blocks


def list_element_problems(lines):
    problems = []
    i = 0
    while i < len(lines):
        if not re.search(r"\bListElement\s*\{", strip_code(lines[i])):
            i += 1
            continue
        end = brace_end(lines, i)
        for j in range(i, end + 1):
            code = strip_code(lines[j])
            if "qsTranslate(" in code:
                problems.append((j + 1, "qsTranslate", lines[j].strip()[:160]))
            # function-call-like tokens other than the allowed translation helpers
            for m in re.finditer(r"\b([A-Za-z_]\w*)\s*\(", code):
                if m.group(1) not in {"qsTr", "QT_TR_NOOP", "QT_TRANSLATE_NOOP"}:
                    problems.append((j + 1, m.group(1), lines[j].strip()[:160]))
        i = end + 1
    return problems


def path_problems(lines, repo_root: Path):
    problems = []
    for idx, ln in enumerate(lines, 1):
        for m in re.finditer(r'"([^"\\]*(?:\\.[^"\\]*)*)"', ln):
            text = m.group(1)
            if "images/" not in text and not text.startswith("../") and not text.startswith("./"):
                continue
            if text.startswith("qrc:/images/"):
                rel = text[len("qrc:/") :]
                if not (repo_root / rel.replace("/", "\\")).exists() and not (repo_root / rel).exists():
                    # qrc path may live only as a qrc entry; checked separately
                    qrc = (repo_root / "resources.qrc").read_text(encoding="utf-8")
                    if f"<file>{rel}</file>" not in qrc:
                        problems.append((idx, text))
                continue
            if text.startswith("qrc:/" ):
                continue
            problems.append((idx, text))
    return problems


def compiler_warnings(log_text: str):
    pat = re.compile(r"warning (C\d+): (.*)")
    counts = collections.Counter()
    for m in pat.finditer(log_text):
        counts[f"{m.group(1)}: {m.group(2).strip()}"] += 1
    return counts


def compiler_errors(log_text: str) -> int:
    return len(re.findall(r"(?:error [A-Z]\d+|error LNK\d+|fatal error [A-Z]\d+)", log_text))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--baseline-qml", required=True)
    ap.add_argument("--split-dir", required=True)
    ap.add_argument("--qmllint", action="store_true")
    ap.add_argument("--build-log", action="append", default=[])
    args = ap.parse_args()

    base_lines, _ = read_lines(Path(args.baseline_qml))
    split = Path(args.split_dir)
    failed = False

    print("[Gate 1] body equivalence")
    for name in NAMES:
        old = dedent_component(base_lines, name)
        new_lines, _ = read_lines(split / "components" / "stats" / f"{name}.qml")
        got, removed = new_body(new_lines, name)
        if old != got:
            failed = True
            print(f"  DIFF {name} old={len(old)} new={len(got)} stripped={len(removed)}")
            sm = __import__("difflib").SequenceMatcher(a=old, b=got)
            shown = 0
            for tag, i1, i2, j1, j2 in sm.get_opcodes():
                if tag == "equal":
                    continue
                for ln in old[i1:i2]:
                    print(f"  - {ln}")
                    shown += 1
                    if shown > 30:
                        break
                for ln in got[j1:j2]:
                    print(f"  + {ln}")
                    shown += 1
                    if shown > 30:
                        break
                if shown > 30:
                    break
        else:
            print(f"  {name}: identical after allowed header/property lines ({len(removed)} injected)")
    if not failed:
        print("[Gate 1] PASS")

    print("[Gate 2] forward scope")
    outer = outer_names(base_lines)
    scope_bad = False
    for name in NAMES:
        new_lines, _ = read_lines(split / "components" / "stats" / f"{name}.qml")
        local = local_names(new_lines)
        banned = outer - local - CONTEXT_PROPS
        hits = unqualified_hits(new_lines, banned)
        if hits:
            scope_bad = True
            print(f"  FAIL {name} {len(hits)}")
            for row in hits[:12]:
                print("   ", row)
        else:
            print(f"  {name}: no bare outer names")
    if scope_bad:
        failed = True
    else:
        print("[Gate 2] PASS")

    print("[Gate 3] reverse scope")
    page_lines, _ = read_lines(split / "components" / "StatsPage.qml")
    apis = {}
    for name in NAMES:
        new_lines, _ = read_lines(split / "components" / "stats" / f"{name}.qml")
        apis[name] = root_api(new_lines)
    rev_bad = False
    blocks = instantiation_blocks(page_lines)
    print(f"  instantiations={len(blocks)}")
    instance_ids = {}
    for type_name, block, indent in blocks:
        api = apis[type_name]
        child_indent = indent + 4
        for ln in block[1:]:
            if not ln.startswith(" " * child_indent) or ln.startswith(" " * (child_indent + 1)):
                continue
            code = strip_code(ln).strip()
            m = re.match(r"id\s*:\s*(\w+)", code)
            if m:
                instance_ids[m.group(1)] = type_name
                continue
            m = re.match(r"on([A-Z]\w*)\s*:", code)
            if m:
                signal = m.group(1)[0].lower() + m.group(1)[1:]
                if signal not in api:
                    rev_bad = True
                    print(f"  missing signal {type_name}.{signal} from {code}")
                continue
            m = re.match(r"(\w+)\s*:", code)
            if m and m.group(1) not in api and not code.startswith("Layout"):
                # attached properties and signal handlers already handled; skip known attached
                if m.group(1) not in {"Layout", "anchors", "border", "font"}:
                    rev_bad = True
                    print(f"  missing member {type_name}.{m.group(1)} from {code}")
    page_text_codes = [strip_code(ln) for ln in page_lines]
    for inst_id, type_name in instance_ids.items():
        api = apis[type_name]
        for code in page_text_codes:
            for m in re.finditer(r"\b" + inst_id + r"\.(\w+)", code):
                member = m.group(1)
                if member not in api:
                    rev_bad = True
                    print(f"  call {inst_id}.{member} not on {type_name}")
    if rev_bad:
        failed = True
    else:
        print(f"  instance ids={instance_ids}")
        print("[Gate 3] PASS")

    print("[Gate 4] ListElement")
    le_bad = False
    files = [split / "components" / "StatsPage.qml"] + [
        split / "components" / "stats" / f"{name}.qml" for name in NAMES
    ]
    for path in files:
        lines, _ = read_lines(path)
        problems = list_element_problems(lines)
        print(f"  {path.name}: problems={len(problems)}")
        if problems:
            le_bad = True
            for row in problems[:8]:
                print("   ", row)
    if le_bad:
        failed = True
    else:
        print("[Gate 4] PASS")

    print("[Gate 5] root id, paths, qrc")
    id_bad = False
    for name in NAMES:
        lines, _ = read_lines(split / "components" / "stats" / f"{name}.qml")
        ids = [re.search(r"id\s*:\s*(\w+)", ln).group(1) for ln in lines if re.match(r"    id\s*:", ln)]
        if ids != [ROOT_ID[name]]:
            id_bad = True
            print(f"  root ids {name}: {ids}")
        else:
            print(f"  {name}: root id {ids[0]}")
        problems = path_problems(lines, split)
        if problems:
            id_bad = True
            print(f"  paths {name}: {problems}")
    qrc = (split / "resources.qrc").read_text(encoding="utf-8")
    for name in NAMES:
        entry = f"<file>components/stats/{name}.qml</file>"
        if entry not in qrc:
            id_bad = True
            print(f"  qrc missing {entry}")
    if 'import "stats"' not in "\n".join(page_lines):
        id_bad = True
        print('  StatsPage missing import "stats"')
    if any(ln.strip().startswith("component ") for ln in page_lines):
        id_bad = True
        print("  StatsPage still has an inline component")
    if id_bad:
        failed = True
    else:
        print("[Gate 5] PASS")

    print("[Gate 6] UTF-8 BOM")
    bom_bad = False
    for path in files + [split / "resources.qrc"]:
        blob = path.read_bytes()
        has = blob.startswith(b"\xef\xbb\xbf")
        print(f"  {path.name}: bom={has} bytes={len(blob)}")
        if has:
            bom_bad = True
    if bom_bad:
        failed = True
    else:
        print("[Gate 6] PASS")

    if args.qmllint:
        print("[Gate 7] qmllint")
        if not QMLLINT.exists():
            print("  qmllint.exe missing")
            failed = True
        else:
            lint_bad = False
            for path in files:
                proc = subprocess.run([str(QMLLINT), str(path)], capture_output=True)
                out = (proc.stdout or b"").decode("utf-8", "replace")
                err = (proc.stderr or b"").decode("utf-8", "replace")
                text = (out + err).strip()
                print(f"  {path.name}: exit={proc.returncode}")
                if text:
                    print(text)
                if proc.returncode != 0:
                    lint_bad = True
            if lint_bad:
                failed = True
            else:
                print("[Gate 7] PASS")

    if args.build_log:
        base_w = collections.Counter()
        split_w = collections.Counter()
        err_n = 0
        for spec in args.build_log:
            kind, path = spec.split("=", 1)
            text = Path(path).read_text(encoding="utf-8", errors="replace")
            err_n += compiler_errors(text)
            w = compiler_warnings(text)
            if kind == "baseline":
                base_w.update(w)
            else:
                split_w.update(w)
            print(f"[Gate 8] {kind} {path}: errors~{compiler_errors(text)} warnings={sum(w.values())}")
        new_w = split_w - base_w
        print(f"[Gate 8] error_hits={err_n} new_warning_kinds={len(new_w)} new_warning_count={sum(new_w.values())}")
        if err_n or new_w:
            for k, v in list(new_w.items())[:12]:
                print(f"    + ({v}x) {k}")
            failed = True
        else:
            print("[Gate 8] PASS")

    if failed:
        print("RESULT: FAIL")
        return 1
    print("RESULT: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
