#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Grok Batch 1h gates for the War3Launcher SettingsManager.cpp split."""
from __future__ import annotations

import argparse
import collections
import re
import sys
from pathlib import Path

SPLIT_FILES = (
    "managers/SettingsManager.cpp",
    "managers/SettingsManager_Setters.cpp",
    "managers/SettingsManager_GameSync.cpp",
    "managers/SettingsManager_KeySchemes.cpp",
    "managers/SettingsManager_Paths.cpp",
    "managers/SettingsManager_SharedMemory.cpp",
    "managers/SettingsManager_Shout.cpp",
    "managers/SettingsManager_Storage.cpp",
)
NEW_FILES = SPLIT_FILES[1:]
METHOD_RE = re.compile(r"SettingsManager::(~?[A-Za-z_]\w*)\s*\(")
STATIC_RE = re.compile(r"^static\s+.+\b([A-Za-z_]\w*)\s*\(")
STR_LIT_RE = re.compile(r'(?:L|u8|u|U)?"(?:[^"\\]|\\.)*"')
CHAR_LIT_RE = re.compile(r"'(?:[^'\\]|\\.)*'")
INCLUDE_RE = re.compile(r"^\s*#include\b")
FILE_BANNER = "// 由 SettingsManager.cpp 按方法切分。函数体保持原样。"
STORAGE_MARKER = "// ==================== 跨线程/启动期 GameConfig.ini 静态读写入口 ===================="
IFDEF_START = "#ifdef ENABLE_TEST_HOOKS"
IFDEF_END = "#endif // ENABLE_TEST_HOOKS"


def die_read(path: Path) -> str:
    data = path.read_bytes()
    if data.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"UTF-8 BOM is not allowed: {path}")
    if data.count(b"\n") != data.count(b"\r\n"):
        raise SystemExit(f"expected CRLF: {path}")
    return data.decode("utf-8")


def read_lines(path: Path) -> list[str]:
    return die_read(path).splitlines()


def skip_ws_comment_string(text, i):
    n = len(text)
    if text.startswith("//", i):
        while i < n and text[i] != "\n":
            i += 1
        return i
    if text.startswith("/*", i):
        end = text.find("*/", i + 2)
        return n if end < 0 else end + 2
    if text.startswith('R"', i):
        j = i + 2
        while j < n and text[j] != "(":
            j += 1
        delim = text[i + 2 : j]
        end_mark = ")" + delim + '"'
        end = text.find(end_mark, j + 1)
        return n if end < 0 else end + len(end_mark)
    if i < n and text[i] == '"':
        i += 1
        while i < n:
            if text[i] == "\\":
                i += 2
                continue
            if text[i] == '"':
                return i + 1
            i += 1
        return i
    if i < n and text[i] == "'":
        i += 1
        if i < n and text[i] == "\\":
            i += 2
        elif i < n:
            i += 1
        if i < n and text[i] == "'":
            i += 1
        return i
    return None


def line_offsets_of(text: str):
    offs = [0]
    for i, c in enumerate(text):
        if c == "\n":
            offs.append(i + 1)
    return offs


def offset_line(offs, offset):
    lo, hi = 0, len(offs) - 1
    while lo < hi:
        mid = (lo + hi + 1) // 2
        if offs[mid] <= offset:
            lo = mid
        else:
            hi = mid - 1
    return lo


def line_start_depths(text: str):
    depths = []
    depth = 0
    i = 0
    n = len(text)
    at_bol = True
    while i < n:
        if at_bol:
            depths.append(depth)
            at_bol = False
        jumped = skip_ws_comment_string(text, i)
        if jumped is not None:
            chunk = text[i:jumped]
            if chunk.count("\n") == 0:
                i = jumped
                continue
            k = i
            while k < jumped:
                if text[k] == "\n" and k + 1 <= n:
                    depths.append(depth)
                k += 1
            i = jumped
            at_bol = i > 0 and text[i - 1] == "\n"
            continue
        c = text[i]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
        elif c == "\n":
            at_bol = True
        i += 1
    return depths


def find_block_end(text, start_offset):
    i = start_offset
    n = len(text)
    depth = 0
    paren = 0
    seen = False
    while i < n:
        jumped = skip_ws_comment_string(text, i)
        if jumped is not None:
            i = jumped
            continue
        c = text[i]
        if c == "(":
            paren += 1
        elif c == ")":
            paren -= 1
        elif c == "{":
            depth += 1
            seen = True
        elif c == "}":
            depth -= 1
            if seen and depth == 0:
                return i + 1
        elif c == ";" and depth == 0 and paren == 0 and not seen:
            return None
        i += 1
    raise RuntimeError("unterminated function")


