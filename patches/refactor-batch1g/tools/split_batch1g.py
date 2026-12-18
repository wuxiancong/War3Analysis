#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Split War3Launcher managers/RoomManager.cpp by method anchors.

Cut points are RoomManager::<name>( definition lines. A missing or duplicated
anchor is an error. The script writes the kept file, five new translation
units, the CMakeLists.txt registration, and a git diff from an autocrlf=true
checkout.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

ANCHORS = (
    "requestPreJoin",
    "isRoomInCooldown",
    "onConnected",
    "onBotChanged",
    "onStatsReplyFinished",
    "setIsChatPopupVisible",
    "createSubStateToString",
    "expireLaunchProtection",
    "setIsCreating",
    "lastRoomName",
    "sendCreateRoomCommand",
    "verifyMapCrc",
    "logReadyStatesTree",
)

NEW_FILES = (
    "managers/RoomManager_Requests.cpp",
    "managers/RoomManager_Receive.cpp",
    "managers/RoomManager_Players.cpp",
    "managers/RoomManager_State.cpp",
    "managers/RoomManager_Properties.cpp",
)

CMAKE_ANCHOR = "    managers/RoomManager.cpp"
CMAKE_INSERT = (
    "    managers/RoomManager_Requests.cpp",
    "    managers/RoomManager_Receive.cpp",
    "    managers/RoomManager_Players.cpp",
    "    managers/RoomManager_State.cpp",
    "    managers/RoomManager_Properties.cpp",
)

FILE_BANNER = "// 由 RoomManager.cpp 按方法切分。函数体保持原样。"
DEF_RE = re.compile(r"RoomManager::(~?[A-Za-z_]\w*)\s*\(")


def die(message: str) -> None:
    print(message, file=sys.stderr)
    raise SystemExit(1)


def read_source(path: Path) -> str:
    data = path.read_bytes()
    if data.startswith(b"\xef\xbb\xbf"):
        die(f"UTF-8 BOM is not allowed: {path}")
    if b"\r\n" not in data or data.count(b"\n") != data.count(b"\r\n"):
        die(f"expected CRLF line endings: {path}")
    return data.decode("utf-8")


def write_source(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(text.replace("\r\n", "\n").replace("\n", "\r\n").encode("utf-8"))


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


def method_name(line: str):
    matches = DEF_RE.findall(line)
    return matches[-1] if matches else None


def parse_methods(lines: list[str]):
    text = "\n".join(lines) + "\n"
    depths = line_start_depths(text)
    methods = []
    for idx, line in enumerate(lines):
        if idx >= len(depths) or depths[idx] != 0:
            continue
        stripped = line.lstrip()
        if stripped.startswith("//") or stripped.startswith("/*") or stripped.startswith("*"):
            continue
        name = method_name(line)
        if not name or "RoomManager::" not in line:
            continue
        lead = idx
        while lead > 0 and lines[lead - 1].strip().startswith("//"):
            lead -= 1
        methods.append({"name": name, "def": idx, "start": lead})
    if not methods:
        die("no RoomManager methods found")
    for i, method in enumerate(methods):
        end = methods[i + 1]["start"] if i + 1 < len(methods) else len(lines)
        method["end"] = end
    return methods


def find_method(methods, name: str) -> int:
    hits = [i for i, method in enumerate(methods) if method["name"] == name]
    if len(hits) != 1:
        die(f"anchor method {name} found {len(hits)} times")
    return hits[0]


def include_lines(lines: list[str]) -> list[str]:
    found = [line for line in lines if line.strip().startswith("#include")]
    if not found:
        die("RoomManager.cpp has no #include lines")
    return found


def span_text(lines, methods, first: int, last: int) -> list[str]:
    start = methods[first]["start"]
    end = methods[last]["end"]
    return lines[start:end]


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
            "managers/RoomManager.cpp",
            *NEW_FILES,
        ],
    )
    if diff.returncode != 0 or not diff.stdout:
        die(diff.stderr.decode("utf-8", "replace") or "git diff produced no patch")
    diff_path.parent.mkdir(parents=True, exist_ok=True)
    diff_path.write_bytes(diff.stdout.replace(b"\r\n", b"\n"))


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True, type=Path, help="clean War3Launcher git checkout")
    parser.add_argument("--diff", required=True, type=Path, help="diff path to write")
    args = parser.parse_args()

    root = args.root
    cpp_path = root / "managers" / "RoomManager.cpp"
    cmake_path = root / "CMakeLists.txt"
    if not cpp_path.is_file() or not cmake_path.is_file():
        die("root must contain managers/RoomManager.cpp and CMakeLists.txt")
    for rel in NEW_FILES:
        if (root / rel).exists():
            die(f"refusing to overwrite existing {rel}")

    original_cpp = read_source(cpp_path)
    original_cmake = read_source(cmake_path)
    lines = original_cpp.replace("\r\n", "\n").split("\n")
    if lines and lines[-1] == "":
        lines = lines[:-1]

    methods = parse_methods(lines)
    index = {name: find_method(methods, name) for name in ANCHORS}
    ordered = [index[name] for name in ANCHORS]
    if ordered != sorted(ordered):
        die("anchor methods are out of order")

    groups = {
        "managers/RoomManager_Requests.cpp": [
            (index["requestPreJoin"], index["isRoomInCooldown"]),
            (index["sendCreateRoomCommand"], index["verifyMapCrc"]),
        ],
        "managers/RoomManager_Receive.cpp": [
            (index["onConnected"], index["onBotChanged"]),
        ],
        "managers/RoomManager_Players.cpp": [
            (index["onStatsReplyFinished"], index["setIsChatPopupVisible"]),
            (index["logReadyStatesTree"], len(methods) - 1),
        ],
        "managers/RoomManager_State.cpp": [
            (index["createSubStateToString"], index["expireLaunchProtection"]),
        ],
        "managers/RoomManager_Properties.cpp": [
            (index["setIsCreating"], index["lastRoomName"]),
        ],
    }

    assigned = set(range(0, index["requestPreJoin"]))
    for ranges in groups.values():
        for first, last in ranges:
            if first > last:
                die("anchor range is reversed")
            for i in range(first, last + 1):
                if i in assigned:
                    die(f"method {methods[i]['name']} assigned twice")
                assigned.add(i)
    missing = [methods[i]["name"] for i in range(len(methods)) if i not in assigned]
    if missing:
        die("unassigned methods: " + ", ".join(missing))

    includes = include_lines(lines)
    kept = lines[: methods[index["requestPreJoin"]]["start"]]
    written = {
        "managers/RoomManager.cpp": "\n".join(kept) + "\n",
        "CMakeLists.txt": split_cmake(original_cmake),
    }
    for rel, ranges in groups.items():
        body = list(includes) + [FILE_BANNER]
        for first, last in ranges:
            body.extend(span_text(lines, methods, first, last))
        written[rel] = "\n".join(body) + "\n"

    for rel, text in written.items():
        write_source(root / rel, text)
    write_diff(root, args.diff)
    print(f"wrote {len(written)} files and {args.diff}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
