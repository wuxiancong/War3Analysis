#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6o 可重放切分脚本：按横幅锚点将 war3hook_ui_bnet.cpp 拆分为 4 个文件并更新 CMakeLists.txt。

用法：
  python split_batch6o.py --repo <干净 War3Launcher 目录（core.autocrlf=true）> [--diff-out <输出 diff 路径>]

特点：
  - 不使用硬编码行号，全部按唯一横幅中间行锚点切分（切口落在横幅首行 `// ====` 之前）；
    任一锚点缺失或重复匹配即报错退出，切口处 `#if` / `{}` / `()` 深度不为 0 即报错退出。
  - 不新建头文件，不修改任何 `static` 或既有头文件。
  - 工作区文件严格写入 UTF-8（无 BOM）+ CRLF；在 core.autocrlf=true 的 git 仓库中 `git diff` 产出标准 LF 补丁，
    同时兼容 `git apply` 与 `git apply --cached`。
"""
from __future__ import annotations

import argparse
import subprocess
from pathlib import Path

OLD_RETAINED_TITLE = "// war3hook_ui_bnet.cpp —— 战网主界面、聊天/加入/登录/连接与房间 vtable Hook"
NEW_RETAINED_TITLE = "// war3hook_ui_bnet.cpp —— 战网界面 Hook：主界面/聊天/加入界面隐藏与背景钩子"

# 3 个横幅中间行锚点（切口落在其前一行 `// ====` 之前）
CUT_BANNERS = [
    ("login", "war3hook_ui_bnet_login.cpp", "// GameBnetLoginUIInitFocus Hook 实现"),
    ("chat", "war3hook_ui_bnet_chat.cpp", "// GameBattleNetMainVtable_ Hook 实现"),
    ("room", "war3hook_ui_bnet_room.cpp", "// GameBattleNetJoinVtable_ Hook 实现"),
]

NEW_FILE_HEADERS = {
    "war3hook_ui_bnet_login.cpp": [
        "// war3hook_ui_bnet_login.cpp —— 战网界面 Hook：登录焦点与连接对话框虚表",
        "// 由 war3hook_ui_bnet.cpp 按界面拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_ui_bnet_chat.cpp": [
        "// war3hook_ui_bnet_chat.cpp —— 战网界面 Hook：战网主界面与聊天虚表（Vtable1/Vtable2）",
        "// 由 war3hook_ui_bnet.cpp 按界面拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_ui_bnet_room.cpp": [
        "// war3hook_ui_bnet_room.cpp —— 战网界面 Hook：自定义游戏加入与房间虚表",
        "// 由 war3hook_ui_bnet.cpp 按界面拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
}

NEW_CPP_FILES_SORTED = [
    "hooker/war3hook_ui_bnet_chat.cpp",
    "hooker/war3hook_ui_bnet_login.cpp",
    "hooker/war3hook_ui_bnet_room.cpp",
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


def split_ui_bnet(repo: Path) -> None:
    hooker = repo / "hooker"
    src_path = hooker / "war3hook_ui_bnet.cpp"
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

    # 计算每行开始前的 #if / {} / () 深度，并查找 3 个唯一横幅切口（横幅首行 `// ====` 的位置）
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

    positions: list[tuple[int, str, str]] = []
    for sname, fname, mid_banner in CUT_BANNERS:
        hits = [
            i - 1
            for i in range(1, len(lines) - 1)
            if lines[i] == mid_banner and lines[i - 1].startswith("// ====") and lines[i + 1].startswith("// ====")
        ]
        if len(hits) != 1:
            raise SystemExit(f"[ERROR] Banner {mid_banner!r} expected 1 match, got {len(hits)}: {[h + 1 for h in hits]}")
        cut_idx = hits[0]
        idp, bdp, pdp = line_states[cut_idx]
        if idp != 0 or bdp != 0 or pdp != 0:
            raise SystemExit(
                f"[ERROR] Cut point before {mid_banner!r} (L{cut_idx+1}) not at top-level: "
                f"if_depth={idp}, brace={bdp}, paren={pdp}"
            )
        positions.append((cut_idx, sname, fname))

    for k in range(1, len(positions)):
        if positions[k][0] <= positions[k - 1][0]:
            raise SystemExit(f"[ERROR] Anchor order violated: {positions[k-1]} vs {positions[k]}")

    # 写出保留文件与 3 个新文件
    write_crlf(hooker / "war3hook_ui_bnet.cpp", [NEW_RETAINED_TITLE, *lines[1 : positions[0][0]]])
    for idx, (st, sname, fname) in enumerate(positions):
        ed = positions[idx + 1][0] if idx + 1 < len(positions) else len(lines)
        write_crlf(hooker / fname, [*NEW_FILE_HEADERS[fname], *lines[st:ed]])

    # 更新 CMakeLists.txt（只改 War3Hook 目标块，登记在 hooker/war3hook_ui_bnet.cpp 下，按文件名排序）
    cm_path = repo / "CMakeLists.txt"
    cm_lines = cm_path.read_bytes().decode("utf-8").splitlines()
    if sum(1 for l in cm_lines if l.strip() == "hooker/war3hook_ui_bnet.cpp") != 1:
        raise SystemExit("[ERROR] CMakeLists.txt anchor 'hooker/war3hook_ui_bnet.cpp' not unique")
    existing = set(l.strip() for l in cm_lines)
    for nf in NEW_CPP_FILES_SORTED:
        if nf in existing:
            raise SystemExit(f"[ERROR] CMakeLists.txt already contains {nf}")

    new_cm = []
    for l in cm_lines:
        new_cm.append(l)
        if l.strip() == "hooker/war3hook_ui_bnet.cpp":
            indent = l[: len(l) - len(l.lstrip())]
            for nf in NEW_CPP_FILES_SORTED:
                new_cm.append(f"{indent}{nf}")
    write_crlf(cm_path, new_cm)
    print(f"[OK] Split war3hook_ui_bnet.cpp into 4 files in {repo}")


def export_diff(repo: Path, diff_out: Path) -> None:
    subprocess.run(
        ["git", "-C", str(repo), "add", "-N", *NEW_CPP_FILES_SORTED],
        check=True,
    )
    res = subprocess.run(
        ["git", "-C", str(repo), "diff", "--", "CMakeLists.txt", "hooker/war3hook_ui_bnet.cpp", *NEW_CPP_FILES_SORTED],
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
    split_ui_bnet(repo)
    if args.diff_out:
        export_diff(repo, Path(args.diff_out))


if __name__ == "__main__":
    main()
