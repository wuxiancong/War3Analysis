#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Grok Batch 1j gates for the War3Launcher ClientManager.cpp split."""
from __future__ import annotations

import argparse
import collections
import re
import subprocess
import sys
from pathlib import Path

SPLIT_FILES = (
    "managers/ClientManager.cpp",
    "managers/ClientManager_Auth.cpp",
    "managers/ClientManager_Bnftp.cpp",
    "managers/ClientManager_Chat.cpp",
    "managers/ClientManager_Rooms.cpp",
)
ALLOWED_DIFF = {
    "CMakeLists.txt",
    "managers/ClientManager.cpp",
    "managers/ClientManager_Auth.cpp",
    "managers/ClientManager_Bnftp.cpp",
    "managers/ClientManager_Chat.cpp",
    "managers/ClientManager_Rooms.cpp",
    "managers/ClientManager_internal.h",
}
METHOD_RE = re.compile(r"ClientManager::(~?[A-Za-z_]\w*)\s*\(")
FREE_RE = re.compile(
    r"^(?:static\s+)?\S+\s+(displayedBotServerName|applyDirectConnectForLocalHost)\s*\("
)
STR_LIT_RE = re.compile(r'(?:L|u8|u|U)?"(?:[^"\\]|\\.)*"')
CHAR_LIT_RE = re.compile(r"'(?:[^'\\]|\\.)*'")
INCLUDE_RE = re.compile(r"^\s*#include\b")
FILE_BANNER = "// 由 ClientManager.cpp 按职责切分。函数体保持原样。"
INTERNAL_INCLUDE = '#include "../managers/ClientManager_internal.h"'
STATIC_APPLY = "static void applyDirectConnectForLocalHost(QTcpSocket *socket, const QString &host, const QString &logFile)"
PLAIN_APPLY = "void applyDirectConnectForLocalHost(QTcpSocket *socket, const QString &host, const QString &logFile)"
INTERNAL_HEADER_LINES = {
    "#pragma once",
    "class QString;",
    "class QTcpSocket;",
    "void applyDirectConnectForLocalHost(QTcpSocket *socket, const QString &host, const QString &logFile);",
}


def die_read(path: Path) -> tuple[str, bool]:
    data = path.read_bytes()
    if data.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"UTF-8 BOM is not allowed: {path}")
    if b"\n" in data and data.count(b"\n") != data.count(b"\r\n"):
        raise SystemExit(f"expected CRLF: {path}")
    return data.decode("utf-8"), data.endswith(b"\n")


def read_lines(path: Path) -> list[str]:
    text, _ = die_read(path)
    return text.splitlines()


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
        if stripped == FILE_BANNER or stripped == INTERNAL_INCLUDE:
            break
        if (
            stripped.startswith("//")
            or stripped.startswith("/*")
            or stripped.startswith("*")
            or stripped.endswith("*/")
            or stripped.startswith("#ifdef")
            or stripped.startswith("#ifndef")
            or stripped.startswith("#if ")
        ):
            i -= 1
            continue
        break
    return i + 1


def normalize_apply(text: str) -> str:
    return text.replace(STATIC_APPLY, PLAIN_APPLY)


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
        free = FREE_RE.match(line)
        name = None
        kind = None
        if free:
            name = free.group(1)
            kind = "free"
        elif "ClientManager::" in line:
            matches = METHOD_RE.findall(line)
            if matches:
                name = matches[-1]
                kind = "method"
        if not name:
            continue
        end_off = find_block_end(text, offs[idx])
        if end_off is None:
            continue
        end_line = offset_line(offs, end_off - 1)
        lead = leading_comment_start(lines, idx)
        body = "\n".join(lines[lead : end_line + 1])
        units.append(
            {
                "kind": kind,
                "name": name,
                "def": idx,
                "lead": lead,
                "end": end_line,
                "key": normalize_apply("\n".join(lines[idx : end_line + 1])),
                "body": normalize_apply(body),
            }
        )
    return units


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


def rstrip_counter(lines: list[str]) -> collections.Counter:
    return collections.Counter(line.rstrip() for line in lines)


