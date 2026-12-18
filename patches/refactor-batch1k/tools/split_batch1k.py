#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Split War3Launcher managers/NetworkManager_Responses.cpp by method anchors.

Cut points are `void NetworkManager::<name>(` definition lines and the unique
`namespace {` that holds relayShopEvent. A missing or duplicated anchor is an
error. The script writes the kept file, three new translation units, the
CMakeLists.txt registration, and a git diff from an autocrlf=true checkout.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

ANCHORS = (
    "handleRegisterResponse",
    "handlePongResponse",
    "handleRoomPingResponse",
    "handleCheckMapCRCResponse",
    "handlePreJoinRoomResponse",
    "handleStartWar3Response",
    "handleUpdateProgressResponse",
    "handleDesignatedActionReceived",
    "handleMapCommandActionReceived",
    "handleReportBotInfoResponse",
    "handleGamePingListResponse",
    "handleReadyListResponse",
    "handleMessageResponse",
    "handleCustomUIMessageResponse",
    "handleErrorResponse",
    "handleCommandResponse",
)

NEW_FILES = (
    "managers/NetworkManager_Responses_Error.cpp",
    "managers/NetworkManager_Responses_Message.cpp",
    "managers/NetworkManager_Responses_Room.cpp",
)

CMAKE_ANCHOR = "    managers/NetworkManager_Responses.cpp"
CMAKE_INSERT = (
    "    managers/NetworkManager_Responses_Error.cpp",
    "    managers/NetworkManager_Responses_Message.cpp",
    "    managers/NetworkManager_Responses_Room.cpp",
)

FILE_BANNER = "// 由 NetworkManager_Responses.cpp 按职责切分。函数体保持原样。"
METHOD_RE = re.compile(r"^void NetworkManager::([A-Za-z_]\w*)\s*\(")
NS_START = "namespace {"

KEEP_NAMES = (
    "handleRegisterResponse",
    "handlePongResponse",
    "handleRoomPingResponse",
    "handleUpdateProgressResponse",
    "handleReportBotInfoResponse",
)
GROUPS = {
    "managers/NetworkManager_Responses_Room.cpp": (
        "handleCheckMapCRCResponse",
        "handlePreJoinRoomResponse",
        "handleStartWar3Response",
        "handleDesignatedActionReceived",
        "handleMapCommandActionReceived",
        "handleGamePingListResponse",
        "handleReadyListResponse",
    ),
    "managers/NetworkManager_Responses_Message.cpp": (
        "anonymous_namespace",
        "handleMessageResponse",
        "handleCustomUIMessageResponse",
    ),
    "managers/NetworkManager_Responses_Error.cpp": (
        "handleErrorResponse",
        "handleCommandResponse",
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


def find_namespace_end(lines: list[str], start: int) -> int:
    depth = 0
    seen = False
    for idx in range(start, len(lines)):
        for ch in lines[idx]:
            if ch == "{":
                depth += 1
                seen = True
            elif ch == "}":
                depth -= 1
                if seen and depth == 0:
                    return idx
    die("anonymous namespace is unterminated")
    return -1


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
    ns_hits = [i for i, line in enumerate(lines) if line.strip() == NS_START]
    if len(ns_hits) != 1:
        die(f"namespace {{ found {len(ns_hits)} times")
    ns_start = ns_hits[0]
    if ns_start >= len(depths) or depths[ns_start] != 0:
        die("namespace { is not at top level")
    ns_end = find_namespace_end(lines, ns_start)
    units = [
        {
            "kind": "namespace",
            "name": "anonymous_namespace",
            "def": ns_start,
            "ns_end": ns_end,
        }
    ]
    for idx, line in enumerate(lines):
        if idx >= len(depths) or depths[idx] != 0:
            continue
        if ns_start <= idx <= ns_end:
            continue
        match = METHOD_RE.match(line)
        if not match:
            continue
        units.append({"kind": "method", "name": match.group(1), "def": idx})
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
    includes = [line for line in prefix if line.strip().startswith("#include")]
    if not includes:
        die("NetworkManager_Responses.cpp has no #include lines")
    return prefix


def include_block(prefix: list[str]) -> list[str]:
    last = 0
    for i, line in enumerate(prefix):
        if line.strip().startswith("#include"):
            last = i
    return prefix[: last + 1]


def unit_text(lines: list[str], unit: dict) -> list[str]:
    return lines[unit["start"] : unit["end"]]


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
            "managers/NetworkManager_Responses.cpp",
            *NEW_FILES,
        ],
    )
    if diff.returncode != 0 or not diff.stdout:
        die(diff.stderr.decode("utf-8", "replace") or "git diff produced no patch")
    diff_path.parent.mkdir(parents=True, exist_ok=True)
    diff_path.write_bytes(diff.stdout.replace(b"\r\n", b"\n"))