def leading_comment_start(lines: list[str], def_index: int) -> int:
    i = def_index - 1
    while i >= 0:
        stripped = lines[i].strip()
        if stripped == FILE_BANNER:
            break
        if stripped.startswith("//") or stripped.startswith("#ifdef") or stripped.startswith("#ifndef") or stripped.startswith("#if "):
            i -= 1
            continue
        break
    return i + 1


def attach_storage_marker(lines: list[str], units: list[dict]) -> None:
    markers = [i for i, line in enumerate(lines) if line == STORAGE_MARKER]
    if not markers:
        return
    if len(markers) != 1:
        raise SystemExit(f"section marker found {len(markers)} times")
    marker = markers[0]
    for unit in units:
        if unit["kind"] == "method" and unit["name"] == "readBootLanguageCode":
            if marker < unit["def"]:
                unit["lead"] = marker
            return
    raise SystemExit("storage marker present but readBootLanguageCode missing")


def parse_units(lines: list[str]):
    text = "\n".join(lines) + "\n"
    depths = line_start_depths(text)
    offs = line_offsets_of(text)
    units = []
    for idx, line in enumerate(lines):
        if idx >= len(depths) or depths[idx] != 0:
            continue
        stripped = line.lstrip()
        if stripped.startswith("//") or stripped.startswith("/*") or stripped.startswith("*"):
            continue
        kind = None
        name = None
        if stripped.startswith("namespace"):
            kind = "namespace"
            name = "anonymous_namespace"
        else:
            static_match = STATIC_RE.match(stripped)
            if static_match:
                kind = "static"
                name = static_match.group(1)
            elif "SettingsManager::" in line:
                matches = METHOD_RE.findall(line)
                if matches:
                    kind = "method"
                    name = matches[-1]
        if not kind:
            continue
        end_off = find_block_end(text, offs[idx])
        if end_off is None:
            continue
        end_line = offset_line(offs, end_off - 1)
        trail = end_line + 1
        while trail < len(lines):
            stripped = lines[trail].strip()
            if stripped.startswith("// --- AI 修改结束") or stripped.startswith("#endif"):
                end_line = trail
                trail += 1
                continue
            break
        lead = leading_comment_start(lines, idx)
        units.append(
            {
                "kind": kind,
                "name": name,
                "def": idx,
                "lead": lead,
                "end": end_line,
                "key": "\n".join(lines[idx : end_line + 1]),
            }
        )
    attach_storage_marker(lines, units)
    for unit in units:
        unit["body"] = "\n".join(lines[unit["lead"] : unit["end"] + 1])
    return units


def extract_ifdef_block(lines: list[str]) -> str:
    starts = [i for i, line in enumerate(lines) if line.strip() == IFDEF_START]
    ends = [i for i, line in enumerate(lines) if line.strip() == IFDEF_END]
    if len(starts) != 1 or len(ends) != 1 or starts[0] >= ends[0]:
        raise SystemExit(
            f"ENABLE_TEST_HOOKS guard malformed: starts={len(starts)} ends={len(ends)}"
        )
    return "\n".join(lines[starts[0] : ends[0] + 1])


def extract_strings(lines: list[str]):
    text = "\n".join(ln for ln in lines if not ln.lstrip().startswith("#include"))
    found = []
    i = 0
    n = len(text)
    while i < n:
        if text.startswith("//", i):
            nl = text.find("\n", i)
            i = n if nl < 0 else nl
            continue
        if text.startswith("/*", i):
            end = text.find("*/", i + 2)
            i = n if end < 0 else end + 2
            continue
        if text[i] == "'":
            m = CHAR_LIT_RE.match(text, i)
            i = m.end() if m else i + 1
            continue
        if text.startswith('R"', i):
            j = i + 2
            while j < n and text[j] != "(":
                j += 1
            delim = text[i + 2 : j]
            end_mark = ")" + delim + '"'
            end = text.find(end_mark, j + 1)
            if end < 0:
                break
            found.append(text[i : end + len(end_mark)])
            i = end + len(end_mark)
            continue
        m = STR_LIT_RE.match(text, i)
        if m:
            found.append(m.group(0))
            i = m.end()
            continue
        i += 1
    return collections.Counter(found)


def includes_of(lines: list[str]) -> list[str]:
    return [ln.strip() for ln in lines if INCLUDE_RE.match(ln)]


