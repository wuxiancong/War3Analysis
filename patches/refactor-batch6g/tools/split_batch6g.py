#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6g 可重放切分脚本：按函数名/注释锚点将 war3hook_process.cpp 拆分为 6 个文件并更新 CMakeLists.txt。

用法：
  python split_batch6g.py --repo <干净 War3Launcher 目录> [--diff-out <输出 diff 路径>]

特点：
  - 不使用硬编码行号，全部按唯一锚点定位；任一锚点缺失或重复匹配即报错退出（exit != 0）。
  - 严格保持 UTF-8（无 BOM）+ CRLF。
  - 若提供 --diff-out，要求 --repo 为 git 仓库（或干净 worktree），直接写出与 `git apply` 兼容的补丁。
"""
from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

# 12 个无缝衔接的锚点定义：(切片名, 目标文件名, 锚点匹配文本, 向前包含的装饰线行数)
SLICE_ANCHORS = [
    ("mem_ix86_proc", "war3hook_process.cpp", "// 内存管理功能", 1),
    ("hero_icon_lookup", "war3hook_process_hero.cpp", "int findHeroIndexByPath(", 0),
    ("room_listbox", "war3hook_process_room.cpp", "void *getListBoxNodeByIndex(", 0),
    ("util_string", "war3hook_process_util.cpp", "std::wstring utf8ToWide(", 0),
    ("hero_native_team", "war3hook_process_hero.cpp", "bool popNativeFuncCall()", 0),
    ("util_memory", "war3hook_process_util.cpp", "void safeCopyString(", 0),
    ("cmd_basic", "war3hook_process_commands.cpp", "int handleUnhostCommand(", 0),
    ("hero_pick", "war3hook_process_hero.cpp", "// 选人放行判定。", 0),
    ("cmd_buy_move_shop", "war3hook_process_commands.cpp", "// 物品商店购买（-buy|/buy", 1),
    ("hero_mode_sync", "war3hook_process_hero.cpp", "void recordXlBanFromSync(", 0),
    ("room_host_cmd", "war3hook_process_room.cpp", "bool isTargetMapCommand(", 0),
    ("version_window", "war3hook_process_version.cpp", "// 魔兽争霸有关", 1),
]

FILE_HEADERS = {
    "war3hook_process.cpp": [
        "// war3hook_process.cpp —— 内存管理、Ix86ver1、进程与模块管理",
        "// 由 war3hook.cpp 按子系统拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_process_commands.cpp": [
        "// war3hook_process_commands.cpp —— 聊天命令（/host /unhost /latency /minimap、-buy、-move、-shop 等）",
        "// 由 war3hook_process.cpp 按主题拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_process_hero.cpp": [
        "// war3hook_process_hero.cpp —— Native 调用栈、英雄/队伍/NM/CM 判定、选人命令与游戏模式同步",
        "// 由 war3hook_process.cpp 按主题拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_process_room.cpp": [
        "// war3hook_process_room.cpp —— 房间状态、列表框查找、地图命令与主机命令解析",
        "// 由 war3hook_process.cpp 按主题拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_process_util.cpp": [
        "// war3hook_process_util.cpp —— 字符串编码转换、安全读写与内存探测工具",
        "// 由 war3hook_process.cpp 按主题拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_process_version.cpp": [
        "// war3hook_process_version.cpp —— 魔兽争霸版本检测、窗口句柄与主菜单层级工具",
        "// 由 war3hook_process.cpp 按主题拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
}

NEW_CPP_FILES_SORTED = [
    "hooker/war3hook_process_commands.cpp",
    "hooker/war3hook_process_hero.cpp",
    "hooker/war3hook_process_room.cpp",
    "hooker/war3hook_process_util.cpp",
    "hooker/war3hook_process_version.cpp",
]


def find_unique_anchor(lines: list[str], needle: str, back_lines: int) -> int:
    hits = [i for i, line in enumerate(lines) if line.startswith(needle)]
    if len(hits) != 1:
        raise SystemExit(
            f"[ERROR] Anchor {needle!r} expected exactly 1 match, found {len(hits)}: {[h + 1 for h in hits]}"
        )
    idx = hits[0] - back_lines
    if idx < 0:
        raise SystemExit(f"[ERROR] Anchor {needle!r} back_lines={back_lines} out of range")
    if back_lines == 1 and not lines[idx].startswith("// ==="):
        raise SystemExit(f"[ERROR] Expected banner line '// ===' above anchor {needle!r} at L{idx + 1}, got: {lines[idx]!r}")
    return idx


def write_crlf(path: Path, lines: list[str]) -> None:
    text = "\r\n".join(lines) + "\r\n"
    path.write_bytes(text.encode("utf-8"))


def split_process(repo: Path) -> None:
    hooker = repo / "hooker"
    proc_path = hooker / "war3hook_process.cpp"
    if not proc_path.exists():
        raise SystemExit(f"[ERROR] Not found: {proc_path}")
    raw = proc_path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"[ERROR] Input has UTF-8 BOM: {proc_path}")
    lines = raw.decode("utf-8").splitlines()

    # 定位全部 12 个锚点并检查严格递增
    positions = []
    for sname, target, needle, back in SLICE_ANCHORS:
        pos = find_unique_anchor(lines, needle, back)
        positions.append((pos, sname, target))
    for k in range(1, len(positions)):
        if positions[k][0] <= positions[k - 1][0]:
            raise SystemExit(
                f"[ERROR] Anchor order violated: {positions[k-1]} vs {positions[k]}"
            )

    # 按目标文件聚合切片（保持各自原相对顺序）
    buckets: dict[str, list[str]] = {fn: list(hdr) for fn, hdr in FILE_HEADERS.items()}
    for idx, (st, sname, target) in enumerate(positions):
        ed = positions[idx + 1][0] if idx + 1 < len(positions) else len(lines)
        buckets[target].extend(lines[st:ed])

    # 写出全部 6 个文件
    for fname, content_lines in buckets.items():
        write_crlf(hooker / fname, content_lines)

    # 更新 CMakeLists.txt（锚点：hooker/war3hook_process.cpp）
    cm_path = repo / "CMakeLists.txt"
    cm_lines = cm_path.read_bytes().decode("utf-8").splitlines()
    cm_hits = [i for i, l in enumerate(cm_lines) if l.strip() == "hooker/war3hook_process.cpp"]
    if len(cm_hits) != 1:
        raise SystemExit(f"[ERROR] CMakeLists.txt anchor 'hooker/war3hook_process.cpp' matches={len(cm_hits)}")
    # 检查是否已经登记过
    existing = set(l.strip() for l in cm_lines)
    for nf in NEW_CPP_FILES_SORTED:
        if nf in existing:
            raise SystemExit(f"[ERROR] CMakeLists.txt already contains {nf}")

    new_cm = []
    for l in cm_lines:
        new_cm.append(l)
        if l.strip() == "hooker/war3hook_process.cpp":
            indent = l[: len(l) - len(l.lstrip())]
            for nf in NEW_CPP_FILES_SORTED:
                new_cm.append(f"{indent}{nf}")
    write_crlf(cm_path, new_cm)
    print(f"[OK] Split war3hook_process.cpp into 6 files and updated CMakeLists.txt in {repo}")


def export_diff(repo: Path, diff_out: Path) -> None:
    subprocess.run(
        ["git", "-C", str(repo), "add", "-N", *NEW_CPP_FILES_SORTED],
        check=True,
    )
    res = subprocess.run(
        ["git", "-C", str(repo), "diff", "--", "CMakeLists.txt", "hooker/war3hook_process.cpp", *NEW_CPP_FILES_SORTED],
        check=True,
        capture_output=True,
    )
    diff_out.parent.mkdir(parents=True, exist_ok=True)
    diff_out.write_bytes(res.stdout)
    print(f"[OK] Exported diff ({len(res.stdout)} bytes) -> {diff_out}")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", required=True, help="干净的 War3Launcher 根目录")
    ap.add_argument("--diff-out", default="", help="可选：导出 git diff 到指定路径")
    args = ap.parse_args()
    repo = Path(args.repo)
    split_process(repo)
    if args.diff_out:
        export_diff(repo, Path(args.diff_out))


if __name__ == "__main__":
    main()
