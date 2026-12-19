#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Split War3Launcher managers/RoomManager_Players.cpp by definition anchors.

Cut points are the two RoomManager definition lines named in the task. A
missing or duplicated anchor is an error. Brace depth at each cut must be 0.
The script writes the kept file, two new translation units, the
CMakeLists.txt registration, and a git diff from an autocrlf=true checkout.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

ANCHOR_RANK = "QStringList RoomManager::rankCodes() const"
ANCHOR_STATS = "void RoomManager::viewPlayerStats(const QString &userName)"

NEW_FILES = (
    "managers/RoomManager_Players_Rank.cpp",
    "managers/RoomManager_Players_Stats.cpp",
)

CMAKE_ANCHOR = "    managers/RoomManager_Players.cpp"
CMAKE_INSERT = (
    "    managers/RoomManager_Players_Rank.cpp",
    "    managers/RoomManager_Players_Stats.cpp",
)

FILE_BANNER = "// 由 RoomManager_Players.cpp 按职责切分。函数体保持原样。"
ORIG_BANNER = "// 由 RoomManager.cpp 按方法切分。函数体保持原样。"
METHOD_RE = re.compile(r"RoomManager::(~?[A-Za-z_]\w*)\s*\(")
INCLUDE_RE = re.compile(r"^\s*#include\b")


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


def source_lines(original: str) -> list[str]:
    text = original.replace("\r\n", "\n")
    raw_lines = text.split("\n")
    if text.endswith("\n") and raw_lines and raw_lines[-1] == "":
        raw_lines = raw_lines[:-1]
        if text.endswith("\n\n"):
            raw_lines.append("")
    return raw_lines


def join_lines(lines: list[str]) -> str:
    trailing = 0
    idx = len(lines) - 1
    while idx >= 0 and lines[idx] == "":
        trailing += 1
        idx -= 1
    text = "\n".join(lines)
    if trailing == 1:
        text += "\n"
    return text


def write_source(path: Path, text: str, final_newline: bool) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    body = text.replace("\r\n", "\n").replace("\n", "\r\n")
    if final_newline:
        if not body.endswith("\r\n"):
            body += "\r\n"
    elif body.endswith("\r\n"):
        body = body[: -len("\r\n")]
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


def find_unique_line(lines: list[str], target: str, label: str) -> int:
    hits = [i for i, line in enumerate(lines) if line == target]
    if len(hits) != 1:
        die(f"{label} found {len(hits)} times")
    return hits[0]


def count_methods(lines: list[str]) -> int:
    count = 0
    for line in lines:
        stripped = line.lstrip()
        if stripped.startswith("//") or stripped.startswith("/*") or stripped.startswith("*"):
            continue
        if "RoomManager::" not in line:
            continue
        if METHOD_RE.search(line):
            count += 1
    return count


def include_block(lines: list[str]) -> list[str]:
    last = -1
    for i, line in enumerate(lines):
        if INCLUDE_RE.match(line):
            last = i
        elif last >= 0 and line.strip() != "":
            break
    if last < 0:
        die("RoomManager_Players.cpp has no #include lines")
    return lines[: last + 1]


def split_cmake(text: str) -> str:
    lines = text.replace("\r\n", "\n").split("\n")
    ended_nl = text.replace("\r\n", "\n").endswith("\n")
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
    out = "\n".join(lines)
    if ended_nl:
        out += "\n"
    return out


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
            "managers/RoomManager_Players.cpp",
            *NEW_FILES,
        ],
    )
    if diff.returncode != 0 or not diff.stdout:
        die(diff.stderr.decode("utf-8", "replace") or "git diff produced no patch")
    diff_path.parent.mkdir(parents=True, exist_ok=True)
    diff_path.write_bytes(diff.stdout.replace(b"\r\n", b"\n"))


def emit_new_file(includes: list[str], body_lines: list[str]) -> str:
    body = list(includes)
    body.append(FILE_BANNER)
    body.extend(body_lines)
    return join_lines(body)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True, type=Path, help="clean War3Launcher git checkout")
    parser.add_argument("--diff", required=True, type=Path, help="diff path to write")
    args = parser.parse_args()

    root = args.root
    cpp_path = root / "managers" / "RoomManager_Players.cpp"
    cmake_path = root / "CMakeLists.txt"
    header_path = root / "managers" / "RoomManager.h"
    if not cpp_path.is_file() or not cmake_path.is_file() or not header_path.is_file():
        die("root must contain managers/RoomManager_Players.cpp, managers/RoomManager.h and CMakeLists.txt")
    for rel in NEW_FILES:
        if (root / rel).exists():
            die(f"refusing to overwrite existing {rel}")

    original_bytes = cpp_path.read_bytes()
    original_cpp = read_source(cpp_path)
    original_cmake = read_source(cmake_path)
    lines = source_lines(original_cpp)

    rank_idx = find_unique_line(lines, ANCHOR_RANK, "rankCodes anchor")
    stats_idx = find_unique_line(lines, ANCHOR_STATS, "viewPlayerStats anchor")
    if not (rank_idx < stats_idx):
        die("definition anchors are out of order")

    text = "\n".join(lines) + "\n"
    depths = line_start_depths(text)
    for idx, label in ((rank_idx, "rankCodes"), (stats_idx, "viewPlayerStats")):
        if idx >= len(depths) or depths[idx] != 0:
            depth = depths[idx] if idx < len(depths) else "missing"
            die(f"brace depth at {label} cut is {depth}, expected 0")

    includes = include_block(lines)
    if includes != lines[: len(includes)]:
        die("include block is not the file prefix")
    if len(includes) != 37:
        die(f"expected 37 include lines, found {len(includes)}")
    if lines[len(includes)] != ORIG_BANNER:
        die("original split comment is not immediately after includes")

    keep_lines = lines[:rank_idx]
    rank_lines = lines[rank_idx:stats_idx]
    stats_lines = lines[stats_idx:]
    if count_methods(lines) != 31:
        die(f"expected 31 RoomManager definitions, found {count_methods(lines)}")
    if count_methods(keep_lines) != 17:
        die(f"kept file expected 17 definitions, found {count_methods(keep_lines)}")
    if count_methods(rank_lines) != 9:
        die(f"Rank file expected 9 definitions, found {count_methods(rank_lines)}")
    if count_methods(stats_lines) != 5:
        die(f"Stats file expected 5 definitions, found {count_methods(stats_lines)}")
    if not original_bytes.endswith(b"}\r\n"):
        die("baseline RoomManager_Players.cpp does not end with } + CRLF")
    if original_bytes.endswith(b"\r\n\r\n"):
        die("baseline RoomManager_Players.cpp unexpectedly ends with a blank line")
    if not stats_lines or stats_lines[-1] != "}":
        die("stats tail is not the original closing brace")
    if keep_lines[-1] != "" or rank_lines[-1] != "":
        die("cut blank line did not stay with the previous segment")

    write_source(root / "managers" / "RoomManager_Players.cpp", join_lines(keep_lines), True)
    write_source(
        root / "managers" / "RoomManager_Players_Rank.cpp",
        emit_new_file(includes, rank_lines),
        True,
    )
    write_source(
        root / "managers" / "RoomManager_Players_Stats.cpp",
        emit_new_file(includes, stats_lines),
        True,
    )
    write_source(
        root / "CMakeLists.txt",
        split_cmake(original_cmake),
        original_cmake.replace("\r\n", "\n").endswith("\n"),
    )
    write_diff(root, args.diff)
    print(f"wrote {1 + len(NEW_FILES) + 1} files and {args.diff}")
    print("methods=31 keep=17 rank=9 stats=5")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
