#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6p 可重放切分脚本：按锚点将 war3hook_lobby_list.cpp 拆分为 3 个文件并更新 CMakeLists.txt。

用法：
  python split_batch6p.py --repo <干净 War3Launcher 目录（core.autocrlf=true）> [--diff-out <输出 diff 路径>]

特点：
  - 不使用硬编码行号，全部按唯一锚点切分：
    1) `// GameCustomGameJoinMyRoom Hook 实现` 横幅首行 `// ====` 之前；
    2) `#ifndef DISABLED_HOOK` 所在行之前（文件中必须唯一出现）。
  - 切口处强制校验 `#if` / `{}` / `()` 深度为 0，否则报错退出。
  - 不新建头文件，不修改任何 `static` 或既有头文件。
  - 工作区文件严格写入 UTF-8（无 BOM）+ CRLF；在 core.autocrlf=true 的 git 仓库中 `git diff` 产出标准 LF 补丁，
    同时兼容 `git apply` 与 `git apply --cached`。
"""
from __future__ import annotations

import argparse
import subprocess
from pathlib import Path

OLD_RETAINED_TITLE = "// war3hook_lobby_list.cpp —— 战网大厅、自定义游戏房间列表与建房/加房 Hook"
NEW_RETAINED_TITLE = "// war3hook_lobby_list.cpp —— 战网大厅 Hook：大厅新闻/热键/发聊天/进自定义游戏"

NEW_FILE_HEADERS = {
    "war3hook_lobby_list_rooms.cpp": [
        "// war3hook_lobby_list_rooms.cpp —— 战网大厅 Hook：房间列表填充/可见行/房间广告",
        "// 由 war3hook_lobby_list.cpp 按钩子拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        '#include "war3hook_internal_lobby.h"',
        "",
    ],
    "war3hook_lobby_list_host.cpp": [
        "// war3hook_lobby_list_host.cpp —— 战网大厅 Hook：建房/开主机/完成游戏列表（DISABLED_HOOK 守卫块）",
        "// 由 war3hook_lobby_list.cpp 按钩子拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        '#include "war3hook_internal_lobby.h"',
        "",
    ],
}

NEW_CPP_FILES_SORTED = [
    "hooker/war3hook_lobby_list_host.cpp",
    "hooker/war3hook_lobby_list_rooms.cpp",
]


def strip_comments_and_strings(line: str, in_block: bool) -> tuple[str, bool]:
    out = []
    i = 0
    n = len(line)
    while i < n:
        if in_block:
            end = line.find("*/", i)
            if end == -1:
                return "".join(out), True
            in_block = False
            i = end + 2
            continue
        if line[i : i + 2] == "//":
            break
        if line[i : i + 2] == "/*":
            in_block = True
            i += 2
            continue
        if line[i] in ('"', "'"):
            q = line[i]
            i += 1
            while i < n and line[i] != q:
                i += 2 if line[i] == "\\" else 1
            i += 1
            continue
        out.append(line[i])
        i += 1
    return "".join(out), in_block


def write_crlf(path: Path, lines: list[str]) -> None:
    text = "\r\n".join(lines) + "\r\n"
    path.write_bytes(text.encode("utf-8"))


def split_lobby_list(repo: Path) -> None:
    hooker = repo / "hooker"
    src_path = hooker / "war3hook_lobby_list.cpp"
    if not src_path.exists():
        raise SystemExit(f"[ERROR] Not found: {src_path}")
    raw = src_path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"[ERROR] Input has UTF-8 BOM: {src_path}")
    lines = raw.decode("utf-8").splitlines()

    if lines[0] != OLD_RETAINED_TITLE:
        raise SystemExit(f"[ERROR] Unexpected line 1: {lines[0]!r}")

    for nf in NEW_CPP_FILES_SORTED:
        if (repo / nf).exists():
            raise SystemExit(f"[ERROR] Target file already exists: {nf}")

    # 计算每行开始前的 #if / {} / () 深度
    line_states: list[tuple[int, int, int]] = []
    if_depth = 0
    brace_depth = 0
    paren_depth = 0
    in_block = False
    for ln in lines:
        line_states.append((if_depth, brace_depth, paren_depth))
        s = ln.strip()
        if s.startswith("#if"):
            if_depth += 1
        elif s.startswith("#endif"):
            if_depth -= 1
        code, in_block = strip_comments_and_strings(ln, in_block)
        brace_depth += code.count("{") - code.count("}")
        paren_depth += code.count("(") - code.count(")")

    # 锚点 1：`// GameCustomGameJoinMyRoom Hook 实现` 横幅首行 `// ====`
    rooms_hits = [
        i - 1
        for i in range(1, len(lines) - 1)
        if lines[i] == "// GameCustomGameJoinMyRoom Hook 实现"
        and lines[i - 1].startswith("// ====")
        and lines[i + 1].startswith("// ====")
    ]
    if len(rooms_hits) != 1:
        raise SystemExit(f"[ERROR] Rooms banner anchor expected 1 match, got {len(rooms_hits)}: {[h + 1 for h in rooms_hits]}")
    cut_rooms = rooms_hits[0]

    # 锚点 2：`#ifndef DISABLED_HOOK`（全文件必须只出现一次）
    host_hits = [i for i, l in enumerate(lines) if l.strip() == "#ifndef DISABLED_HOOK"]
    if len(host_hits) != 1:
        raise SystemExit(f"[ERROR] '#ifndef DISABLED_HOOK' anchor expected 1 match, got {len(host_hits)}: {[h + 1 for h in host_hits]}")
    cut_host = host_hits[0]

    if not (0 < cut_rooms < cut_host < len(lines)):
        raise SystemExit(f"[ERROR] Anchor order violated: cut_rooms={cut_rooms+1}, cut_host={cut_host+1}")

    for label, cut_idx in (("rooms", cut_rooms), ("host", cut_host)):
        idp, bdp, pdp = line_states[cut_idx]
        if idp != 0 or bdp != 0 or pdp != 0:
            raise SystemExit(
                f"[ERROR] Cut point {label!r} (L{cut_idx+1}) not at top-level: "
                f"if_depth={idp}, brace={bdp}, paren={pdp}"
            )

    # 写出 3 个文件
    write_crlf(hooker / "war3hook_lobby_list.cpp", [NEW_RETAINED_TITLE, *lines[1:cut_rooms]])
    write_crlf(hooker / "war3hook_lobby_list_rooms.cpp", [*NEW_FILE_HEADERS["war3hook_lobby_list_rooms.cpp"], *lines[cut_rooms:cut_host]])
    write_crlf(hooker / "war3hook_lobby_list_host.cpp", [*NEW_FILE_HEADERS["war3hook_lobby_list_host.cpp"], *lines[cut_host:]])

    # 更新 CMakeLists.txt（只改 War3Hook 目标块，登记在 hooker/war3hook_lobby_list.cpp 下面，按文件名排序）
    cm_path = repo / "CMakeLists.txt"
    cm_lines = cm_path.read_bytes().decode("utf-8").splitlines()
    if sum(1 for l in cm_lines if l.strip() == "hooker/war3hook_lobby_list.cpp") != 1:
        raise SystemExit("[ERROR] CMakeLists.txt anchor 'hooker/war3hook_lobby_list.cpp' not unique")
    existing = set(l.strip() for l in cm_lines)
    for nf in NEW_CPP_FILES_SORTED:
        if nf in existing:
            raise SystemExit(f"[ERROR] CMakeLists.txt already contains {nf}")

    new_cm = []
    for l in cm_lines:
        new_cm.append(l)
        if l.strip() == "hooker/war3hook_lobby_list.cpp":
            indent = l[: len(l) - len(l.lstrip())]
            for nf in NEW_CPP_FILES_SORTED:
                new_cm.append(f"{indent}{nf}")
    write_crlf(cm_path, new_cm)
    print(f"[OK] Split war3hook_lobby_list.cpp into 3 files in {repo}")


def export_diff(repo: Path, diff_out: Path) -> None:
    subprocess.run(
        ["git", "-C", str(repo), "add", "-N", *NEW_CPP_FILES_SORTED],
        check=True,
    )
    res = subprocess.run(
        ["git", "-C", str(repo), "diff", "--", "CMakeLists.txt", "hooker/war3hook_lobby_list.cpp", *NEW_CPP_FILES_SORTED],
        check=True,
        capture_output=True,
    )
    diff_out.parent.mkdir(parents=True, exist_ok=True)
    diff_out.write_bytes(res.stdout)
    print(f"[OK] Exported diff ({len(res.stdout)} bytes, crlf={res.stdout.count(b'\\r\\n')}) -> {diff_out}")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", required=True, help="干净的 War3Launcher 根目录")
    ap.add_argument("--diff-out", default="", help="可选：导出 git diff 到指定路径")
    args = ap.parse_args()
    repo = Path(args.repo)
    split_lobby_list(repo)
    if args.diff_out:
        export_diff(repo, Path(args.diff_out))


if __name__ == "__main__":
    main()
