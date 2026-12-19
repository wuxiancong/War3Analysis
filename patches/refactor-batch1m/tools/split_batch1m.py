#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Split War3Launcher managers/NetworkManager_Commands.cpp by method anchors.

Cut points are NetworkManager::<name>( definition lines. A missing or
duplicated anchor is an error. The script writes the kept file, three new
translation units, the CMakeLists.txt registration, and a git diff from an
autocrlf=true checkout.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

ANCHORS = (
    "sendRoomPing",
    "requestShop",
    "sendReplaceSlot",
    "sendLaunchProgress",
    "sendCheckCRCMessage",
    "sendTranslatedMessage",
)

NEW_FILES = (
    "managers/NetworkManager_Commands_Game.cpp",
    "managers/NetworkManager_Commands_Room.cpp",
    "managers/NetworkManager_Commands_Shop.cpp",
)

CMAKE_ANCHOR = "    managers/NetworkManager_Commands.cpp"
CMAKE_INSERT = (
    "    managers/NetworkManager_Commands_Game.cpp",
    "    managers/NetworkManager_Commands_Room.cpp",
    "    managers/NetworkManager_Commands_Shop.cpp",
)

FILE_BANNER = "// 由 NetworkManager_Commands.cpp 按职责切分。函数体保持原样。"
METHOD_RE = re.compile(r"NetworkManager::(~?[A-Za-z_]\w*)\s*\(")

KEEP_RANGES = (("registerToServer", "sendCommandMessage"),)
GROUPS = {
    "managers/NetworkManager_Commands_Room.cpp": (
        ("sendRoomPing", "sendPreJoinRoom"),
        ("sendReplaceSlot", "sendDesignatedAction"),
        ("sendCheckCRCMessage", "sendStartWar3"),
    ),
    "managers/NetworkManager_Commands_Shop.cpp": (
        ("requestShop", "acceptMatch"),
    ),
    "managers/NetworkManager_Commands_Game.cpp": (
        ("sendLaunchProgress", "sendInGameChat"),
        ("sendTranslatedMessage", "sendTranslatedMessage"),
    ),
}


def die(message: str) -> None:
    print(message, file=sys.stderr)
    raise SystemExit(1)


def read_source(path: Path) -> str:
    data = path.read_bytes()
    if data.startswith(b"\xef\xbb\xbf"):
        die(f"UTF-8 BOM is not allowed: {path}")
    if b"\n" in data and data.count(b"\n") != data.count(b"\r\n"):
        die(f"expected CRLF line endings: {path}")
    return data.decode("utf-8")


def join_lines(lines: list[str]) -> str:
    text = "\n".join(lines)
    # `"\n".join` drops one trailing empty item, which is the blank line that
    # belongs to the previous function at a cut. Restore that blank unless the
    # list already ended with two empty items (original file-final blank).
    if lines and lines[-1] == "" and not text.endswith("\n\n"):
        text += "\n"
    return text


def write_source(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    body = text.replace("\r\n", "\n").replace("\n", "\r\n")
    if not body.endswith("\r\n"):
        body += "\r\n"
    path.write_bytes(body.encode("utf-8"))


def skip_ws_comment_string(text, i):
    n = len(text)
    if text.startswith("//", i):
        while i < n and text[i] != "\n":
            i += 1
        return i
    if text.startswith("/*", i):
        end = text.find("*/", i + 2)
        return n if end < 0 else end + 2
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
            for ch in chunk:
                if ch == "\n":
                    depths.append(depth)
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


def leading_start(lines: list[str], def_index: int, floor: int) -> int:
    start = def_index
    while start > floor:
        prev = lines[start - 1].strip()
        if prev == "" or prev.startswith("//") or prev.startswith("/*") or prev.startswith("*") or prev.endswith("*/"):
            start -= 1
            continue
        break
    while start < def_index and lines[start].strip() == "":
        start += 1
    return start


def parse_units(lines: list[str]):
    text = "\n".join(lines) + "\n"
    depths = line_start_depths(text)
    units = []
    for idx, line in enumerate(lines):
        if idx >= len(depths) or depths[idx] != 0:
            continue
        stripped = line.lstrip()
        if stripped.startswith("//") or stripped.startswith("/*") or stripped.startswith("*"):
            continue
        if "NetworkManager::" not in line:
            continue
        matches = METHOD_RE.findall(line)
        if not matches:
            continue
        units.append({"kind": "method", "name": matches[-1], "def": idx})
    units.sort(key=lambda unit: unit["def"])
    if not units:
        die("no NetworkManager definitions found")
    floor = 0
    for unit in units:
        unit["start"] = leading_start(lines, unit["def"], floor)
        floor = unit["def"] + 1
    for i, unit in enumerate(units):
        unit["end"] = units[i + 1]["start"] if i + 1 < len(units) else len(lines)
    return units


def find_unit(units, name: str) -> int:
    hits = [i for i, unit in enumerate(units) if unit["name"] == name]
    if len(hits) != 1:
        die(f"anchor {name} found {len(hits)} times")
    return hits[0]


def include_prefix(lines: list[str], first_start: int) -> list[str]:
    prefix = lines[:first_start]
    if not any(line.strip().startswith("#include") for line in prefix):
        die("NetworkManager_Commands.cpp has no #include lines")
    return prefix


def include_block(prefix: list[str]) -> list[str]:
    last = 0
    for i, line in enumerate(prefix):
        if line.strip().startswith("#include"):
            last = i
    return prefix[: last + 1]


def unit_text(lines: list[str], unit: dict) -> list[str]:
    return lines[unit["start"] : unit["end"]]


def range_units(units, first: str, last: str):
    start = find_unit(units, first)
    end = find_unit(units, last)
    if start > end:
        die(f"anchor range {first}..{last} is reversed")
    return units[start : end + 1]


def split_cmake(text: str) -> str:
    lines = text.replace("\r\n", "\n").split("\n")
    if lines and lines[-1] == "":
        lines = lines[:-1]
    hits = [i for i, line in enumerate(lines) if line == CMAKE_ANCHOR]
    if len(hits) != 1:
        die(f"CMake anchor found {len(hits)} times")
    for item in CMAKE_INSERT:
        if item in lines:
            die(f"CMakeLists.txt already contains {item.strip()}")
    at = hits[0] + 1
    lines[at:at] = list(CMAKE_INSERT)
    return "\n".join(lines) + "\n"


def git(root: Path, args: list[str]) -> subprocess.CompletedProcess:
    return subprocess.run(
        ["git", "-C", str(root), "-c", "core.autocrlf=true", *args],
        capture_output=True,
    )


def write_diff(root: Path, diff_path: Path) -> None:
    probe = git(root, ["rev-parse", "--is-inside-work-tree"])
    if probe.returncode != 0 or probe.stdout.decode("utf-8", "replace").strip() != "true":
        die("root must be a git checkout with core.autocrlf=true so git diff can write the patch")
    add = git(root, ["add", "-N", "--", *NEW_FILES])
    if add.returncode != 0:
        die(add.stderr.decode("utf-8", "replace") or "git add -N failed")
    diff = git(
        root,
        [
            "diff",
            "--",
            "CMakeLists.txt",
            "managers/NetworkManager_Commands.cpp",
            *NEW_FILES,
        ],
    )
    if diff.returncode != 0 or not diff.stdout:
        die(diff.stderr.decode("utf-8", "replace") or "git diff produced no patch")
    diff_path.parent.mkdir(parents=True, exist_ok=True)
    diff_path.write_bytes(diff.stdout.replace(b"\r\n", b"\n"))


def emit_new_file(includes: list[str], lines: list[str], units: list[dict], ranges) -> str:
    body = [FILE_BANNER]
    body.extend(includes)
    if includes and includes[-1].strip() != "":
        body.append("")
    for first, last in ranges:
        for unit in range_units(units, first, last):
            body.extend(unit_text(lines, unit))
    return join_lines(body)


def source_lines(original_cpp: str) -> list[str]:
    raw_lines = original_cpp.replace("\r\n", "\n").split("\n")
    # Keep the extra trailing blank that follows sendTranslatedMessage.
    # split("\n") of a file ending with "}\n\n" yields two trailing empty strings.
    if original_cpp.replace("\r\n", "\n").endswith("\n\n"):
        return raw_lines
    if raw_lines and raw_lines[-1] == "":
        raw_lines = raw_lines[:-1]
    return raw_lines


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True, type=Path, help="clean War3Launcher git checkout")
    parser.add_argument("--diff", required=True, type=Path, help="diff path to write")
    args = parser.parse_args()

    root = args.root
    cpp_path = root / "managers" / "NetworkManager_Commands.cpp"
    cmake_path = root / "CMakeLists.txt"
    header_path = root / "managers" / "NetworkManager.h"
    if not cpp_path.is_file() or not cmake_path.is_file() or not header_path.is_file():
        die("root must contain managers/NetworkManager_Commands.cpp, managers/NetworkManager.h and CMakeLists.txt")
    for rel in NEW_FILES:
        if (root / rel).exists():
            die(f"refusing to overwrite existing {rel}")

    original_cpp = read_source(cpp_path)
    original_cmake = read_source(cmake_path)
    lines = source_lines(original_cpp)

    units = parse_units(lines)
    for required in ("registerToServer", *ANCHORS, "sendCommandMessage", "sendStartWar3", "sendInGameChat"):
        find_unit(units, required)
    if len(units) != 30:
        die(f"expected 30 NetworkManager definitions, found {len(units)}")

    assigned = {}
    for first, last in KEEP_RANGES:
        for unit in range_units(units, first, last):
            if unit["name"] in assigned:
                die(f"{unit['name']} assigned twice")
            assigned[unit["name"]] = "managers/NetworkManager_Commands.cpp"
    for rel, ranges in GROUPS.items():
        for first, last in ranges:
            for unit in range_units(units, first, last):
                if unit["name"] in assigned:
                    die(f"{unit['name']} assigned twice")
                assigned[unit["name"]] = rel
    missing = [unit["name"] for unit in units if unit["name"] not in assigned]
    extra = [name for name in assigned if name not in {unit["name"] for unit in units}]
    if missing:
        die("unassigned units: " + ", ".join(missing))
    if extra:
        die("assigned names not found: " + ", ".join(extra))

    first_index = find_unit(units, "registerToServer")
    prefix = include_prefix(lines, units[first_index]["start"])
    includes = include_block(prefix)
    kept_lines = list(prefix)
    for first, last in KEEP_RANGES:
        for unit in range_units(units, first, last):
            kept_lines.extend(unit_text(lines, unit))

    write_source(root / "managers" / "NetworkManager_Commands.cpp", join_lines(kept_lines))
    for rel, ranges in GROUPS.items():
        write_source(root / rel, emit_new_file(includes, lines, units, ranges))
    write_source(root / "CMakeLists.txt", split_cmake(original_cmake))
    write_diff(root, args.diff)
    print(f"wrote {1 + len(NEW_FILES) + 1} files and {args.diff}")
    print(f"methods={len(units)} units={len(units)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
