#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6i 可重放切分脚本：按函数签名与段落标记锚点将 war3hook_engine.cpp 拆分为 5 个文件并更新 CMakeLists.txt。

用法：
  python split_batch6i.py --repo <干净 War3Launcher 目录（core.autocrlf=true）> [--diff-out <输出 diff 路径>]

特点：
  - 不使用硬编码行号，5 个连续大块全部按唯一锚点定位；任一锚点缺失或重复匹配即报错退出。
  - 工作区文件严格写入 UTF-8（无 BOM）+ CRLF；在 core.autocrlf=true 的 git 仓库中 `git diff` 产出标准 LF 补丁，
    同时兼容 `git apply` 与 `git apply --cached`。
"""
from __future__ import annotations

import argparse
import subprocess
from pathlib import Path

# 5 个连续子系统大块的锚点定义：(切片名, 目标文件, 锚点前缀, 向前包含的装饰线行数)
SLICE_ANCHORS = [
    ("core_iat", "war3hook_engine.cpp", "// Inline Hook 核心功能", 1),
    ("offsets", "war3hook_engine_offsets.cpp", "// Hook 地址查找功能", 1),
    ("offsettest", "war3hook_engine_offsettest.cpp", "#ifndef DISABLED_TEST", 0),
    ("battlenet", "war3hook_engine_battlenet.cpp", "void destroyMainMenuFrame()", 0),
    ("actions", "war3hook_engine_actions.cpp", "void chatSendInternal(", 0),
]

FILE_HEADERS = {
    "war3hook_engine.cpp": [
        "// war3hook_engine.cpp —— Inline Hook 核心与 IAT / 导入表 / 导出表查找",
        "// 由 war3hook.cpp 按子系统拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_engine_actions.cpp": [
        "// war3hook_engine_actions.cpp —— 聊天发送、命令动作入队、目标点击、选英雄与地图命令",
        "// 由 war3hook_engine.cpp 按子系统拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_engine_battlenet.cpp": [
        "// war3hook_engine_battlenet.cpp —— 主菜单销毁、战网界面事件分派与英雄图标贴图触发",
        "// 由 war3hook_engine.cpp 按子系统拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_engine_offsets.cpp": [
        "// war3hook_engine_offsets.cpp —— Hook 地址查找（版本偏移与特征码定位）",
        "// 由 war3hook_engine.cpp 按子系统拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_engine_offsettest.cpp": [
        "// war3hook_engine_offsettest.cpp —— 堆特征扫描与版本偏移自检（#ifndef DISABLED_TEST）",
        "// 由 war3hook_engine.cpp 按子系统拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
}

NEW_CPP_FILES_SORTED = [
    "hooker/war3hook_engine_actions.cpp",
    "hooker/war3hook_engine_battlenet.cpp",
    "hooker/war3hook_engine_offsets.cpp",
    "hooker/war3hook_engine_offsettest.cpp",
]


def find_unique_anchor(lines: list[str], needle: str, back_lines: int) -> int:
    hits = [i for i, l in enumerate(lines) if l.startswith(needle)]
    if len(hits) != 1:
        raise SystemExit(f"[ERROR] Anchor {needle!r} expected 1 match, got {len(hits)}: {[h + 1 for h in hits]}")
    idx = hits[0] - back_lines
    if idx < 0:
        raise SystemExit(f"[ERROR] Anchor {needle!r} back_lines={back_lines} out of range")
    if back_lines == 1 and not lines[idx].startswith("// ==="):
        raise SystemExit(f"[ERROR] Expected '// ===' banner above {needle!r} at L{idx + 1}, got {lines[idx]!r}")
    return idx


def write_crlf(path: Path, lines: list[str]) -> None:
    text = "\r\n".join(lines) + "\r\n"
    path.write_bytes(text.encode("utf-8"))


def split_engine(repo: Path) -> None:
    hooker = repo / "hooker"
    eng_path = hooker / "war3hook_engine.cpp"
    if not eng_path.exists():
        raise SystemExit(f"[ERROR] Not found: {eng_path}")
    raw = eng_path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"[ERROR] Input has UTF-8 BOM: {eng_path}")
    lines = raw.decode("utf-8").splitlines()

    positions = []
    for sname, target, needle, back in SLICE_ANCHORS:
        pos = find_unique_anchor(lines, needle, back)
        positions.append((pos, sname, target))
    for k in range(1, len(positions)):
        if positions[k][0] <= positions[k - 1][0]:
            raise SystemExit(f"[ERROR] Anchor order violated: {positions[k-1]} vs {positions[k]}")

    # 校验 offsettest 块尾是 #endif（允许紧随 1 空行）
    ot_st = positions[2][0]
    ot_ed = positions[3][0]
    ot_tail_nonempty = [l.strip() for l in lines[ot_st:ot_ed] if l.strip()]
    if not ot_tail_nonempty or ot_tail_nonempty[-1] != "#endif":
        raise SystemExit(f"[ERROR] Expected '#endif' at end of DISABLED_TEST block, got: {ot_tail_nonempty[-1:]}")

    for idx, (st, sname, target) in enumerate(positions):
        ed = positions[idx + 1][0] if idx + 1 < len(positions) else len(lines)
        out = list(FILE_HEADERS[target])
        out.extend(lines[st:ed])
        write_crlf(hooker / target, out)

    # 更新 CMakeLists.txt（锚点：hooker/war3hook_engine.cpp）
    cm_path = repo / "CMakeLists.txt"
    cm_lines = cm_path.read_bytes().decode("utf-8").splitlines()
    cm_hits = [i for i, l in enumerate(cm_lines) if l.strip() == "hooker/war3hook_engine.cpp"]
    if len(cm_hits) != 1:
        raise SystemExit(f"[ERROR] CMakeLists.txt anchor 'hooker/war3hook_engine.cpp' matches={len(cm_hits)}")
    existing = set(l.strip() for l in cm_lines)
    for nf in NEW_CPP_FILES_SORTED:
        if nf in existing:
            raise SystemExit(f"[ERROR] CMakeLists.txt already contains {nf}")

    new_cm = []
    for l in cm_lines:
        new_cm.append(l)
        if l.strip() == "hooker/war3hook_engine.cpp":
            indent = l[: len(l) - len(l.lstrip())]
            for nf in NEW_CPP_FILES_SORTED:
                new_cm.append(f"{indent}{nf}")
    write_crlf(cm_path, new_cm)
    print(f"[OK] Split war3hook_engine.cpp into 5 files and updated CMakeLists.txt in {repo}")


def export_diff(repo: Path, diff_out: Path) -> None:
    subprocess.run(
        ["git", "-C", str(repo), "add", "-N", *NEW_CPP_FILES_SORTED],
        check=True,
    )
    res = subprocess.run(
        ["git", "-C", str(repo), "diff", "--", "CMakeLists.txt", "hooker/war3hook_engine.cpp", *NEW_CPP_FILES_SORTED],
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
    split_engine(repo)
    if args.diff_out:
        export_diff(repo, Path(args.diff_out))


if __name__ == "__main__":
    main()