def allowed_extra(line: str) -> bool:
    stripped = line.strip()
    return stripped.startswith("#include") or stripped.startswith("//")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--baseline-cpp", required=True, type=Path)
    parser.add_argument("--split-root", required=True, type=Path)
    parser.add_argument("--baseline-header", type=Path)
    args = parser.parse_args()

    failed = False
    base_lines = read_lines(args.baseline_cpp)
    parts = []
    for rel in SPLIT_FILES:
        path = args.split_root / rel
        if not path.is_file():
            print(f"missing {rel}")
            return 1
        parts.append((rel, read_lines(path)))

    base_units = parse_units(base_lines)
    base_methods = [u for u in base_units if u["kind"] == "method"]
    got_units = []
    for label, lines in parts:
        for unit in parse_units(lines):
            unit["where"] = label
            got_units.append(unit)
    got_methods = [u for u in got_units if u["kind"] == "method"]

    print("[Gate 1] method table")
    base_keys = collections.Counter(f["key"] for f in base_methods)
    got_keys = collections.Counter(f["key"] for f in got_methods)
    print(f"  baseline={len(base_methods)} split={len(got_methods)}")
    for unit in got_methods:
        print(f"  {unit['name']} -> {unit['where']}")
    if base_keys != got_keys or len(base_methods) != len(got_methods):
        print("  FAIL method set")
        failed = True
    else:
        print("[Gate 1] PASS")

    print("[Gate 2] top-level definition bodies")
    body_diff = 0
    base_bodies = collections.Counter(u["body"] for u in base_units)
    got_bodies = collections.Counter(u["body"] for u in got_units)
    if base_bodies != got_bodies:
        body_diff = sum((base_bodies - got_bodies).values()) + sum((got_bodies - base_bodies).values())
        missing = list((base_bodies - got_bodies).elements())[:3]
        extra = list((got_bodies - base_bodies).elements())[:3]
        for body in missing:
            print("  missing body starts:", body.splitlines()[0][:120] if body else "")
        for body in extra:
            print("  extra body starts:", body.splitlines()[0][:120] if body else "")
    print(f"  baseline units={len(base_units)} split units={len(got_units)} differences={body_diff}")
    if body_diff or len(base_units) != len(got_units):
        failed = True
    else:
        print("[Gate 2] PASS")

    base_count = collections.Counter(base_lines)
    split_lines = []
    for _, lines in parts:
        split_lines.extend(lines)
    split_count = collections.Counter(split_lines)
    missing_lines = base_count - split_count
    extra_lines = split_count - base_count
    print(f"[Gate 3] missing original lines={sum(missing_lines.values())} extra lines={sum(extra_lines.values())}")
    bad_extra = []
    for line, count in extra_lines.items():
        print(f"  extra x{count}: {line}")
        if not allowed_extra(line):
            bad_extra.append(line)
    if missing_lines or bad_extra:
        for line, count in list(missing_lines.items())[:12]:
            print(f"  missing x{count}: {line}")
        failed = True
    else:
        print("[Gate 3] PASS")

    try:
        base_guard = extract_ifdef_block(base_lines)
        split_guard = None
        guard_file = None
        for rel, lines in parts:
            if any(line.strip() == IFDEF_START for line in lines):
                if split_guard is not None:
                    raise SystemExit("ENABLE_TEST_HOOKS guard found in more than one split file")
                split_guard = extract_ifdef_block(lines)
                guard_file = rel
        same = split_guard == base_guard
        print(f"[Gate 4] ENABLE_TEST_HOOKS guard file={guard_file} unchanged={same}")
        if not same:
            failed = True
        else:
            print("[Gate 4] PASS")
    except SystemExit as exc:
        print(f"[Gate 4] FAIL {exc}")
        failed = True

    base_strings = extract_strings(base_lines)
    split_strings = collections.Counter()
    for _, lines in parts:
        split_strings.update(extract_strings(lines))
    missing_s = base_strings - split_strings
    extra_s = split_strings - base_strings
    print(
        f"[Gate 5] strings baseline={sum(base_strings.values())} split={sum(split_strings.values())} "
        f"missing={sum(missing_s.values())} extra={sum(extra_s.values())}"
    )
    if missing_s or extra_s:
        failed = True
    else:
        print("[Gate 5] PASS")

    original_includes = set(includes_of(base_lines))
    include_bad = False
    for rel, lines in parts:
        if rel == "managers/SettingsManager.cpp":
            continue
        extra_inc = [inc for inc in includes_of(lines) if inc not in original_includes]
        print(f"[Gate 6] {rel} includes={len(includes_of(lines))} extra={len(extra_inc)}")
        if extra_inc:
            include_bad = True
            for inc in extra_inc:
                print(f"  {inc}")
        if includes_of(lines)[:1] != includes_of(base_lines)[:1]:
            print(f"  first include differs: {includes_of(lines)[:1]}")
            include_bad = True
    if include_bad:
        failed = True
    else:
        print("[Gate 6] PASS")

    if args.baseline_header:
        split_header = args.split_root / "managers" / "SettingsManager.h"
        same = args.baseline_header.read_bytes() == split_header.read_bytes()
        print(f"[Gate header] SettingsManager.h unchanged={same}")
        if not same:
            failed = True

    print("RESULT: FAIL" if failed else "RESULT: PASS")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
