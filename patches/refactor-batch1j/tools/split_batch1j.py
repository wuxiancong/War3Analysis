#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Split War3Launcher managers/ClientManager.cpp by method anchors.

Cut points are ClientManager::<name>( definition lines and the two file-local
free functions. A missing or duplicated anchor is an error. The script writes
the kept file, four new translation units, ClientManager_internal.h, the
CMakeLists.txt registration, and a git diff from an autocrlf=true checkout.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

FREE_FUNCS = (
    "displayedBotServerName",
    "applyDirectConnectForLocalHost",
)

ANCHORS = (
    "instance",
    "cleanup",
    "applyDirectConnectForLocalHost",
    "login",
    "logout",
    "registerAccount",
    "makeRoomKey",
    "refreshAllRoomPings",
    "createChatCommandPacket",
    "setAutoRefresh",
    "applyConnectRedirectForRoom",
    "removeRoomFromList",
    "requestGameList",
    "setEmail",
    "disconnect",
    "onConnected",
    "onDisconnected",
    "onError",
    "onReadyRead",
    "onBotInfosUpdated",
    "onRoomPongReceived",
    "sendPacket",
    "processBNCSPacket",
    "processForwardedBNCSPacket",
    "publishGameList",
    "roomRequiresPassword",
    "verifyRoomPassword",
    "handleGameList",
    "handleChatEvent",
    "handleChannelList",
    "channelListText",
    "enterChat",
    "requestChannelList",
    "requestOnlineCount",
    "startOnlineCountPolling",
    "stopOnlineCountPolling",
    "joinChannel",
    "handleGetIconData",
    "handleGetFileTime",
    "handleAuthInfo",
    "handleAuthCheck",
    "handleAccountCreate",
    "handleAccountLogon",
    "handleLogonProof",
    "handleSetEmail",
    "failAuthentication",
    "authFlowToString",
    "beginAccountAuthentication",
    "requestBnetFileTime",
    "requestBnetIconData",
    "ensureBnetFileCached",
    "startBnftpDownload",
    "checkRevisionFlat",
    "decodeStatString",
    "extractModeFromName",
    "extractMPQNumber",
    "parseStatus",
    "statusToString",
    "displayedBotServerName",
)

NEW_CPPS = (
    "managers/ClientManager_Auth.cpp",
    "managers/ClientManager_Bnftp.cpp",
    "managers/ClientManager_Chat.cpp",
    "managers/ClientManager_Rooms.cpp",
)
INTERNAL_H = "managers/ClientManager_internal.h"
NEW_FILES = NEW_CPPS + (INTERNAL_H,)

CMAKE_CPP_ANCHOR = "    managers/ClientManager.cpp"
CMAKE_H_ANCHOR = "    managers/ClientManager.h"
CMAKE_CPP_INSERT = (
    "    managers/ClientManager_Auth.cpp",
    "    managers/ClientManager_Bnftp.cpp",
    "    managers/ClientManager_Chat.cpp",
    "    managers/ClientManager_Rooms.cpp",
)
CMAKE_H_INSERT = "    managers/ClientManager_internal.h"

FILE_BANNER = "// 由 ClientManager.cpp 按职责切分。函数体保持原样。"
INTERNAL_INCLUDE = '#include "../managers/ClientManager_internal.h"'
INTERNAL_HEADER = """#pragma once

class QString;
class QTcpSocket;

void applyDirectConnectForLocalHost(QTcpSocket *socket, const QString &host, const QString &logFile);
"""

METHOD_RE = re.compile(r"ClientManager::(~?[A-Za-z_]\w*)\s*\(")
FREE_RE = re.compile(
    r"^static\s+\S+\s+(displayedBotServerName|applyDirectConnectForLocalHost)\s*\("
)

KEEP_NAMES = (
    "instance",
    "ClientManager",
    "~ClientManager",
    "cleanup",
    "applyDirectConnectForLocalHost",
    "login",
    "logout",
    "registerAccount",
    "setEmail",
    "disconnect",
    "onConnected",
    "onDisconnected",
    "onError",
    "onReadyRead",
    "sendPacket",
    "processBNCSPacket",
    "processForwardedBNCSPacket",
)

GROUPS = {
    "managers/ClientManager_Rooms.cpp": (
        "displayedBotServerName",
        "makeRoomKey",
        "refreshAllRoomPings",
        "setAutoRefresh",
        "applyConnectRedirectForRoom",
        "removeRoomFromList",
        "requestGameList",
        "onBotInfosUpdated",
        "onRoomPongReceived",
        "publishGameList",
        "roomRequiresPassword",
        "verifyRoomPassword",
        "handleGameList",
        "decodeStatString",
        "extractModeFromName",
        "parseStatus",
        "statusToString",
    ),
    "managers/ClientManager_Chat.cpp": (
        "createChatCommandPacket",
        "handleChatEvent",
        "handleChannelList",
        "channelListText",
        "enterChat",
        "requestChannelList",
        "requestOnlineCount",
        "startOnlineCountPolling",
        "stopOnlineCountPolling",
        "joinChannel",
    ),
    "managers/ClientManager_Auth.cpp": (
        "handleAuthInfo",
        "handleAuthCheck",
        "handleAccountCreate",
        "handleAccountLogon",
        "handleLogonProof",
        "handleSetEmail",
        "failAuthentication",
        "authFlowToString",
        "beginAccountAuthentication",
        "checkRevisionFlat",
        "extractMPQNumber",
    ),
    "managers/ClientManager_Bnftp.cpp": (
        "handleGetIconData",
        "handleGetFileTime",
        "requestBnetFileTime",
        "requestBnetIconData",
        "ensureBnetFileCached",
        "startBnftpDownload",
    ),
}


def die(message: str) -> None:
    print(message, file=sys.stderr)
    raise SystemExit(1)


def read_source(path: Path) -> tuple[str, bool]:
    data = path.read_bytes()
    if data.startswith(b"\xef\xbb\xbf"):
        die(f"UTF-8 BOM is not allowed: {path}")
    if b"\n" in data and data.count(b"\n") != data.count(b"\r\n"):
        die(f"expected CRLF line endings: {path}")
    ends_with_newline = data.endswith(b"\n")
    return data.decode("utf-8"), ends_with_newline


def write_source(path: Path, text: str, newline_at_eof: bool = True) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    body = text.replace("\r\n", "\n").replace("\n", "\r\n")
    if newline_at_eof:
        if not body.endswith("\r\n"):
            body += "\r\n"
    else:
        body = body.rstrip("\r\n")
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
        free = FREE_RE.match(line)
        if free:
            units.append({"kind": "free", "name": free.group(1), "def": idx})
            continue
        if "ClientManager::" not in line:
            continue
        matches = METHOD_RE.findall(line)
        if not matches:
            continue
        units.append({"kind": "method", "name": matches[-1], "def": idx})
    units.sort(key=lambda unit: unit["def"])
    if not units:
        die("no ClientManager definitions found")
    floor = 0
    for i, unit in enumerate(units):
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
        die("ClientManager.cpp has no #include lines")
    return prefix


def unit_text(lines: list[str], unit: dict) -> list[str]:
    return lines[unit["start"] : unit["end"]]


def strip_static_apply(lines: list[str]) -> list[str]:
    out = []
    changed = 0
    for line in lines:
        if line.startswith("static void applyDirectConnectForLocalHost("):
            out.append(line[len("static ") :])
            changed += 1
        else:
            out.append(line)
    if changed != 1:
        die(f"applyDirectConnectForLocalHost static definition found {changed} times")
    return out


def split_cmake(text: str) -> str:
    lines = text.replace("\r\n", "\n").split("\n")
    ended = bool(lines and lines[-1] == "")
    if ended:
        lines = lines[:-1]
    h_hits = [i for i, line in enumerate(lines) if line == CMAKE_H_ANCHOR]
    cpp_hits = [i for i, line in enumerate(lines) if line == CMAKE_CPP_ANCHOR]
    if len(h_hits) != 1:
        die(f"CMake header anchor found {len(h_hits)} times")
    if len(cpp_hits) != 1:
        die(f"CMake cpp anchor found {len(cpp_hits)} times")
    if CMAKE_H_INSERT in lines:
        die(f"CMakeLists.txt already contains {CMAKE_H_INSERT.strip()}")
    for item in CMAKE_CPP_INSERT:
        if item in lines:
            die(f"CMakeLists.txt already contains {item.strip()}")
    cpp_at = cpp_hits[0]
    lines[cpp_at + 1 : cpp_at + 1] = list(CMAKE_CPP_INSERT)
    h_at = h_hits[0]
    lines[h_at + 1 : h_at + 1] = [CMAKE_H_INSERT]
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
            "managers/ClientManager.cpp",
            *NEW_FILES,
        ],
    )
    if diff.returncode != 0 or not diff.stdout:
        die(diff.stderr.decode("utf-8", "replace") or "git diff produced no patch")
    diff_path.parent.mkdir(parents=True, exist_ok=True)
    diff_path.write_bytes(diff.stdout.replace(b"\r\n", b"\n"))


