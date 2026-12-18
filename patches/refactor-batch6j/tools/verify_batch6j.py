#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6j 门禁校验脚本：核验 war3hook_gfx.cpp 拆分等价性。

任一门禁不通过即以非 0 状态码退出：
  1. 行多重集：基线非空行（除保留文件第 1 行标题注释更新外）100% 保留；新增行仅限新文件头注释与 #include。
  2. 段完整：全部 16 个钩子段与 2 个跨段守卫块（DISABLED_DRAW / DISABLED_HOOK）在新文件中作为连续块逐字节出现。
  3. 符号表：如提供真实 COFF dumpbin /symbols 快照，比对外部符号集合（预期 0 缺失、0 增量）。
  4. 预处理守卫栈：每段在原文件与新文件里的 #if 栈完全一致。
  5. 字符串字面量多重集：跳过 #include 与注释，拆分前后 100% 一致。
  6. 编码与换行：全部涉及文件为 UTF-8（无 BOM）+ CRLF。
"""
from __future__ import annotations

import argparse
import collections
import re
from pathlib import Path

STR_LIT_RE = re.compile(r'(?:L|u8|u|U)?"(?:[^"\\]|\\.)*"')

SEG_PREFIXES = [
    ("GameModifyInputKeyCodes_", "// GameModifyInputKeyCodes_ Hook 实现"),
    ("GameBeforeD3DXDoEndScene", "// GameBeforeD3DXDoEndScene Hook 实现"),
    ("GameBeforeD3DXReSetScene", "// GameBeforeD3DXReSetScene Hook 实现"),
    ("GameBeforeD3DXReleaseRef", "// GameBeforeD3DXReleaseRef Hook 实现"),
    ("GameBeforeOGLXDoEndScene", "// GameBeforeOGLXDoEndScene Hook 实现"),
    ("GameBeforeOGLXReSetScene", "// GameBeforeOGLXReSetScene Hook 实现"),
    ("GameRenderSpriteBatching", "// GameRenderSpriteBatching Hook 实现"),
    ("地图文件大小限制解除", "// 地图文件大小限制解除"),
    ("GameCommonGxDeviceCreate", "// GameCommonGxDeviceCreate Hook 实现"),
    ("GameFramePerSecUnLimit_1", "// GameFramePerSecUnLimit_1 Hook 实现"),
    ("GameReplayPlaySpeedLimit", "// GameReplayPlaySpeedLimit Hook 实现"),
    ("GameGetCursorPosWhenMove", "// GameGetCursorPosWhenMove Hook 实现"),
    ("GameExecuteUIElementDraw", "// GameExecuteUIElementDraw Hook 实现"),
    ("GamePrepareGeosetObjects", "// GamePrepareGeosetObjects Hook 实现"),
    ("GameGetD3DXTextureHandle", "// GameGetD3DXTextureHandle Hook 实现"),
    ("D3D8__________SetTexture", "// D3D8__________SetTexture Hook 实现"),
]

SPLIT_FILES = [
    "war3hook_gfx.cpp",
    "war3hook_gfx_draw.cpp",
    "war3hook_gfx_limits.cpp",
]


def read_checked(path: Path) -> list[str]:
    raw = path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"[FAIL] UTF-8 BOM detected: {path}")
    lf = raw.count(b"\n")
    crlf = raw.count(b"\r\n")
    if lf != crlf:
        raise SystemExit(f"[FAIL] Non-CRLF in {path}: crlf={crlf}, lf={lf}")
    return raw.decode("utf-8").splitlines()


def extract_string_literals(lines: list[str]) -> collections.Counter:
    cleaned = []
    in_block = False
    for line in lines:
        if line.lstrip().startswith("#include"):
            continue
        i = 0
        n = len(line)
        buf = []
        while i < n:
            if in_block:
                end = line.find("*/", i)
                if end < 0:
                    i = n
                else:
                    in_block = False
                    i = end + 2
                continue
            if line.startswith("/*", i):
                in_block = True
                i += 2
                continue
            if line.startswith("//", i):
                break
            if line[i] in ('"', "'") or (line[i] == "L" and i + 1 < n and line[i + 1] == '"'):
                q_start = i + 1 if line[i] == "L" else i
                quote = line[q_start]
                j = q_start + 1
                while j < n:
                    if line[j] == "\\":
                        j += 2
                        continue
                    if line[j] == quote:
                        j += 1
                        break
                    j += 1
                buf.append(line[i:j])
                i = j
                continue
            buf.append(line[i])
            i += 1
        cleaned.append("".join(buf))
    c = collections.Counter()
    for ln in cleaned:
        for m in STR_LIT_RE.finditer(ln):
            c[m.group(0)] += 1
    return c


def parse_segments(lines: list[str]):
    found = []
    for name, prefix in SEG_PREFIXES:
        hits = [i for i, l in enumerate(lines) if l.startswith(prefix)]
        for h in hits:
            st = h - 1 if (h >= 1 and lines[h - 1].startswith("// ===")) else h
            found.append((st, name))
    found.sort(key=lambda x: x[0])
    out = []
    for idx, (st, name) in enumerate(found):
        ed = found[idx + 1][0] if idx + 1 < len(found) else len(lines)
        # 紧贴下一段首的顶层守卫行（#ifndef DISABLED_DRAW / #ifndef DISABLED_HOOK / #ifdef ENABLED_D3DX_HOOK）不归入上一段
        while ed > st and lines[ed - 1].strip() in ("", "#ifndef DISABLED_DRAW", "#ifndef DISABLED_HOOK", "#ifdef ENABLED_D3DX_HOOK"):
            if lines[ed - 1].strip() == "":
                ed -= 1
            else:
                ed -= 1
                break
        out.append((name, st, ed, lines[st:ed]))
    return out


def compute_segment_guard_stacks(lines: list[str]) -> dict[str, tuple[str, ...]]:
    stack: list[str] = []
    guards: dict[str, tuple[str, ...]] = {}
    for line in lines:
        s = line.strip()
        if s.startswith("#"):
            if re.match(r"^#\s*(if|ifdef|ifndef)\b", s):
                stack.append(re.sub(r"\s+", " ", s))
            elif re.match(r"^#\s*elif\b", s):
                if stack:
                    stack[-1] = re.sub(r"\s+", " ", s)
            elif re.match(r"^#\s*else\b", s):
                if stack:
                    stack[-1] = stack[-1] + " [ELSE]"
            elif re.match(r"^#\s*endif\b", s):
                if stack:
                    stack.pop()
        for name, prefix in SEG_PREFIXES:
            if line.startswith(prefix):
                guards[name] = tuple(stack)
    return guards


def parse_dumpbin_externals(sym_files: list[Path]) -> set[str]:
    exts = set()
    for sf in sym_files:
        text = sf.read_text(encoding="utf-8", errors="replace")
        for line in text.splitlines():
            if "External" not in line or "UNDEF" in line or "SECT" not in line:
                continue
            parts = line.split("|", 1)
            if len(parts) != 2:
                continue
            sym = parts[1].strip()
            if sym.startswith(("??_C@", "__real@", "__xmm@", "__ehhandler", "??_R", "??_7")):
                continue
            if "@std@@" in sym or "std::" in sym:
                continue
            exts.add(sym)
    return exts


def find_subseq(haystack: list[str], needle: list[str]) -> list[tuple[int, int]]:
    n = len(needle)
    hits = []
    for idx in range(0, len(haystack) - n + 1):
        if haystack[idx : idx + n] == needle:
            hits.append((idx + 1, idx + n))
    return hits


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--baseline", required=True, help="基线 war3hook_gfx.cpp 路径")
    ap.add_argument("--split-dir", required=True, help="拆分后 hooker/ 目录")
    ap.add_argument("--base-sym", nargs="*", default=[])
    ap.add_argument("--split-sym", nargs="*", default=[])
    args = ap.parse_args()

    base_lines = read_checked(Path(args.baseline))
    sdir = Path(args.split_dir)
    split_texts: dict[str, list[str]] = {}
    for fn in SPLIT_FILES:
        split_texts[fn] = read_checked(sdir / fn)
    print(f"[Gate 6] UTF-8 no-BOM + CRLF PASS ({len(SPLIT_FILES)} files)")

    # Gate 1: 行多重集
    allowed_removed = {
        "// war3hook_gfx.cpp —— 渲染相关 Hook：输入键码、D3D/OGL 场景、精灵批处理、帧率、录像倍速、光标、UI 元素绘制、纹理",
    }
    allowed_extra = {
        "// war3hook_gfx.cpp —— 输入键码、D3D/OpenGL 场景、设备释放、精灵批处理与通用 GX 设备创建 Hook",
        "// war3hook_gfx_draw.cpp —— 光标位置、UI 元素绘制、模型几何与 D3D 纹理 Hook",
        "// war3hook_gfx_limits.cpp —— 地图文件大小、帧率上限与录像 8x 播放倍速限制解除 Hook",
        "// 由 war3hook_gfx.cpp 按钩子拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
    }
    base_c = collections.Counter(l.rstrip() for l in base_lines if l.rstrip() != "")
    split_c = collections.Counter()
    for sl in split_texts.values():
        for l in sl:
            if l.rstrip() != "":
                split_c[l.rstrip()] += 1
    missing = base_c - split_c
    extra = split_c - base_c
    unexp_missing = {k: v for k, v in missing.items() if k not in allowed_removed}
    unexp_extra = {k: v for k, v in extra.items() if k not in allowed_extra}
    print(f"[Gate 1] Non-empty lines: baseline={sum(base_c.values())} split={sum(split_c.values())}")
    print(f"         Removed (expected): {dict(missing)}")
    print(f"         Extra (expected):   {sum(extra.values())} lines across {len(extra)} unique lines")
    if unexp_missing:
        raise SystemExit(f"[FAIL Gate 1] Unexpected missing lines: {unexp_missing}")
    if unexp_extra:
        raise SystemExit(f"[FAIL Gate 1] Unexpected extra lines: {unexp_extra}")
    print("[Gate 1] PASS")

    # Gate 2: 16 个钩子段 + 2 个跨段守卫块连续逐字节完整
    base_segs = parse_segments(base_lines)
    if len(base_segs) != 16:
        raise SystemExit(f"[FAIL Gate 2] Expected 16 baseline segments, got {len(base_segs)}")
    print(f"[Gate 2] Segments ({len(base_segs)}):")
    for seg_name, b_st, b_ed, seg_lines in base_segs:
        found = []
        for fn, sl in split_texts.items():
            for st1, ed1 in find_subseq(sl, seg_lines):
                found.append((fn, st1, ed1))
        if len(found) != 1:
            raise SystemExit(f"[FAIL Gate 2] Segment {seg_name} found {len(found)} times: {found}")
        fn, s_st, s_ed = found[0]
        print(f"  {seg_name:28s} -> {fn:24s} L{s_st:4d}..{s_ed:4d} (base L{b_st+1:4d}..{b_ed:4d})")

    # 显式检查两个跨段守卫整块
    dd_st = next(i for i, l in enumerate(base_lines) if l.strip() == "#ifndef DISABLED_DRAW")
    dd_ed = next(i for i in range(dd_st, len(base_lines)) if base_lines[i].startswith("// 地图文件大小限制解除")) - 1
    while dd_ed > dd_st and base_lines[dd_ed - 1].strip() != "#endif":
        dd_ed -= 1
    dd_hits = find_subseq(split_texts["war3hook_gfx.cpp"], base_lines[dd_st:dd_ed])
    if len(dd_hits) != 1:
        raise SystemExit(f"[FAIL Gate 2] #ifndef DISABLED_DRAW block mismatch in war3hook_gfx.cpp: {dd_hits}")
    print(f"  {'#ifndef DISABLED_DRAW (6 segs)':28s} -> {'war3hook_gfx.cpp':24s} L{dd_hits[0][0]:4d}..{dd_hits[0][1]:4d} (base L{dd_st+1:4d}..{dd_ed:4d})")

    dh_st = next(i for i, l in enumerate(base_lines) if l.strip() == "#ifndef DISABLED_HOOK")
    dh_ed = next(i for i in range(dh_st, len(base_lines)) if base_lines[i].startswith("// GameGetD3DXTextureHandle Hook 实现")) - 1
    while dh_ed > dh_st and base_lines[dh_ed - 1].strip() != "#endif":
        dh_ed -= 1
    dh_hits = find_subseq(split_texts["war3hook_gfx_draw.cpp"], base_lines[dh_st:dh_ed])
    if len(dh_hits) != 1:
        raise SystemExit(f"[FAIL Gate 2] #ifndef DISABLED_HOOK block mismatch in war3hook_gfx_draw.cpp: {dh_hits}")
    print(f"  {'#ifndef DISABLED_HOOK (2 segs)':28s} -> {'war3hook_gfx_draw.cpp':24s} L{dh_hits[0][0]:4d}..{dh_hits[0][1]:4d} (base L{dh_st+1:4d}..{dh_ed:4d})")
    print("[Gate 2] PASS")

    # Gate 4: 预处理守卫栈
    base_guards = compute_segment_guard_stacks(base_lines)
    split_guards = {}
    for sl in split_texts.values():
        split_guards.update(compute_segment_guard_stacks(sl))
    if base_guards != split_guards:
        raise SystemExit(f"[FAIL Gate 4] Guard stack mismatch:\n  base={base_guards}\n  split={split_guards}")
    print(f"[Gate 4] Preprocessor guard stacks: {len(base_guards)}/{len(split_guards)} exact match PASS")

    # Gate 3: COFF dumpbin /symbols 外部符号比对
    if args.base_sym and args.split_sym:
        b_ext = parse_dumpbin_externals([Path(x) for x in args.base_sym])
        s_ext = parse_dumpbin_externals([Path(x) for x in args.split_sym])
        missing_ext = b_ext - s_ext
        extra_ext = s_ext - b_ext
        print(f"[Gate 3] dumpbin External symbols: baseline={len(b_ext)} split={len(s_ext)} missing={len(missing_ext)} extra={len(extra_ext)}")
        if missing_ext or extra_ext:
            raise SystemExit(f"[FAIL Gate 3] missing={sorted(missing_ext)[:10]}, extra={sorted(extra_ext)[:10]}")
        print("[Gate 3] PASS")

    # Gate 5: 字符串字面量多重集
    base_str = extract_string_literals(base_lines)
    split_str = collections.Counter()
    for sl in split_texts.values():
        split_str += extract_string_literals(sl)
    if base_str != split_str:
        raise SystemExit(
            f"[FAIL Gate 5] String literals mismatch:\n"
            f"  missing={dict(base_str - split_str)}\n"
            f"  extra={dict(split_str - base_str)}"
        )
    print(f"[Gate 5] String literals: baseline={sum(base_str.values())} ({len(base_str)} unique) split={sum(split_str.values())} PASS")
    print("RESULT: PASS")


if __name__ == "__main__":
    main()
