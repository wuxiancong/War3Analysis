#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6l 可重放切分脚本：按函数名锚点将 war3hook_proto_w3gs.cpp 拆分为 3 个文件 + war3hook_internal_w3gs.h，并更新 CMakeLists.txt。

用法：
  python split_batch6l.py --repo <干净 War3Launcher 目录（core.autocrlf=true）> [--diff-out <输出 diff 路径>]

特点：
  - 不使用硬编码行号，全部按唯一函数名锚点切分；任一锚点缺失或重复匹配即报错退出。
  - `hooker/war3hook_internal_w3gs.h` 中的 51 条声明由函数定义行自动生成（去掉 `static `，末尾加 `;`），不手写。
  - 工作区文件严格写入 UTF-8（无 BOM）+ CRLF；在 core.autocrlf=true 的 git 仓库中 `git diff` 产出标准 LF 补丁，
    同时兼容 `git apply` 与 `git apply --cached`。
"""
from __future__ import annotations

import argparse
import subprocess
from pathlib import Path

# 4 个无缝连续锚点：(切片名, 目标文件, 锚点前缀)
ANCHORS = [
    ("core", "war3hook_proto_w3gs.cpp", "static void logW3GS_0x01_W3GS_PING_FROM_HOST("),
    ("game", "war3hook_proto_w3gs_game.cpp", "static void logW3GS_0x0C_W3GS_INCOMING_ACTION("),
    ("net", "war3hook_proto_w3gs_net.cpp", "static void logW3GS_0x2F_W3GS_SEARCHGAME("),
    ("dispatcher", "war3hook_proto_w3gs.cpp", "std::string logW3GSPacketDetails("),
]

FILE_HEADERS = {
    "war3hook_proto_w3gs.cpp": [
        "// war3hook_proto_w3gs.cpp —— W3GS (0xF7) 0x01..0x0B（房间 Ping/加入/槽位/玩家信息/倒计时）日志解析与分派器",
        "// 由 war3hook_proto.cpp::logW3GSPacketDetails 拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        '#include "war3hook_internal_w3gs.h"',
        "",
        "#ifdef ENABLED_LOG",
        "",
    ],
    "war3hook_proto_w3gs_game.cpp": [
        "// war3hook_proto_w3gs_game.cpp —— W3GS (0xF7) 0x0C..0x2E（游戏内动作/聊天/卡顿/踢人/加载/开始/心跳/掉线请求）日志解析",
        "// 由 war3hook_proto_w3gs.cpp 按包号拆分；共享声明见 war3hook_internal_w3gs.h",
        '#include "war3hook_internal.h"',
        '#include "war3hook_internal_w3gs.h"',
        "",
        "#ifdef ENABLED_LOG",
        "",
    ],
    "war3hook_proto_w3gs_net.cpp": [
        "// war3hook_proto_w3gs_net.cpp —— W3GS (0xF7) 0x2F..0x48（局域网搜索/建房/刷新/P2P/地图校验下载/INCOMING_ACTION2）日志解析",
        "// 由 war3hook_proto_w3gs.cpp 按包号拆分；共享声明见 war3hook_internal_w3gs.h",
        '#include "war3hook_internal.h"',
        '#include "war3hook_internal_w3gs.h"',
        "",
        "#ifdef ENABLED_LOG",
        "",
    ],
}

MOVED_GROUP_ORDER = [
    ("war3hook_proto_w3gs_game.cpp", "0x0C..0x2E — war3hook_proto_w3gs_game.cpp"),
    ("war3hook_proto_w3gs_net.cpp", "0x2F..0x48 — war3hook_proto_w3gs_net.cpp"),
]

NEW_HEADER = "hooker/war3hook_internal_w3gs.h"
NEW_CPP_FILES_SORTED = [
    "hooker/war3hook_proto_w3gs_game.cpp",
    "hooker/war3hook_proto_w3gs_net.cpp",
]


def find_unique_anchor(lines: list[str], prefix: str) -> int:
    hits = [i for i, l in enumerate(lines) if l.startswith(prefix)]
    if len(hits) != 1:
        raise SystemExit(f"[ERROR] Anchor {prefix!r} expected 1 match, got {len(hits)}: {[h + 1 for h in hits]}")
    return hits[0]


def write_crlf(path: Path, lines: list[str]) -> None:
    text = "\r\n".join(lines) + "\r\n"
    path.write_bytes(text.encode("utf-8"))


def split_w3gs(repo: Path) -> None:
    hooker = repo / "hooker"
    w3gs_path = hooker / "war3hook_proto_w3gs.cpp"
    if not w3gs_path.exists():
        raise SystemExit(f"[ERROR] Not found: {w3gs_path}")
    raw = w3gs_path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"[ERROR] Input has UTF-8 BOM: {w3gs_path}")
    lines = raw.decode("utf-8").splitlines()

    if lines[-1].strip() != "#endif":
        raise SystemExit(f"[ERROR] Expected '#endif' at EOF, got: {lines[-1]!r}")
    body_end = len(lines) - 1  # 去掉末尾的 #endif，由各文件统一补 #endif

    positions = []
    for sname, target, prefix in ANCHORS:
        pos = find_unique_anchor(lines, prefix)
        positions.append((pos, sname, target))
    for k in range(1, len(positions)):
        if positions[k][0] <= positions[k - 1][0]:
            raise SystemExit(f"[ERROR] Anchor order violated: {positions[k-1]} vs {positions[k]}")

    buckets: dict[str, list[str]] = {fn: list(hdr) for fn, hdr in FILE_HEADERS.items()}
    decls_by_file: dict[str, list[str]] = {fn: [] for fn, _ in MOVED_GROUP_ORDER}

    for idx, (st, sname, target) in enumerate(positions):
        ed = positions[idx + 1][0] if idx + 1 < len(positions) else body_end
        chunk = list(lines[st:ed])
        if target != "war3hook_proto_w3gs.cpp":
            transformed = []
            for ln in chunk:
                if ln.startswith("static void logW3GS_"):
                    no_static = ln[len("static ") :]
                    transformed.append(no_static)
                    decl = no_static.rstrip()
                    if decl.endswith("{"):
                        decl = decl[:-1].rstrip()
                    decls_by_file[target].append(decl + ";")
                else:
                    transformed.append(ln)
            buckets[target].extend(transformed)
        else:
            buckets[target].extend(chunk)

    for fname, out_lines in buckets.items():
        while out_lines and out_lines[-1] == "":
            out_lines.pop()
        out_lines.append("#endif")
        write_crlf(hooker / fname, out_lines)

    hdr_lines = [
        "#pragma once",
        "// war3hook_internal_w3gs.h —— W3GS (0xF7) 跨文件日志解析函数声明（由 split_batch6l.py 自动生成）",
        "// 由 war3hook_proto_w3gs.cpp 按包号拆分；仅供 war3hook_proto_w3gs*.cpp 使用",
        '#include "war3hook_internal.h"',
        "",
        "#ifdef ENABLED_LOG",
    ]
    total_decls = 0
    for fn, group_title in MOVED_GROUP_ORDER:
        hdr_lines.append("")
        hdr_lines.append(f"// {group_title} ({len(decls_by_file[fn])} 个)")
        hdr_lines.extend(decls_by_file[fn])
        total_decls += len(decls_by_file[fn])
    hdr_lines.append("")
    hdr_lines.append("#endif")
    write_crlf(hooker / "war3hook_internal_w3gs.h", hdr_lines)

    # 更新 CMakeLists.txt（照 6k 登记 war3hook_internal_bncs.h 的方式，只改 War3Hook 目标块）
    cm_path = repo / "CMakeLists.txt"
    cm_lines = cm_path.read_bytes().decode("utf-8").splitlines()
    if sum(1 for l in cm_lines if l.strip() == "hooker/war3hook_internal_bncs.h") != 1:
        raise SystemExit("[ERROR] CMakeLists.txt anchor 'hooker/war3hook_internal_bncs.h' not unique")
    if sum(1 for l in cm_lines if l.strip() == "hooker/war3hook_proto_w3gs.cpp") != 1:
        raise SystemExit("[ERROR] CMakeLists.txt anchor 'hooker/war3hook_proto_w3gs.cpp' not unique")
    existing = set(l.strip() for l in cm_lines)
    for nf in [NEW_HEADER, *NEW_CPP_FILES_SORTED]:
        if nf in existing:
            raise SystemExit(f"[ERROR] CMakeLists.txt already contains {nf}")

    new_cm = []
    for l in cm_lines:
        new_cm.append(l)
        if l.strip() == "hooker/war3hook_internal_bncs.h":
            indent = l[: len(l) - len(l.lstrip())]
            new_cm.append(f"{indent}{NEW_HEADER}")
        elif l.strip() == "hooker/war3hook_proto_w3gs.cpp":
            indent = l[: len(l) - len(l.lstrip())]
            for nf in NEW_CPP_FILES_SORTED:
                new_cm.append(f"{indent}{nf}")
    write_crlf(cm_path, new_cm)
    print(f"[OK] Split war3hook_proto_w3gs.cpp into 3 files + {NEW_HEADER} ({total_decls} decls) in {repo}")


def export_diff(repo: Path, diff_out: Path) -> None:
    subprocess.run(
        ["git", "-C", str(repo), "add", "-N", NEW_HEADER, *NEW_CPP_FILES_SORTED],
        check=True,
    )
    res = subprocess.run(
        ["git", "-C", str(repo), "diff", "--", "CMakeLists.txt", NEW_HEADER, "hooker/war3hook_proto_w3gs.cpp", *NEW_CPP_FILES_SORTED],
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
    split_w3gs(repo)
    if args.diff_out:
        export_diff(repo, Path(args.diff_out))


if __name__ == "__main__":
    main()