def emit_new_file(prefix: list[str], units: list[dict], lines: list[str], names: tuple[str, ...], extra_includes: tuple[str, ...]) -> str:
    body = [FILE_BANNER]
    body.extend(prefix)
    if prefix and prefix[-1].strip() != "":
        body.append("")
    for inc in extra_includes:
        body.append(inc)
    if extra_includes:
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
    cpp_path = root / "managers" / "ClientManager.cpp"
    cmake_path = root / "CMakeLists.txt"
    header_path = root / "managers" / "ClientManager.h"
    if not cpp_path.is_file() or not cmake_path.is_file() or not header_path.is_file():
        die("root must contain managers/ClientManager.cpp, managers/ClientManager.h and CMakeLists.txt")
    for rel in NEW_FILES:
        if (root / rel).exists():
            die(f"refusing to overwrite existing {rel}")

    original_cpp, cpp_newline = read_source(cpp_path)
    original_cmake, _ = read_source(cmake_path)
    raw_lines = original_cpp.replace("\r\n", "\n").split("\n")
    if raw_lines and raw_lines[-1] == "":
        raw_lines = raw_lines[:-1]
    lines = raw_lines

    units = parse_units(lines)
    names = [unit["name"] for unit in units]
    for required in ("ClientManager", "~ClientManager", *ANCHORS):
        find_unit(units, required)

    assigned = {}
    for name in KEEP_NAMES:
        assigned[name] = "managers/ClientManager.cpp"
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
    keep_units = [unit for unit in units if assigned[unit["name"]] == "managers/ClientManager.cpp"]
    keep_units.sort(key=lambda unit: unit["def"])
    kept_lines = list(prefix)
    if kept_lines and kept_lines[-1].strip() != "":
        kept_lines.append("")
    kept_lines.append(INTERNAL_INCLUDE)
    kept_lines.append("")
    for unit in keep_units:
        chunk = unit_text(lines, unit)
        if unit["name"] == "applyDirectConnectForLocalHost":
            chunk = strip_static_apply(chunk)
        kept_lines.extend(chunk)
    kept_text = "\n".join(kept_lines)

    written_cpp = {
        "managers/ClientManager.cpp": kept_text,
    }
    last_name = units[-1]["name"]
    for rel, group in GROUPS.items():
        extra = (INTERNAL_INCLUDE,) if rel.endswith("_Bnftp.cpp") else ()
        written_cpp[rel] = emit_new_file(prefix, units, lines, group, extra)

    write_source(root / "managers" / "ClientManager.cpp", written_cpp["managers/ClientManager.cpp"], True)
    for rel in NEW_CPPS:
        ends_here = last_name in GROUPS[rel] and GROUPS[rel][-1] == last_name
        write_source(
            root / rel,
            written_cpp[rel],
            newline_at_eof=cpp_newline or not ends_here,
        )
    write_source(root / INTERNAL_H, INTERNAL_HEADER, True)
    write_source(root / "CMakeLists.txt", split_cmake(original_cmake), True)
    write_diff(root, args.diff)
    print(f"wrote {1 + len(NEW_CPPS) + 2} files and {args.diff}")
    print(f"units={len(units)} original_eof_newline={cpp_newline}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