def allowed_extra(line: str, prefix_lines: set[str]) -> bool:
    stripped = line.strip()
    if stripped == "":
        return True
    if stripped.startswith("#include"):
        return True
    if stripped == FILE_BANNER:
        return True
    if line.rstrip() in prefix_lines:
        return True
    if stripped in INTERNAL_HEADER_LINES:
        return True
    if line.rstrip() == PLAIN_APPLY:
        return True
    return False


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--baseline-cpp", required=True, type=Path)
    parser.add_argument("--split-root", required=True, type=Path)
    parser.add_argument("--baseline-header", type=Path)
    args = parser.parse_args()

    failed = False
    base_text, base_eof = die_read(args.baseline_cpp)
    base_lines = base_text.splitlines()
    parts = []
    for rel in SPLIT_FILES:
        path = args.split_root / rel
        if not path.is_file():
            print(f"missing {rel}")
            return 1
        parts.append((rel, read_lines(path)))

    internal = args.split_root / "managers" / "ClientManager_internal.h"
    if not internal.is_file():
        print("missing managers/ClientManager_internal.h")
        return 1

    base_units = parse_units(base_lines)
    base_methods = [u for u in base_units if u["kind"] == "method"]
    base_frees = [u for u in base_units if u["kind"] == "free"]
    got_units = []
    for label, lines in parts:
        for unit in parse_units(lines):
            unit["where"] = label
            got_units.append(unit)
    got_methods = [u for u in got_units if u["kind"] == "method"]
    got_frees = [u for u in got_units if u["kind"] == "free"]

    print("[Gate 2] definition table")
    print(f"  baseline methods={len(base_methods)} split methods={len(got_methods)}")
    print(f"  baseline free={len(base_frees)} split free={len(got_frees)}")
    name_files = collections.defaultdict(list)
    for unit in got_units:
        name_files[unit["name"]].append(unit)
        print(f"  {unit['name']} -> {unit['where']} -> {unit['lead'] + 1}-{unit['end'] + 1}")
    dup = [name for name, items in name_files.items() if len(items) != 1]
    base_keys = collections.Counter(f["key"] for f in base_units)
    got_keys = collections.Counter(f["key"] for f in got_units)
    body_diff = 0
    base_bodies = collections.Counter(u["body"] for u in base_units)
    got_bodies = collections.Counter(u["body"] for u in got_units)
    if base_bodies != got_bodies:
        body_diff = sum((base_bodies - got_bodies).values()) + sum((got_bodies - base_bodies).values())
        for body in list((base_bodies - got_bodies).elements())[:3]:
            print("  missing body starts:", body.splitlines()[0][:120] if body else "")
        for body in list((got_bodies - base_bodies).elements())[:3]:
            print("  extra body starts:", body.splitlines()[0][:120] if body else "")
    print(f"  body differences={body_diff} duplicate names={dup}")
    if (
        len(base_methods) != len(got_methods)
        or len(base_frees) != 2
        or len(got_frees) != 2
        or base_keys != got_keys
        or body_diff
        or dup
    ):
        print("[Gate 2] FAIL")
        failed = True
    else:
        print("[Gate 2] PASS")

    prefix_end = 0
    for i, line in enumerate(base_lines):
        if line.startswith("static QString displayedBotServerName"):
            prefix_end = i
            break
    prefix_lines = {line.rstrip() for line in base_lines[:prefix_end]}
    base_count = rstrip_counter(base_lines)
    split_lines = []
    for _, lines in parts:
        split_lines.extend(lines)
    split_count = rstrip_counter(split_lines)
    missing_lines = base_count - split_count
    extra_lines = split_count - base_count
    print(f"[Gate 1] missing original lines={sum(missing_lines.values())} extra lines={sum(extra_lines.values())}")
    bad_missing = []
    for line, count in missing_lines.items():
        print(f"  missing x{count}: {line}")
        if line != STATIC_APPLY:
            bad_missing.append(line)
    bad_extra = []
    for line, count in extra_lines.items():
        if not allowed_extra(line, prefix_lines):
            print(f"  extra x{count}: {line}")
            bad_extra.append(line)
    if bad_missing or bad_extra or missing_lines.get(STATIC_APPLY, 0) != 1:
        failed = True
        print("[Gate 1] FAIL")
    else:
        print("[Gate 1] PASS")

    header_ok = True
    if args.baseline_header:
        split_header = args.split_root / "managers" / "ClientManager.h"
        same = args.baseline_header.read_bytes() == split_header.read_bytes()
        print(f"[Gate 3] ClientManager.h unchanged={same}")
        if not same:
            header_ok = False
    diff = subprocess.run(
        ["git", "-C", str(args.split_root), "-c", "core.autocrlf=true", "diff", "--name-only", "HEAD"],
        capture_output=True,
    )
    names = [line.strip().replace("\\", "/") for line in diff.stdout.decode("utf-8", "replace").splitlines() if line.strip()]
    untracked = subprocess.run(
        ["git", "-C", str(args.split_root), "ls-files", "--others", "--exclude-standard"],
        capture_output=True,
    )
    extra_untracked = [
        line.strip().replace("\\", "/")
        for line in untracked.stdout.decode("utf-8", "replace").splitlines()
        if line.strip()
    ]
    changed = set(names) | set(extra_untracked)
    unexpected = sorted(changed - ALLOWED_DIFF)
    print(f"[Gate 3] changed files={sorted(changed)}")
    if unexpected or not header_ok:
        print(f"  unexpected={unexpected}")
        failed = True
        print("[Gate 3] FAIL")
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
        print("[Gate 4] FAIL")
    else:
        print("[Gate 4] PASS")

    rooms_text, rooms_eof = die_read(args.split_root / "managers" / "ClientManager_Rooms.cpp")
    print(f"[Gate eof] baseline_newline={base_eof} rooms_newline={rooms_eof}")
    if base_eof != rooms_eof:
        failed = True
        print("[Gate eof] FAIL")
    else:
        print("[Gate eof] PASS")

    original_includes = set(includes_of(base_lines))
    include_bad = False
    for rel, lines in parts:
        extra_inc = [
            inc
            for inc in includes_of(lines)
            if inc not in original_includes and inc != INTERNAL_INCLUDE
        ]
        print(f"[Gate includes] {rel} includes={len(includes_of(lines))} extra={len(extra_inc)}")
        if extra_inc:
            include_bad = True
            for inc in extra_inc:
                print(f"  {inc}")
    if include_bad:
        failed = True
    else:
        print("[Gate includes] PASS")

    print("RESULT: FAIL" if failed else "RESULT: PASS")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
