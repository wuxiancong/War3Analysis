#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6m 可重放切分脚本：按锚点将 war3hook_offsets.cpp 拆分为 5 个文件并更新 CMakeLists.txt。

用法：
  python split_batch6m.py --repo <干净 War3Launcher 目录（core.autocrlf=true）> [--diff-out <输出 diff 路径>]

特点：
  - 不使用硬编码行号，全部按唯一锚点切分；任一锚点缺失或重复匹配即报错退出。
  - 切口处校验 `#if` 深度与 `{}` / `()` 括号深度均为 0，否则报错退出。
  - 不新建头文件，不修改任何 `static` / `const` / `extern` / 表内容。
  - 工作区文件严格写入 UTF-8（无 BOM）+ CRLF；在 core.autocrlf=true 的 git 仓库中 `git diff` 产出标准 LF 补丁，
    同时兼容 `git apply` 与 `git apply --cached`。
"""
from __future__ import annotations

import argparse
import re
import subprocess
from pathlib import Path

CUT_ANCHORS = [
    ("ui", "war3hook_offsets_ui.cpp", "// 版本偏移映射"),
    ("game", "war3hook_offsets_game.cpp", "const VersionOffsetTable g_offsetsForGameGetFirstVisibleIndex"),
    ("net", "war3hook_offsets_net.cpp", "const VersionOffsetTable g_offsetsForGameMapFileSizeUnLimit_1"),
    ("dump", "war3hook_offsets_dump.cpp", "#ifdef ENABLE_TEST_HOOKS"),
]

OLD_RETAINED_TITLE = "// war3hook_offsets.cpp —— 各版本偏移表 / 特征码 / 原始函数指针 / 原始字节"
NEW_RETAINED_TITLE = "// war3hook_offsets.cpp —— 运行时偏移与状态变量 / 原始函数指针 / Hook 字节码与 Trampoline"

NEW_FILE_HEADERS = {
    "war3hook_offsets_ui.cpp": [
        "// war3hook_offsets_ui.cpp —— 各版本偏移表 / 特征码：主菜单 / 战网大厅 / 登录 / 聊天 / 镜头 / 自定义游戏列表",
        "// 由 war3hook_offsets.cpp 按子系统拆分；共享声明见 war3hook_internal_offsets.h",
        '#include "war3hook_internal.h"',
        "",
    ],
    "war3hook_offsets_game.cpp": [
        "// war3hook_offsets_game.cpp —— 各版本偏移表 / 特征码：房间与局内事件 / JASS / 提示 / 单位与小地图 / 渲染钩子",
        "// 由 war3hook_offsets.cpp 按子系统拆分；共享声明见 war3hook_internal_offsets.h",
        '#include "war3hook_internal.h"',
        "",
    ],
    "war3hook_offsets_net.cpp": [
        "// war3hook_offsets_net.cpp —— 各版本偏移表 / 特征码：地图与帧率限制 / 网络路由与建房 / Ws2_32 / 许可服务器白名单",
        "// 由 war3hook_offsets.cpp 按子系统拆分；共享声明见 war3hook_internal_offsets.h",
        '#include "war3hook_internal.h"',
        "",
    ],
    "war3hook_offsets_dump.cpp": [
        "// war3hook_offsets_dump.cpp —— 测试用偏移表导出（ENABLE_TEST_HOOKS）",
        "// 由 war3hook_offsets.cpp 按子系统拆分；共享声明见 war3hook_internal_offsets.h",
        '#include "war3hook_internal.h"',
        "",
    ],
}

NEW_CPP_FILES_SORTED = [
    "hooker/war3hook_offsets_dump.cpp",
    "hooker/war3hook_offsets_game.cpp",
    "hooker/war3hook_offsets_net.cpp",
    "hooker/war3hook_offsets_ui.cpp",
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


def split_offsets(repo: Path) -> None:
    hooker = repo / "hooker"
    src_path = hooker / "war3hook_offsets.cpp"
    if not src_path.exists():
        raise SystemExit(f"[ERROR] Not found: {src_path}")
    raw = src_path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"[ERROR] Input has UTF-8 BOM: {src_path}")
    lines = raw.decode("utf-8").splitlines()

    if lines[0] != OLD_RETAINED_TITLE:
        raise SystemExit(f"[ERROR] Unexpected line 1: {lines[0]!r}")

    # 查找唯一锚点并检查每处切口的 #if 深度与括号深度
    anchor_hits: dict[str, list[int]] = {pfx: [] for _, _, pfx in CUT_ANCHORS}
    if_depth = 0
    brace_depth = 0
    paren_depth = 0
    in_block = False
    cut_states: dict[str, tuple[int, int, int, int]] = {}

    for idx, ln in enumerate(lines):
        for _, _, pfx in CUT_ANCHORS:
            if ln.startswith(pfx):
                anchor_hits[pfx].append(idx)
                cut_states[pfx] = (idx, if_depth, brace_depth, paren_depth)
        s = ln.strip()
        if s.startswith("#if"):
            if_depth += 1
        elif s.startswith("#endif"):
            if_depth -= 1
        code, in_block = strip_comments_and_strings(ln, in_block)
        brace_depth += code.count("{") - code.count("}")
        paren_depth += code.count("(") - code.count(")")

    positions: list[tuple[int, str, str]] = []
    for sname, fname, pfx in CUT_ANCHORS:
        hits = anchor_hits[pfx]
        if len(hits) != 1:
            raise SystemExit(f"[ERROR] Anchor {pfx!r} expected 1 match, got {len(hits)}: {[h + 1 for h in hits]}")
        idx, idp, bdp, pdp = cut_states[pfx]
        if idp != 0 or bdp != 0 or pdp != 0:
            raise SystemExit(
                f"[ERROR] Cut point before {pfx!r} (L{idx+1}) not at top-level: "
                f"if_depth={idp}, brace={bdp}, paren={pdp}"
            )
        positions.append((idx, sname, fname))

    for k in range(1, len(positions)):
        if positions[k][0] <= positions[k - 1][0]:
            raise SystemExit(f"[ERROR] Anchor order violated: {positions[k-1]} vs {positions[k]}")

    # 写出保留文件（L1..cut0，仅改写第 1 行说明注释）
    retained_lines = [NEW_RETAINED_TITLE, *lines[1 : positions[0][0]]]
    write_crlf(hooker / "war3hook_offsets.cpp", retained_lines)

    # 写出 4 个新文件
    for idx, (st, sname, fname) in enumerate(positions):
        ed = positions[idx + 1][0] if idx + 1 < len(positions) else len(lines)
        out_lines = [*NEW_FILE_HEADERS[fname], *lines[st:ed]]
        write_crlf(hooker / fname, out_lines)

    # 更新 CMakeLists.txt（只改 War3Hook 目标块，在 hooker/war3hook_offsets.cpp 下按文件名排序登记）
    cm_path = repo / "CMakeLists.txt"
    cm_lines = cm_path.read_bytes().decode("utf-8").splitlines()
    if sum(1 for l in cm_lines if l.strip() == "hooker/war3hook_offsets.cpp") != 1:
        raise SystemExit("[ERROR] CMakeLists.txt anchor 'hooker/war3hook_offsets.cpp' not unique")
    existing = set(l.strip() for l in cm_lines)
    for nf in NEW_CPP_FILES_SORTED:
        if nf in existing:
            raise SystemExit(f"[ERROR] CMakeLists.txt already contains {nf}")

    new_cm = []
    for l in cm_lines:
        new_cm.append(l)
        if l.strip() == "hooker/war3hook_offsets.cpp":
            indent = l[: len(l) - len(l.lstrip())]
            for nf in NEW_CPP_FILES_SORTED:
                new_cm.append(f"{indent}{nf}")
    write_crlf(cm_path, new_cm)
    print(f"[OK] Split war3hook_offsets.cpp into 5 files in {repo}")


def export_diff(repo: Path, diff_out: Path) -> None:
    subprocess.run(
        ["git", "-C", str(repo), "add", "-N", *NEW_CPP_FILES_SORTED],
        check=True,
    )
    res = subprocess.run(
        ["git", "-C", str(repo), "diff", "--", "CMakeLists.txt", "hooker/war3hook_offsets.cpp", *NEW_CPP_FILES_SORTED],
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
    split_offsets(repo)
    if args.diff_out:
        export_diff(repo, Path(args.diff_out))


if __name__ == "__main__":
    main()
