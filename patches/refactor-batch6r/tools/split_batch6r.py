#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6r 可重放切分脚本：按函数签名锚点将 war3hook_overlay_widgets.cpp 拆分为 3 个文件并更新 CMakeLists.txt。

用法：
  python split_batch6r.py --repo <干净 War3Launcher 目录（core.autocrlf=true）> [--diff-out <输出 diff 路径>]

特点：
  - 不使用硬编码行号，全部按唯一锚点切分：
    1) `std::wstring vkCodeToKeyText(WPARAM wParam)` 之前；
    2) `ComboColors getComboPreset(ColorStyle style)` 之前。
  - 切口处强制校验括号深度为 0 且 `#if` 栈恰好为 `['#ifndef DISABLED_DRAW']`，否则报错退出。
  - 三个文件全部保持 `#ifndef DISABLED_DRAW` … `#endif // DISABLED_DRAW` 守卫（与原文件逐字节一致）。
  - 不新建头文件，不修改任何 `static` 或既有头文件。
  - 工作区文件严格写入 UTF-8（无 BOM）+ CRLF；在 core.autocrlf=true 的 git 仓库中 `git diff` 产出标准 LF 补丁，
    同时兼容 `git apply` 与 `git apply --cached`。
"""
from __future__ import annotations

import argparse
import subprocess
from pathlib import Path

OLD_RETAINED_TITLE = "// war3hook_overlay_widgets.cpp —— D3D/OGL 叠加层控件原语（Text/Switch/Slider/ProgressBar/Input/ComboBox/CheckBox/RadioBtn/Label 与键码转换）"
NEW_RETAINED_TITLE = "// war3hook_overlay_widgets.cpp —— D3D/OGL 叠加层控件原语：Text/Switch/Slider/ProgressBar 与裁剪区"

NEW_FILE_HEADERS = {
    "war3hook_overlay_widgets_input.cpp": [
        "// war3hook_overlay_widgets_input.cpp —— D3D/OGL 叠加层控件原语：键码文字转换与 Input 输入框",
        "// 由 war3hook_overlay_widgets.cpp 按控件类别拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "#ifndef DISABLED_DRAW",
    ],
    "war3hook_overlay_widgets_choice.cpp": [
        "// war3hook_overlay_widgets_choice.cpp —— D3D/OGL 叠加层控件原语：ComboBox/CheckBox/CheckBoxGroup/RadioBtn/Label",
        "// 由 war3hook_overlay_widgets.cpp 按控件类别拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "#ifndef DISABLED_DRAW",
    ],
}

ANCHOR_INPUT = "std::wstring vkCodeToKeyText(WPARAM wParam)"
ANCHOR_CHOICE = "ComboColors getComboPreset(ColorStyle style)"
ENDIF_LINE = "#endif // DISABLED_DRAW"

NEW_CPP_FILES_SORTED = [
    "hooker/war3hook_overlay_widgets_choice.cpp",
    "hooker/war3hook_overlay_widgets_input.cpp",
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


def split_widgets(repo: Path) -> None:
    hooker = repo / "hooker"
    src_path = hooker / "war3hook_overlay_widgets.cpp"
    if not src_path.exists():
        raise SystemExit(f"[ERROR] Not found: {src_path}")
    raw = src_path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"[ERROR] Input has UTF-8 BOM: {src_path}")
    lines = raw.decode("utf-8").splitlines()

    if lines[0] != OLD_RETAINED_TITLE:
        raise SystemExit(f"[ERROR] Unexpected line 1: {lines[0]!r}")
    if lines[-1] != ENDIF_LINE:
        raise SystemExit(f"[ERROR] Expected EOF {ENDIF_LINE!r}, got {lines[-1]!r}")

    for nf in NEW_CPP_FILES_SORTED:
        if (repo / nf).exists():
            raise SystemExit(f"[ERROR] Target file already exists: {nf}")

    # 计算每行开始前的 #if 栈与括号深度
    line_states: list[tuple[list[str], int, int]] = []
    if_stack: list[str] = []
    brace_depth = 0
    paren_depth = 0
    in_block = False
    for ln in lines:
        line_states.append((list(if_stack), brace_depth, paren_depth))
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

    input_hits = [i for i, l in enumerate(lines) if l.startswith(ANCHOR_INPUT)]
    if len(input_hits) != 1:
        raise SystemExit(f"[ERROR] Anchor {ANCHOR_INPUT!r} expected 1 match, got {len(input_hits)}: {[h + 1 for h in input_hits]}")
    cut_input = input_hits[0]

    choice_hits = [i for i, l in enumerate(lines) if l.startswith(ANCHOR_CHOICE)]
    if len(choice_hits) != 1:
        raise SystemExit(f"[ERROR] Anchor {ANCHOR_CHOICE!r} expected 1 match, got {len(choice_hits)}: {[h + 1 for h in choice_hits]}")
    cut_choice = choice_hits[0]

    if not (0 < cut_input < cut_choice < len(lines)):
        raise SystemExit(f"[ERROR] Anchor order violated: cut_input={cut_input+1}, cut_choice={cut_choice+1}")

    for label, cut_idx in (("input", cut_input), ("choice", cut_choice)):
        st_stack, bdp, pdp = line_states[cut_idx]
        if st_stack != ["#ifndef DISABLED_DRAW"] or bdp != 0 or pdp != 0:
            raise SystemExit(
                f"[ERROR] Cut point {label!r} (L{cut_idx+1}) invalid state: "
                f"if_stack={st_stack}, brace={bdp}, paren={pdp}"
            )

    # 写出 3 个文件（全部闭合 #endif // DISABLED_DRAW，末尾无空行）
    write_crlf(hooker / "war3hook_overlay_widgets.cpp", [NEW_RETAINED_TITLE, *lines[1:cut_input], ENDIF_LINE])
    write_crlf(
        hooker / "war3hook_overlay_widgets_input.cpp",
        [*NEW_FILE_HEADERS["war3hook_overlay_widgets_input.cpp"], *lines[cut_input:cut_choice], ENDIF_LINE],
    )
    write_crlf(
        hooker / "war3hook_overlay_widgets_choice.cpp",
        [*NEW_FILE_HEADERS["war3hook_overlay_widgets_choice.cpp"], *lines[cut_choice:]],
    )

    # 更新 CMakeLists.txt（只改 War3Hook 目标块，登记在 hooker/war3hook_overlay_widgets.cpp 下，按文件名排序）
    cm_path = repo / "CMakeLists.txt"
    cm_lines = cm_path.read_bytes().decode("utf-8").splitlines()
    if sum(1 for l in cm_lines if l.strip() == "hooker/war3hook_overlay_widgets.cpp") != 1:
        raise SystemExit("[ERROR] CMakeLists.txt anchor 'hooker/war3hook_overlay_widgets.cpp' not unique")
    existing = set(l.strip() for l in cm_lines)
    for nf in NEW_CPP_FILES_SORTED:
        if nf in existing:
            raise SystemExit(f"[ERROR] CMakeLists.txt already contains {nf}")

    new_cm = []
    for l in cm_lines:
        new_cm.append(l)
        if l.strip() == "hooker/war3hook_overlay_widgets.cpp":
            indent = l[: len(l) - len(l.lstrip())]
            for nf in NEW_CPP_FILES_SORTED:
                new_cm.append(f"{indent}{nf}")
    write_crlf(cm_path, new_cm)
    print(f"[OK] Split war3hook_overlay_widgets.cpp into 3 files in {repo}")


def export_diff(repo: Path, diff_out: Path) -> None:
    subprocess.run(
        ["git", "-C", str(repo), "add", "-N", *NEW_CPP_FILES_SORTED],
        check=True,
    )
    res = subprocess.run(
        ["git", "-C", str(repo), "diff", "--", "CMakeLists.txt", "hooker/war3hook_overlay_widgets.cpp", *NEW_CPP_FILES_SORTED],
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
    split_widgets(repo)
    if args.diff_out:
        export_diff(repo, Path(args.diff_out))


if __name__ == "__main__":
    main()
