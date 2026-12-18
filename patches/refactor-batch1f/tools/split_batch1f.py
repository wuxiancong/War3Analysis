#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Split War3Launcher managers/NetworkManager.cpp by section markers.

The script cuts on marker text, not line numbers. A missing or duplicated
anchor is an error. It writes the kept file, the four new translation units,
the CMakeLists.txt registration, and a git-applyable diff.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

ANCHORS = (
    "// ==================== 初始化函数 ====================",
    "// ==================== Socket管理 ====================",
    "// ==================== 核心网络功能 ====================",
    "// ==================== 二进制协议核心发送逻辑 ====================",
    "// ==================== 业务指令实现 ====================",
    "// ==================== 接收与处理 ====================",
    "// ==================== 响应处理具体实现 ====================",
    "// ==================== 定时器与心跳 ====================",
    "// ==================== IPC 复杂逻辑  ====================",
    "// ==================== 文件上传 ====================",
    "// ==================== NAT 检测 ====================",
    "// ==================== 辅助函数 ====================",
)

CUT_COMMANDS = "// ==================== 业务指令实现 ===================="
CUT_RECEIVE = "// ==================== 接收与处理 ===================="
CUT_TIMERS = "// ==================== 定时器与心跳 ===================="
CUT_HELPERS = "// ==================== 辅助函数 ===================="

CMAKE_ANCHOR = "    managers/NetworkManager_Responses.cpp"
CMAKE_INSERT = (
    "    managers/NetworkManager_Commands.cpp",
    "    managers/NetworkManager_Receive.cpp",
    "    managers/NetworkManager_Timers.cpp",
    "    managers/NetworkManager_Helpers.cpp",
)

NEW_FILES = (
    ("managers/NetworkManager_Commands.cpp", CUT_COMMANDS, CUT_RECEIVE),
    ("managers/NetworkManager_Receive.cpp", CUT_RECEIVE, CUT_TIMERS),
    ("managers/NetworkManager_Timers.cpp", CUT_TIMERS, CUT_HELPERS),
    ("managers/NetworkManager_Helpers.cpp", CUT_HELPERS, None),
)

FILE_BANNER = "// 由 NetworkManager.cpp 按段落标记拆出。函数体保持原样。"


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


def find_anchor(lines: list[str], marker: str) -> int:
    hits = [i for i, line in enumerate(lines) if line.rstrip("\r\n") == marker]
    if len(hits) != 1:
        die(f"anchor {marker!r} found {len(hits)} times")
    return hits[0]


def include_lines(lines: list[str]) -> list[str]:
    found = []
    for line in lines:
        stripped = line.strip()
        if stripped.startswith("#include"):
            found.append(line.rstrip("\r\n"))
        elif found and stripped and not stripped.startswith("//"):
            break
    if not found or found[0] != '#include "../managers/NetworkManager.h"':
        die("NetworkManager.cpp include block does not start with NetworkManager.h")
    return found


def section(lines: list[str], start: int, end: int | None) -> list[str]:
    chunk = lines[start:] if end is None else lines[start:end]
    if not chunk:
        die("empty section")
    return [line.rstrip("\r\n") for line in chunk]


def render(lines: list[str]) -> str:
    return "\n".join(lines) + "\n"


def rewrite_diff(raw: bytes, repo_path: str, new_file: bool) -> bytes:
    text = raw.decode("utf-8")
    out = []
    for line in text.splitlines():
        if line.startswith("diff --git "):
            out.append(f"diff --git a/{repo_path} b/{repo_path}")
        elif line.startswith("--- "):
            out.append("--- /dev/null" if new_file else f"--- a/{repo_path}")
        elif line.startswith("+++ "):
            out.append(f"+++ b/{repo_path}")
        else:
            out.append(line)
    return ("\n".join(out) + "\n").encode("utf-8")


def git_diff(old: Path | None, new: Path, repo_path: str) -> bytes:
    left = "NUL" if old is None else str(old)
    proc = subprocess.run(
        ["git", "diff", "--no-index", "--", left, str(new)],
        capture_output=True,
    )
    if proc.returncode not in (0, 1) or not proc.stdout:
        die(f"git diff failed for {repo_path}: {proc.stderr.decode('utf-8', 'replace')}")
    return rewrite_diff(proc.stdout, repo_path, old is None)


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


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True, type=Path, help="clean War3Launcher tree")
    parser.add_argument("--diff", required=True, type=Path, help="diff path to write")
    args = parser.parse_args()

    root = args.root
    cpp_path = root / "managers" / "NetworkManager.cpp"
    cmake_path = root / "CMakeLists.txt"
    if not cpp_path.is_file() or not cmake_path.is_file():
        die("root must contain managers/NetworkManager.cpp and CMakeLists.txt")
    for rel, _, _ in NEW_FILES:
        if (root / rel).exists():
            die(f"refusing to overwrite existing {rel}")

    original_cpp = read_source(cpp_path)
    original_cmake = read_source(cmake_path)
    lines = original_cpp.replace("\r\n", "\n").split("\n")
    if lines and lines[-1] == "":
        lines = lines[:-1]

    positions = [find_anchor(lines, marker) for marker in ANCHORS]
    if positions != sorted(positions):
        die("section markers are out of order")

    includes = include_lines(lines)
    cut_commands = find_anchor(lines, CUT_COMMANDS)
    kept = [line.rstrip("\r\n") for line in lines[:cut_commands]]
    if not kept or kept[-1] != "":
        # The original file has a blank line before the commands marker.
        # Keep whatever precedes the marker; do not invent a separator.
        pass

    written = {
        "managers/NetworkManager.cpp": render(kept),
        "CMakeLists.txt": split_cmake(original_cmake),
    }
    for rel, start_marker, end_marker in NEW_FILES:
        start = find_anchor(lines, start_marker)
        end = None if end_marker is None else find_anchor(lines, end_marker)
        body = includes + [FILE_BANNER] + section(lines, start, end)
        written[rel] = render(body)

    staging = root / ".split_batch1f_orig"
    staging.mkdir(exist_ok=True)
    orig_cpp = staging / "NetworkManager.cpp"
    orig_cmake = staging / "CMakeLists.txt"
    orig_cpp.write_bytes(original_cpp.encode("utf-8"))
    orig_cmake.write_bytes(original_cmake.encode("utf-8"))

    for rel, text in written.items():
        write_source(root / rel, text)

    chunks = [
        git_diff(orig_cmake, cmake_path, "CMakeLists.txt"),
        git_diff(orig_cpp, cpp_path, "managers/NetworkManager.cpp"),
    ]
    for rel, _, _ in NEW_FILES:
        chunks.append(git_diff(None, root / rel, rel))
    args.diff.parent.mkdir(parents=True, exist_ok=True)
    args.diff.write_bytes(b"".join(chunks))

    orig_cpp.unlink()
    orig_cmake.unlink()
    staging.rmdir()
    print(f"wrote {len(written)} files and {args.diff}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
