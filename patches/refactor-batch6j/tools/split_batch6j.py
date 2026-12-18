#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6j 可重放切分脚本：按段首注释锚点将 war3hook_gfx.cpp 拆分为 3 个文件并更新 CMakeLists.txt。

用法：
  python split_batch6j.py --repo <干净 War3Launcher 目录（core.autocrlf=true）> [--diff-out <输出 diff 路径>]

特点：
  - 不使用硬编码行号，5 个无缝连续切片全部按唯一段首注释锚点定位；任一锚点缺失或重复匹配即报错退出。
  - 工作区文件严格写入 UTF-8（无 BOM）+ CRLF；在 core.autocrlf=true 的 git 仓库中 `git diff` 产出标准 LF 补丁，
    同时兼容 `git apply` 与 `git apply --cached`。
"""
from __future__ import annotations

import argparse
import subprocess
from pathlib import Path

# 5 个无缝衔接的连续切片：(切片名, 目标文件, 锚点前缀, 向前包含的装饰线行数)
SLICE_ANCHORS = [
    ("input_d3d_ogl_sprite", "war3hook_gfx.cpp", "// GameModifyInputKeyCodes_ Hook 实现", 1),
    ("map_size_limit", "war3hook_gfx_limits.cpp", "// 地图文件大小限制解除", 1),
    ("common_gx_device", "war3hook_gfx.cpp", "// GameCommonGxDeviceCreate Hook 实现", 1),
    ("fps_replay_limits", "war3hook_gfx_limits.cpp", "// GameFramePerSecUnLimit_1 Hook 实现", 1),
    ("cursor_ui_geoset_tex", "war3hook_gfx_draw.cpp", "// GameGetCursorPosWhenMove Hook 实现", 1),
]

FILE_HEADERS = {
    "war3hook_gfx.cpp": [
        "// war3hook_gfx.cpp —— 输入键码、D3D/OpenGL 场景、设备释放、精灵批处理与通用 GX 设备创建 Hook",
        "// 由 war3hook.cpp 按子系统拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_gfx_draw.cpp": [
        "// war3hook_gfx_draw.cpp —— 光标位置、UI 元素绘制、模型几何与 D3D 纹理 Hook",
        "// 由 war3hook_gfx.cpp 按钩子拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_gfx_limits.cpp": [
        "// war3hook_gfx_limits.cpp —— 地图文件大小、帧率上限与录像 8x 播放倍速限制解除 Hook",
        "// 由 war3hook_gfx.cpp 按钩子拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
}

NEW_CPP_FILES_SORTED = [
    "hooker/war3hook_gfx_draw.cpp",
    "hooker/war3hook_gfx_limits.cpp",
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


def split_gfx(repo: Path) -> None:
    hooker = repo / "hooker"
    gfx_path = hooker / "war3hook_gfx.cpp"
    if not gfx_path.exists():
        raise SystemExit(f"[ERROR] Not found: {gfx_path}")
    raw = gfx_path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"[ERROR] Input has UTF-8 BOM: {gfx_path}")
    lines = raw.decode("utf-8").splitlines()

    positions = []
    for sname, target, needle, back in SLICE_ANCHORS:
        pos = find_unique_anchor(lines, needle, back)
        positions.append((pos, sname, target))
    for k in range(1, len(positions)):
        if positions[k][0] <= positions[k - 1][0]:
            raise SystemExit(f"[ERROR] Anchor order violated: {positions[k-1]} vs {positions[k]}")

    buckets: dict[str, list[str]] = {fn: list(hdr) for fn, hdr in FILE_HEADERS.items()}
    for idx, (st, sname, target) in enumerate(positions):
        ed = positions[idx + 1][0] if idx + 1 < len(positions) else len(lines)
        buckets[target].extend(lines[st:ed])

    for fname, content_lines in buckets.items():
        write_crlf(hooker / fname, content_lines)

    cm_path = repo / "CMakeLists.txt"
    cm_lines = cm_path.read_bytes().decode("utf-8").splitlines()
    cm_hits = [i for i, l in enumerate(cm_lines) if l.strip() == "hooker/war3hook_gfx.cpp"]
    if len(cm_hits) != 1:
        raise SystemExit(f"[ERROR] CMakeLists.txt anchor 'hooker/war3hook_gfx.cpp' matches={len(cm_hits)}")
    existing = set(l.strip() for l in cm_lines)
    for nf in NEW_CPP_FILES_SORTED:
        if nf in existing:
            raise SystemExit(f"[ERROR] CMakeLists.txt already contains {nf}")

    new_cm = []
    for l in cm_lines:
        new_cm.append(l)
        if l.strip() == "hooker/war3hook_gfx.cpp":
            indent = l[: len(l) - len(l.lstrip())]
            for nf in NEW_CPP_FILES_SORTED:
                new_cm.append(f"{indent}{nf}")
    write_crlf(cm_path, new_cm)
    print(f"[OK] Split war3hook_gfx.cpp into 3 files and updated CMakeLists.txt in {repo}")


def export_diff(repo: Path, diff_out: Path) -> None:
    subprocess.run(
        ["git", "-C", str(repo), "add", "-N", *NEW_CPP_FILES_SORTED],
        check=True,
    )
    res = subprocess.run(
        ["git", "-C", str(repo), "diff", "--", "CMakeLists.txt", "hooker/war3hook_gfx.cpp", *NEW_CPP_FILES_SORTED],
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
    split_gfx(repo)
    if args.diff_out:
        export_diff(repo, Path(args.diff_out))


if __name__ == "__main__":
    main()
