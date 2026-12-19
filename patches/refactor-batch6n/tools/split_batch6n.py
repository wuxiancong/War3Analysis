#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6n 可重放切分脚本：按函数签名锚点将 war3hook_overlay.cpp 拆分为 6 个文件并更新 CMakeLists.txt。

用法：
  python split_batch6n.py --repo <干净 War3Launcher 目录（core.autocrlf=true）> [--diff-out <输出 diff 路径>]

特点：
  - 不使用硬编码行号，全部按唯一锚点切分；任一锚点缺失或重复匹配即报错退出。
  - 切口处强制校验 DISABLED_DRAW 以外的 `#if` 深度为 0 且 `{}` / `()` 括号深度为 0。
  - 不新建头文件，不修改任何 `static` 或既有头文件；5 个新文件外层统一包 `#ifndef DISABLED_DRAW` / `#endif`。
  - 工作区文件严格写入 UTF-8（无 BOM）+ CRLF；在 core.autocrlf=true 的 git 仓库中 `git diff` 产出标准 LF 补丁，
    同时兼容 `git apply` 与 `git apply --cached`。
"""
from __future__ import annotations

import argparse
import subprocess
from pathlib import Path

OLD_RETAINED_TITLE = "// war3hook_overlay.cpp —— D3D/OGL 叠加层 UI（控件、面板、文本、纹理加载、资源扫描）"
NEW_RETAINED_TITLE = "// war3hook_overlay.cpp —— D3D/OGL 叠加层：初始化/状态保护/布局分派与 DISABLED_DRAW 空桩"

NEW_FILE_HEADERS = {
    "war3hook_overlay_ogl.cpp": [
        "// war3hook_overlay_ogl.cpp —— D3D/OGL 叠加层：OpenGL 模拟 D3D 渲染状态与资源管理",
        "// 由 war3hook_overlay.cpp 按子系统拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "#ifndef DISABLED_DRAW",
    ],
    "war3hook_overlay_draw.cpp": [
        "// war3hook_overlay_draw.cpp —— D3D/OGL 叠加层：圆角矩形与文本绘制/测量",
        "// 由 war3hook_overlay.cpp 按子系统拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "#ifndef DISABLED_DRAW",
    ],
    "war3hook_overlay_texture.cpp": [
        "// war3hook_overlay_texture.cpp —— D3D/OGL 叠加层：贴图加载/释放/GDI+ 与文字贴图",
        "// 由 war3hook_overlay.cpp 按子系统拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "#ifndef DISABLED_DRAW",
    ],
    "war3hook_overlay_export.cpp": [
        "// war3hook_overlay_export.cpp —— D3D/OGL 叠加层：贴图路径规范化与 PNG/BMP 异步导出",
        "// 由 war3hook_overlay.cpp 按子系统拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "#ifndef DISABLED_DRAW",
    ],
    "war3hook_overlay_scan.cpp": [
        "// war3hook_overlay_scan.cpp —— D3D/OGL 叠加层：GET_*_LIST 资源扫描线程（贴图/Geoset/材质/模型）",
        "// 由 war3hook_overlay.cpp 按子系统拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "#ifndef DISABLED_DRAW",
    ],
}

# 9 个切口锚点（将全文件切成 10 段）
ANCHOR_SPECS = [
    ("ogl", "war3hook_overlay_ogl.cpp", "bool oglHasContext()"),
    ("core_mid", "war3hook_overlay.cpp", "void logD3DError(int result)"),
    ("draw", "war3hook_overlay_draw.cpp", "void drawMultiLayerRoundedRect("),
    ("texture", "war3hook_overlay_texture.cpp", "bool isValidD3DAddress("),
    ("core_layout", "war3hook_overlay.cpp", "void initOverlayUILayout()"),
    ("scan_tex", "war3hook_overlay_scan.cpp", "#ifdef GET_TEXTURE_LIST"),
    ("export", "war3hook_overlay_export.cpp", "std::string normalizePath("),
    ("scan_rest", "war3hook_overlay_scan.cpp", "#ifdef GET_GEOSET_LIST"),
    ("stubs", "war3hook_overlay.cpp", "__ELSE_STARTUP_GDIPLUS__"),
]

NEW_CPP_FILES_SORTED = [
    "hooker/war3hook_overlay_draw.cpp",
    "hooker/war3hook_overlay_export.cpp",
    "hooker/war3hook_overlay_ogl.cpp",
    "hooker/war3hook_overlay_scan.cpp",
    "hooker/war3hook_overlay_texture.cpp",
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


def split_overlay(repo: Path) -> None:
    hooker = repo / "hooker"
    src_path = hooker / "war3hook_overlay.cpp"
    if not src_path.exists():
        raise SystemExit(f"[ERROR] Not found: {src_path}")
    raw = src_path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"[ERROR] Input has UTF-8 BOM: {src_path}")
    lines = raw.decode("utf-8").splitlines()

    if lines[0] != OLD_RETAINED_TITLE:
        raise SystemExit(f"[ERROR] Unexpected line 1: {lines[0]!r}")

    # 防撞名检查
    for nf in NEW_CPP_FILES_SORTED:
        if (repo / nf).exists():
            raise SystemExit(f"[ERROR] Target file already exists: {nf}")

    anchor_hits: dict[str, list[int]] = {pfx: [] for _, _, pfx in ANCHOR_SPECS}
    cut_states: dict[str, tuple[int, list[str], int, int]] = {}
    if_stack: list[str] = []
    brace_depth = 0
    paren_depth = 0
    in_block = False

    for idx, ln in enumerate(lines):
        for _, _, pfx in ANCHOR_SPECS:
            matched = False
            if pfx == "__ELSE_STARTUP_GDIPLUS__":
                if ln.strip() == "#else" and idx + 1 < len(lines) and lines[idx + 1].startswith("void startupGDIPlus() {"):
                    matched = True
            elif ln.startswith(pfx):
                matched = True
            if matched:
                anchor_hits[pfx].append(idx)
                cut_states[pfx] = (idx, list(if_stack), brace_depth, paren_depth)

        s = ln.strip()
        if s.startswith("#if"):
            if_stack.append(s)
        elif s.startswith("#elif"):
            if if_stack:
                if_stack[-1] = s
        elif s.startswith("#else"):
            if if_stack:
                if_stack[-1] = f"!({if_stack[-1]})"
        elif s.startswith("#endif"):
            if if_stack:
                if_stack.pop()

        code, in_block = strip_comments_and_strings(ln, in_block)
        brace_depth += code.count("{") - code.count("}")
        paren_depth += code.count("(") - code.count(")")

    positions: list[tuple[int, str, str]] = []
    for sname, fname, pfx in ANCHOR_SPECS:
        hits = anchor_hits[pfx]
        if len(hits) != 1:
            raise SystemExit(f"[ERROR] Anchor {pfx!r} expected 1 match, got {len(hits)}: {[h + 1 for h in hits]}")
        idx, st_stack, bdp, pdp = cut_states[pfx]
        if st_stack != ["#ifndef DISABLED_DRAW"] or bdp != 0 or pdp != 0:
            raise SystemExit(
                f"[ERROR] Cut point before {pfx!r} (L{idx+1}) invalid state: "
                f"if_stack={st_stack}, brace={bdp}, paren={pdp}"
            )
        positions.append((idx, sname, fname))

    for k in range(1, len(positions)):
        if positions[k][0] <= positions[k - 1][0]:
            raise SystemExit(f"[ERROR] Anchor order violated: {positions[k-1]} vs {positions[k]}")

    # 切分 10 段并组装 6 个文件
    buckets: dict[str, list[str]] = {
        "war3hook_overlay.cpp": [NEW_RETAINED_TITLE, *lines[1 : positions[0][0]]],
        **{fn: list(hdr) for fn, hdr in NEW_FILE_HEADERS.items()},
    }
    for idx, (st, sname, fname) in enumerate(positions):
        ed = positions[idx + 1][0] if idx + 1 < len(positions) else len(lines)
        buckets[fname].extend(lines[st:ed])

    for fname, out_lines in buckets.items():
        if fname != "war3hook_overlay.cpp":
            out_lines.append("#endif")
        write_crlf(hooker / fname, out_lines)

    # 更新 CMakeLists.txt（只改 War3Hook 目标块，登记在 hooker/war3hook_overlay.cpp 下面，按文件名排序）
    cm_path = repo / "CMakeLists.txt"
    cm_lines = cm_path.read_bytes().decode("utf-8").splitlines()
    if sum(1 for l in cm_lines if l.strip() == "hooker/war3hook_overlay.cpp") != 1:
        raise SystemExit("[ERROR] CMakeLists.txt anchor 'hooker/war3hook_overlay.cpp' not unique")
    existing = set(l.strip() for l in cm_lines)
    for nf in NEW_CPP_FILES_SORTED:
        if nf in existing:
            raise SystemExit(f"[ERROR] CMakeLists.txt already contains {nf}")

    new_cm = []
    for l in cm_lines:
        new_cm.append(l)
        if l.strip() == "hooker/war3hook_overlay.cpp":
            indent = l[: len(l) - len(l.lstrip())]
            for nf in NEW_CPP_FILES_SORTED:
                new_cm.append(f"{indent}{nf}")
    write_crlf(cm_path, new_cm)
    print(f"[OK] Split war3hook_overlay.cpp into 6 files in {repo}")


def export_diff(repo: Path, diff_out: Path) -> None:
    subprocess.run(
        ["git", "-C", str(repo), "add", "-N", *NEW_CPP_FILES_SORTED],
        check=True,
    )
    res = subprocess.run(
        ["git", "-C", str(repo), "diff", "--", "CMakeLists.txt", "hooker/war3hook_overlay.cpp", *NEW_CPP_FILES_SORTED],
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
    split_overlay(repo)
    if args.diff_out:
        export_diff(repo, Path(args.diff_out))


if __name__ == "__main__":
    main()
