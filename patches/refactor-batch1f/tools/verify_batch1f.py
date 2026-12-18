#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Grok Batch 1f gates for the War3Launcher NetworkManager.cpp split."""
from __future__ import annotations

import argparse
import collections
import re
import sys
from pathlib import Path

SPLIT_FILES = (
    "managers/NetworkManager.cpp",
    "managers/NetworkManager_Commands.cpp",
    "managers/NetworkManager_Receive.cpp",
    "managers/NetworkManager_Timers.cpp",
    "managers/NetworkManager_Helpers.cpp",
)
NEW_FILES = SPLIT_FILES[1:]
DEF_RE = re.compile(
    r"^(?:[\w:<>,\s\*&]+)?(?:ShopEvents|NetworkManager)::(~?\w+)\s*\("
)
STR_LIT_RE = re.compile(r'(?:L|u8|u|U)?"(?:[^"\\]|\\.)*"')
CHAR_LIT_RE = re.compile(r"'(?:[^'\\]|\\.)*'")
INCLUDE_RE = re.compile(r"^\s*#include\b")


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
        if stripped.startswith("//") or stripped.startswith("/*") or stripped.startswith("*") or stripped.endswith("*/"):
            i -= 1
            continue
        break
    return i + 1


def parse_functions(lines: list[str]):
    text = "\n".join(lines) + "\n"
    depths = line_start_depths(text)
    offs = line_offsets_of(text)
    funcs = []
    for idx, line in enumerate(lines):
        if idx >= len(depths) or depths[idx] != 0:
            continue
        stripped = line.lstrip()
        if stripped.startswith("//") or stripped.startswith("/*") or stripped.startswith("*"):
            continue
        match = DEF_RE.search(line)
        if not match:
            continue
        if "ShopEvents::" not in line and "NetworkManager::" not in line:
            continue
        end_off = find_block_end(text, offs[idx])
        if end_off is None:
            continue
        end_line = offset_line(offs, end_off - 1)
        def_index = idx
        if idx > 0 and re.match(r"^(?:ShopEvents|NetworkManager)::", line):
            prev = lines[idx - 1].strip()
            if prev and not prev.startswith("//") and not prev.startswith("#") and not prev.endswith(";") and not prev.endswith("{") and not prev.endswith("}"):
                def_index = idx - 1
        lead = leading_comment_start(lines, def_index)
        chunk = lines[lead : end_line + 1]
        funcs.append({
            "name": match.group(1),
            "key": "\n".join(lines[idx : end_line + 1]),
            "body": "\n".join(chunk),
            "start": idx + 1,
        })
    return funcs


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


def compiler_errors(log_text: str) -> int:
    return len(re.findall(r"(?:error [A-Z]\d+|error:|fatal error)", log_text))


def compiler_warnings(log_text: str):
    counts = collections.Counter()
    for m in re.finditer(r"warning (C\d+): (.*)", log_text):
        counts[f"{m.group(1)}: {m.group(2).strip()}"] += 1
    for m in re.finditer(r"warning: (.*)", log_text):
        counts[m.group(1).strip()] += 1
    return counts


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--baseline-cpp", required=True, type=Path)
    parser.add_argument("--split-root", required=True, type=Path)
    parser.add_argument("--baseline-header", type=Path)
    parser.add_argument("--build-log", action="append", default=[])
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

    base_funcs = parse_functions(base_lines)
    got = []
    for label, lines in parts:
        for func in parse_functions(lines):
            func["where"] = label
            got.append(func)

    print("[Gate 1] method table")
    base_keys = collections.Counter(f["key"] for f in base_funcs)
    got_keys = collections.Counter(f["key"] for f in got)
    print(f"  baseline={len(base_funcs)} split={len(got)}")
    for func in got:
        print(f"  {func['name']} -> {func['where']}")
    if base_keys != got_keys or len(base_funcs) != len(got):
        print("  FAIL method set")
        failed = True
    else:
        print("[Gate 1] PASS")

    body_diff = 0
    base_bodies = collections.Counter(f["body"] for f in base_funcs)
    got_bodies = collections.Counter(f["body"] for f in got)
    if base_bodies != got_bodies:
        body_diff = sum((base_bodies - got_bodies).values()) + sum((got_bodies - base_bodies).values())
    print(f"[Gate 2] function body differences: {body_diff}")
    if body_diff:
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

    base_strings = extract_strings(base_lines)
    split_strings = collections.Counter()
    for _, lines in parts:
        split_strings.update(extract_strings(lines))
    missing_s = base_strings - split_strings
    extra_s = split_strings - base_strings
    print(
        f"[Gate 4] strings baseline={sum(base_strings.values())} split={sum(split_strings.values())} "
        f"missing={sum(missing_s.values())} extra={sum(extra_s.values())}"
    )
    if missing_s or extra_s:
        failed = True
    else:
        print("[Gate 4] PASS")

    original_includes = set(includes_of(base_lines))
    original_includes.add('#include "../managers/NetworkManager.h"')
    include_bad = False
    for rel, lines in parts:
        if rel == "managers/NetworkManager.cpp":
            continue
        extra_inc = [inc for inc in includes_of(lines) if inc not in original_includes]
        print(f"[Gate 5] {rel} includes={len(includes_of(lines))} extra={len(extra_inc)}")
        if extra_inc:
            include_bad = True
            for inc in extra_inc:
                print(f"  {inc}")
    if include_bad:
        failed = True
    else:
        print("[Gate 5] PASS")

    if args.baseline_header:
        split_header = args.split_root / "managers" / "NetworkManager.h"
        same = args.baseline_header.read_bytes() == split_header.read_bytes()
        print(f"[Gate header] NetworkManager.h unchanged={same}")
        if not same:
            failed = True

    if args.build_log:
        err_n = 0
        for spec in args.build_log:
            text = Path(spec).read_text(encoding="utf-8", errors="replace")
            err_n += compiler_errors(text)
            warnings = compiler_warnings(text)
            print(f"[Gate 6] {spec}: errors~{compiler_errors(text)} warnings={sum(warnings.values())}")
        if err_n:
            failed = True
        else:
            print("[Gate 6] PASS")

    print("RESULT: FAIL" if failed else "RESULT: PASS")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
