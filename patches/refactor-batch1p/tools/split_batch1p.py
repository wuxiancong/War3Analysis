#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Split War3Launcher managers/HookManager.cpp by section-marker anchors.

Cut points are the two section banners named in the task. A missing or
duplicated anchor is an error. LOG_TAG must appear on exactly one line.
The script writes the kept file, two new translation units, the
CMakeLists.txt registration, and a git diff from an autocrlf=true checkout.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

ANCHOR_REMOTE = "// ==================== 远程函数调用 ===================="
ANCHOR_EXPORTS = "// ==================== 远程函数导出信息相关方法 ===================="
LOG_TAG_LINE = 'static const QString LOG_TAG = "hook_manager";'

NEW_FILES = (
    "managers/HookManager_Exports.cpp",
    "managers/HookManager_Remote.cpp",
)

CMAKE_ANCHOR = "    managers/HookManager.cpp"
CMAKE_INSERT = (
    "    managers/HookManager_Exports.cpp",
    "    managers/HookManager_Remote.cpp",
)

FILE_BANNER = "// 由 HookManager.cpp 按段落切分。函数体保持原样。"
METHOD_RE = re.compile(r"HookManager::(~?[A-Za-z_]\w*)\s*\(")
INCLUDE_RE = re.compile(r"^\s*#include\b")

SECTION_MARKERS = (
    "// ==================== 检查函数 ====================",
    "// ==================== Hook DLL 注入 ====================",
    ANCHOR_REMOTE,
    "// ==================== 处理远程钩子相关的函数 ====================",
    ANCHOR_EXPORTS,
)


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
        if "HookManager::" not in line:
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
        die("HookManager.cpp has no #include lines")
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
            "managers/HookManager.cpp",
            *NEW_FILES,
        ],
    )
    if diff.returncode != 0 or not diff.stdout:
        die(diff.stderr.decode("utf-8", "replace") or "git diff produced no patch")
    diff_path.parent.mkdir(parents=True, exist_ok=True)
    diff_path.write_bytes(diff.stdout.replace(b"\r\n", b"\n"))


def emit_new_file(includes: list[str], log_tag: str, body_lines: list[str]) -> str:
    body = [FILE_BANNER]
    body.extend(includes)
    body.append("")
    body.append(log_tag)
    body.append("")
    body.extend(body_lines)
    return join_lines(body)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True, type=Path, help="clean War3Launcher git checkout")
    parser.add_argument("--diff", required=True, type=Path, help="diff path to write")
    args = parser.parse_args()

    root = args.root
    cpp_path = root / "managers" / "HookManager.cpp"
    cmake_path = root / "CMakeLists.txt"
    header_path = root / "managers" / "HookManager.h"
    if not cpp_path.is_file() or not cmake_path.is_file() or not header_path.is_file():
        die("root must contain managers/HookManager.cpp, managers/HookManager.h and CMakeLists.txt")
    for rel in NEW_FILES:
        if (root / rel).exists():
            die(f"refusing to overwrite existing {rel}")

    original_bytes = cpp_path.read_bytes()
    original_cpp = read_source(cpp_path)
    original_cmake = read_source(cmake_path)
    lines = source_lines(original_cpp)

    log_idx = find_unique_line(lines, LOG_TAG_LINE, "LOG_TAG")
    remote_idx = find_unique_line(lines, ANCHOR_REMOTE, "remote section anchor")
    exports_idx = find_unique_line(lines, ANCHOR_EXPORTS, "exports section anchor")
    if not (log_idx < remote_idx < exports_idx):
        die("section anchors are out of order")
    for marker in SECTION_MARKERS:
        find_unique_line(lines, marker, f"section marker {marker}")

    includes = include_block(lines)
    if includes != lines[: len(includes)]:
        die("include block is not the file prefix")

    keep_lines = lines[:remote_idx]
    remote_lines = lines[remote_idx:exports_idx]
    exports_lines = lines[exports_idx:]
    if count_methods(lines) != 37:
        die(f"expected 37 HookManager definitions, found {count_methods(lines)}")
    if count_methods(keep_lines) != 17:
        die(f"kept file expected 17 definitions, found {count_methods(keep_lines)}")
    if count_methods(remote_lines) != 15:
        die(f"Remote file expected 15 definitions, found {count_methods(remote_lines)}")
    if count_methods(exports_lines) != 5:
        die(f"Exports file expected 5 definitions, found {count_methods(exports_lines)}")
    if original_bytes.endswith(b"\n"):
        die("baseline HookManager.cpp unexpectedly ends with a newline")
    if not exports_lines or exports_lines[-1] != "}":
        die("exports tail is not the original closing brace")

    write_source(root / "managers" / "HookManager.cpp", join_lines(keep_lines), True)
    write_source(
        root / "managers" / "HookManager_Remote.cpp",
        emit_new_file(includes, lines[log_idx], remote_lines),
        True,
    )
    write_source(
        root / "managers" / "HookManager_Exports.cpp",
        emit_new_file(includes, lines[log_idx], exports_lines),
        False,
    )
    write_source(root / "CMakeLists.txt", split_cmake(original_cmake), original_cmake.replace("\r\n", "\n").endswith("\n"))
    write_diff(root, args.diff)
    print(f"wrote {1 + len(NEW_FILES) + 1} files and {args.diff}")
    print("methods=37 keep=17 remote=15 exports=5")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
