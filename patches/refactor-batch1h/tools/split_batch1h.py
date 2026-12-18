#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Split War3Launcher managers/SettingsManager.cpp by method anchors.

Cut points are SettingsManager::<name>( definition lines, plus the unique
section marker that opens the storage helpers. A missing or duplicated anchor
is an error. The script writes the kept file, seven new translation units, the
CMakeLists.txt registration, and a git diff from an autocrlf=true checkout.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

ANCHORS = (
    "getPrimaryScreenInfo",
    "getKey",
    "setAdvancedShoutEffectsEnabled",
    "settingValueTable",
    "applyCameraDistanceFromGame",
    "keySchemeGroupName",
    "switchKeySchemeInternal",
    "applyAllGameSettingsToAppData",
    "languageCode",
    "preloadMapCRCs",
    "loadKeySetting",
    "syncKeySetting",
    "updateSharedMemoryKey",
    "notifyEnabledChanged",
    "initShoutTemplate",
    "reloadChatSettingsFromIni",
    "updateDisplaySettingsToSharedMemory",
    "updateReplaySettingsToSharedMemory",
    "readBootLanguageCode",
    "saveCustomBotServerAcrossStorages",
)

STORAGE_MARKER = "// ==================== 跨线程/启动期 GameConfig.ini 静态读写入口 ===================="

NEW_FILES = (
    "managers/SettingsManager_Setters.cpp",
    "managers/SettingsManager_GameSync.cpp",
    "managers/SettingsManager_KeySchemes.cpp",
    "managers/SettingsManager_Paths.cpp",
    "managers/SettingsManager_SharedMemory.cpp",
    "managers/SettingsManager_Shout.cpp",
    "managers/SettingsManager_Storage.cpp",
)

CMAKE_ANCHOR = "    managers/SettingsManager.cpp"
CMAKE_INSERT = (
    "    managers/SettingsManager_Setters.cpp",
    "    managers/SettingsManager_GameSync.cpp",
    "    managers/SettingsManager_KeySchemes.cpp",
    "    managers/SettingsManager_Paths.cpp",
    "    managers/SettingsManager_SharedMemory.cpp",
    "    managers/SettingsManager_Shout.cpp",
    "    managers/SettingsManager_Storage.cpp",
)

FILE_BANNER = "// 由 SettingsManager.cpp 按方法切分。函数体保持原样。"
METHOD_RE = re.compile(r"SettingsManager::(~?[A-Za-z_]\w*)\s*\(")
STATIC_RE = re.compile(r"^static\s+.+\b([A-Za-z_]\w*)\s*\(")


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


def leading_start(lines: list[str], def_index: int) -> int:
    lead = def_index
    while lead > 0:
        prev = lines[lead - 1].strip()
        if prev.startswith("//"):
            lead -= 1
            continue
        if prev.startswith("#ifdef") or prev.startswith("#ifndef") or prev.startswith("#if "):
            lead -= 1
            continue
        break
    return lead


def unit_signature(lines: list[str], def_index: int) -> str:
    parts = []
    i = def_index
    while i < len(lines):
        parts.append(lines[i].strip())
        joined = " ".join(parts)
        if "{" in joined or (")" in joined and not joined.rstrip().endswith(",")):
            break
        i += 1
    return re.sub(r"\s+", " ", " ".join(parts))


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
        units.append(
            {
                "kind": kind,
                "name": name,
                "def": idx,
                "start": leading_start(lines, idx),
                "signature": unit_signature(lines, idx),
            }
        )
    if not units:
        die("no SettingsManager definitions found")
    for i, unit in enumerate(units):
        unit["end"] = units[i + 1]["start"] if i + 1 < len(units) else len(lines)
    return units


def find_method(units, name: str) -> int:
    hits = [i for i, unit in enumerate(units) if unit["kind"] == "method" and unit["name"] == name]
    if len(hits) != 1:
        die(f"anchor method {name} found {len(hits)} times")
    return hits[0]


def find_marker(lines: list[str], marker: str) -> int:
    hits = [i for i, line in enumerate(lines) if line == marker]
    if len(hits) != 1:
        die(f"section marker found {len(hits)} times")
    return hits[0]


def include_lines(lines: list[str]) -> list[str]:
    found = [line for line in lines if line.strip().startswith("#include")]
    if not found:
        die("SettingsManager.cpp has no #include lines")
    return found


def span_text(lines, units, first: int, last: int) -> list[str]:
    start = units[first]["start"]
    end = units[last]["end"]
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
            "managers/SettingsManager.cpp",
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
    cpp_path = root / "managers" / "SettingsManager.cpp"
    cmake_path = root / "CMakeLists.txt"
    if not cpp_path.is_file() or not cmake_path.is_file():
        die("root must contain managers/SettingsManager.cpp and CMakeLists.txt")
    for rel in NEW_FILES:
        if (root / rel).exists():
            die(f"refusing to overwrite existing {rel}")

    original_cpp = read_source(cpp_path)
    original_cmake = read_source(cmake_path)
    lines = original_cpp.replace("\r\n", "\n").split("\n")
    if lines and lines[-1] == "":
        lines = lines[:-1]

    units = parse_units(lines)
    index = {name: find_method(units, name) for name in ANCHORS}
    ordered = [index[name] for name in ANCHORS]
    if ordered != sorted(ordered):
        die("anchor methods are out of order")

    marker = find_marker(lines, STORAGE_MARKER)
    storage_first = index["readBootLanguageCode"]
    if units[storage_first]["start"] <= marker:
        die("storage marker is not before readBootLanguageCode")
    if storage_first == 0 or units[storage_first - 1]["end"] != units[storage_first]["start"]:
        die("storage marker attachment is inconsistent")
    # The section marker is separated from readBootLanguageCode by a blank line,
    # so it is not a tightly leading comment. It still opens Storage.cpp.
    units[storage_first]["start"] = marker
    units[storage_first - 1]["end"] = marker

    groups = {
        "managers/SettingsManager_Setters.cpp": [
            (index["getKey"], index["setAdvancedShoutEffectsEnabled"]),
        ],
        "managers/SettingsManager_GameSync.cpp": [
            (index["settingValueTable"], index["applyCameraDistanceFromGame"]),
            (index["applyAllGameSettingsToAppData"], index["applyAllGameSettingsToAppData"]),
            (index["loadKeySetting"], index["syncKeySetting"]),
        ],
        "managers/SettingsManager_KeySchemes.cpp": [
            (index["keySchemeGroupName"], index["switchKeySchemeInternal"]),
        ],
        "managers/SettingsManager_Paths.cpp": [
            (index["languageCode"], index["preloadMapCRCs"]),
        ],
        "managers/SettingsManager_SharedMemory.cpp": [
            (index["updateSharedMemoryKey"], index["notifyEnabledChanged"]),
            (index["updateDisplaySettingsToSharedMemory"], index["updateReplaySettingsToSharedMemory"]),
        ],
        "managers/SettingsManager_Shout.cpp": [
            (index["initShoutTemplate"], index["reloadChatSettingsFromIni"]),
        ],
        "managers/SettingsManager_Storage.cpp": [
            (index["readBootLanguageCode"], index["saveCustomBotServerAcrossStorages"]),
        ],
    }

    assigned = set(range(0, index["getKey"]))
    for ranges in groups.values():
        for first, last in ranges:
            if first > last:
                die("anchor range is reversed")
            for i in range(first, last + 1):
                if i in assigned:
                    die(f"unit {units[i]['name']} assigned twice")
                assigned.add(i)
    missing = [units[i]["name"] for i in range(len(units)) if i not in assigned]
    if missing:
        die("unassigned units: " + ", ".join(missing))

    if units[index["saveCustomBotServerAcrossStorages"]] is not units[-1]:
        die("saveCustomBotServerAcrossStorages is not the last top-level definition")

    includes = include_lines(lines)
    kept = lines[: units[index["getKey"]]["start"]]
    written = {
        "managers/SettingsManager.cpp": "\n".join(kept) + "\n",
        "CMakeLists.txt": split_cmake(original_cmake),
    }
    for rel, ranges in groups.items():
        body = list(includes) + [FILE_BANNER]
        for first, last in ranges:
            body.extend(span_text(lines, units, first, last))
        written[rel] = "\n".join(body) + "\n"

    for rel, text in written.items():
        write_source(root / rel, text)
    write_diff(root, args.diff)
    print(f"wrote {len(written)} files and {args.diff}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