def emit_new_file(includes: list[str], units: list[dict], lines: list[str], names: tuple[str, ...]) -> str:
    body = [FILE_BANNER]
    body.extend(includes)
    if includes and includes[-1].strip() != "":
        body.append("")
    index = {unit["name"]: unit for unit in units}
    for name in names:
        body.extend(unit_text(lines, index[name]))
    return "\n".join(body)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True, type=Path, help="clean War3Launcher git checkout")
    parser.add_argument("--diff", required=True, type=Path, help="diff path to write")
    args = parser.parse_args()

    root = args.root
    cpp_path = root / "managers" / "NetworkManager_Responses.cpp"
    cmake_path = root / "CMakeLists.txt"
    header_path = root / "managers" / "NetworkManager.h"
    if not cpp_path.is_file() or not cmake_path.is_file() or not header_path.is_file():
        die("root must contain managers/NetworkManager_Responses.cpp, managers/NetworkManager.h and CMakeLists.txt")
    for rel in NEW_FILES:
        if (root / rel).exists():
            die(f"refusing to overwrite existing {rel}")

    original_cpp = read_source(cpp_path)
    original_cmake = read_source(cmake_path)
    raw_lines = original_cpp.replace("\r\n", "\n").split("\n")
    if raw_lines and raw_lines[-1] == "":
        raw_lines = raw_lines[:-1]
    lines = raw_lines

    units = parse_units(lines)
    names = [unit["name"] for unit in units]
    for required in ("anonymous_namespace", *ANCHORS):
        find_unit(units, required)

    assigned = {name: "managers/NetworkManager_Responses.cpp" for name in KEEP_NAMES}
    for rel, group in GROUPS.items():
        for name in group:
            if name in assigned:
                die(f"{name} assigned twice")
            assigned[name] = rel
    missing = [name for name in names if name not in assigned]
    extra = [name for name in assigned if name not in names]
    if missing:
        die("unassigned units: " + ", ".join(missing))
    if extra:
        die("assigned names not found: " + ", ".join(extra))

    prefix = include_prefix(lines, units[0]["start"])
    includes = include_block(prefix)
    keep_units = [unit for unit in units if assigned[unit["name"]] == "managers/NetworkManager_Responses.cpp"]
    keep_units.sort(key=lambda unit: unit["def"])
    kept_lines = list(prefix)
    if kept_lines and kept_lines[-1].strip() != "":
        kept_lines.append("")
    for unit in keep_units:
        kept_lines.extend(unit_text(lines, unit))

    write_source(root / "managers" / "NetworkManager_Responses.cpp", "\n".join(kept_lines))
    for rel, group in GROUPS.items():
        write_source(root / rel, emit_new_file(includes, units, lines, group))
    write_source(root / "CMakeLists.txt", split_cmake(original_cmake))
    write_diff(root, args.diff)
    print(f"wrote {1 + len(NEW_FILES) + 1} files and {args.diff}")
    print(f"units={len(units)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
