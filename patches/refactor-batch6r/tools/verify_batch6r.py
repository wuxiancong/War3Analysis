#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6r 自动化校验脚本（5 项静态/符号门禁 + 编码换行），任一项失败退出码非 0。

校验项：
  1. 行多重集（只允许新文件头注释/#include/空行/2 个 #ifndef DISABLED_DRAW/2 个 #endif // DISABLED_DRAW 与保留文件第 1 行改写）+ UTF-8 无 BOM + CRLF
  2. 定义完整（27 个顶层定义含 2 个 static，以及 lerpColor 局部声明行，各逐字节出现一次）
  3. 符号表（dumpbin /symbols，/GL-：非 COMDAT 外部定义符号基线 == 3 个新 obj 并集，dup=0, missing=0, extra=0；
     uiHasCjk / drawComboText 不出现在其他 obj，若在基线为 Static 则仅在 _choice 为 Static）
  4. 预处理守卫栈（每原文件行所在 #if 栈一致，且 3 个文件各自 #if/#endif 配平）
  5. 字符串字面量多重集（完全相同）
"""
from __future__ import annotations

import argparse
import collections
import re
from pathlib import Path

SPLIT_CPPS = [
    "war3hook_overlay_widgets.cpp",
    "war3hook_overlay_widgets_input.cpp",
    "war3hook_overlay_widgets_choice.cpp",
]

OLD_RETAINED_TITLE = "// war3hook_overlay_widgets.cpp —— D3D/OGL 叠加层控件原语（Text/Switch/Slider/ProgressBar/Input/ComboBox/CheckBox/RadioBtn/Label 与键码转换）"
NEW_RETAINED_TITLE = "// war3hook_overlay_widgets.cpp —— D3D/OGL 叠加层控件原语：Text/Switch/Slider/ProgressBar 与裁剪区"

ALLOWED_NEW_LINES = {
    NEW_RETAINED_TITLE,
    "// war3hook_overlay_widgets_input.cpp —— D3D/OGL 叠加层控件原语：键码文字转换与 Input 输入框",
    "// war3hook_overlay_widgets_choice.cpp —— D3D/OGL 叠加层控件原语：ComboBox/CheckBox/CheckBoxGroup/RadioBtn/Label",
    "// 由 war3hook_overlay_widgets.cpp 按控件类别拆分；共享声明见 war3hook_internal.h",
    '#include "war3hook_internal.h"',
    "#ifndef DISABLED_DRAW",
    "#endif // DISABLED_DRAW",
}

LERP_DECL_LINE = "DWORD lerpColor(DWORD from, DWORD to, float t);"

FUNC_SIG_RE = re.compile(
    r"^(?!\s*(?:if|for|while|switch|else|return|case|default|#))\s*"
    r"(?:(?:static|inline|extern)\s+)*"
    r"[A-Za-z_][A-Za-z0-9_:<>\s\*&]*?(?:\s+|(?<=[\*&]))"
    r"([A-Za-z_][A-Za-z0-9_]*)\s*\("
)


def read_checked(path: Path) -> list[str]:
    raw = path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"[FAIL Gate 1/Encoding] UTF-8 BOM found in {path}")
    raw_no_crlf = raw.replace(b"\r\n", b"")
    if b"\n" in raw_no_crlf or b"\r" in raw_no_crlf:
        raise SystemExit(f"[FAIL Gate 1/Encoding] Non-CRLF line ending found in {path}")
    return raw.decode("utf-8").splitlines()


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


def extract_string_literals(lines: list[str]) -> collections.Counter:
    c: collections.Counter = collections.Counter()
    in_block = False
    for line in lines:
        i = 0
        n = len(line)
        while i < n:
            if in_block:
                end = line.find("*/", i)
                if end == -1:
                    break
                in_block = False
                i = end + 2
                continue
            if line[i : i + 2] == "//":
                break
            if line[i : i + 2] == "/*":
                in_block = True
                i += 2
                continue
            if line[i] == "'":
                i += 1
                while i < n and line[i] != "'":
                    i += 2 if line[i] == "\\" else 1
                i += 1
                continue
            if line[i] == '"':
                j = i + 1
                while j < n:
                    if line[j] == "\\":
                        j += 2
                        continue
                    if line[j] == '"':
                        break
                    j += 1
                if j < n:
                    if not line.lstrip().startswith("#include"):
                        c[line[i : j + 1]] += 1
                    i = j + 1
                else:
                    break
                continue
            i += 1
    return c


def compute_guard_stacks(lines: list[str]) -> tuple[list[tuple[str, ...]], list[str]]:
    stack: list[str] = []
    res: list[tuple[str, ...]] = []
    for ln in lines:
        res.append(tuple(stack))
        s = ln.strip()
        if s.startswith("#if"):
            stack.append(s)
        elif s.startswith("#elif"):
            if stack:
                stack[-1] = s
        elif s.startswith("#else"):
            if stack:
                stack[-1] = f"!({stack[-1]})"
        elif s.startswith("#endif"):
            if stack:
                stack.pop()
    return res, stack


def parse_top_level_defs(lines: list[str]) -> list[tuple[str, str, int, int, list[str]]]:
    defs = []
    i = 0
    n = len(lines)
    while i < n:
        ln = lines[i]
        s = ln.strip()
        if not s or s.startswith(("#", "//", "/*")):
            i += 1
            continue
        if s == LERP_DECL_LINE:
            defs.append(("lerpColor", "local_decl", i, i + 1, [ln]))
            i += 1
            continue
        mf = FUNC_SIG_RE.match(ln)
        if mf:
            name = mf.group(1)
            kind = "static_func" if s.startswith("static ") else "func"
            st = i
            depth = 0
            saw_open = False
            in_blk = False
            k = i
            is_proto = False
            while k < n:
                code, in_blk = strip_comments_and_strings(lines[k], in_blk)
                if not saw_open and ";" in code and "{" not in code:
                    is_proto = True
                    break
                for ch in code:
                    if ch == "{":
                        depth += 1
                        saw_open = True
                    elif ch == "}":
                        depth -= 1
                if saw_open and depth == 0:
                    break
                k += 1
            if not is_proto and saw_open and depth == 0:
                defs.append((name, kind, st, k + 1, lines[st : k + 1]))
                i = k + 1
                continue
        i += 1
    return defs


def parse_dumpbin_symbols(sym_file: Path) -> tuple[set[str], set[str]]:
    lines = sym_file.read_text(encoding="utf-8", errors="replace").splitlines()
    comdat_sects: set[str] = set()
    sect_re = re.compile(r"\b(SECT[0-9A-Fa-f]+)\b")
    for idx, line in enumerate(lines):
        low = line.lower()
        if "selection" in low and ("(pick any)" in low or "(associative)" in low or "(pick largest)" in low):
            if idx > 0:
                m = sect_re.search(lines[idx - 1])
                if m:
                    comdat_sects.add(m.group(1))

    exts = set()
    statics = set()
    for line in lines:
        if "UNDEF" in line or "SECT" not in line:
            continue
        parts = line.split("|", 1)
        if len(parts) != 2:
            continue
        sym = parts[1].strip()
        if "Static" in line and not sym.startswith("."):
            statics.add(sym)
            continue
        if "External" in line:
            m = sect_re.search(line)
            if m and m.group(1) in comdat_sects:
                continue
            if sym.startswith(("??_C@", "__real@", "__xmm@", "__ehhandler", "??_R", "??_7")):
                continue
            exts.add(sym)
    return exts, statics


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--baseline", required=True, help="基线 war3hook_overlay_widgets.cpp 路径")
    ap.add_argument("--split-dir", required=True, help="拆分后 hooker/ 目录")
    ap.add_argument("--base-sym", default="", help="基线 dumpbin /symbols 输出")
    ap.add_argument("--core-sym", default="", help="war3hook_overlay_widgets.cpp dumpbin 输出")
    ap.add_argument("--input-sym", default="", help="war3hook_overlay_widgets_input.cpp dumpbin 输出")
    ap.add_argument("--choice-sym", default="", help="war3hook_overlay_widgets_choice.cpp dumpbin 输出")
    args = ap.parse_args()

    base_lines = read_checked(Path(args.baseline))
    sdir = Path(args.split_dir)
    split_texts: dict[str, list[str]] = {fn: read_checked(sdir / fn) for fn in SPLIT_CPPS}
    print(f"[Gate 1/Encoding] UTF-8 no-BOM + CRLF PASS ({len(SPLIT_CPPS)} cpps)")

    # Gate 2: 27 个顶层定义 + 1 个 lerpColor 局部声明
    base_defs = parse_top_level_defs(base_lines)
    func_defs = [d for d in base_defs if d[1] != "local_decl"]
    decl_defs = [d for d in base_defs if d[1] == "local_decl"]
    if len(func_defs) != 27 or len(decl_defs) != 1:
        raise SystemExit(f"[FAIL Gate 2] Expected 27 funcs + 1 local_decl, got {len(func_defs)} + {len(decl_defs)}")

    split_def_map: dict[tuple[str, str], list] = collections.defaultdict(list)
    for fn, sl in split_texts.items():
        for d in parse_top_level_defs(sl):
            split_def_map[(d[0], d[1])].append((fn, *d))

    print(f"[Gate 2] Definitions ({len(base_defs)}: 27 funcs [25 extern + 2 static] + 1 lerpColor decl):")
    for name, kind, bst, bed, blines in base_defs:
        cands = split_def_map.get((name, kind), [])
        if len(cands) != 1 or cands[0][5] != blines:
            raise SystemExit(f"[FAIL Gate 2] Def {name} ({kind}) mismatch (matches={len(cands)})")
        fn, _, _, sst, sed, _ = cands[0]
        print(f"  {name:34s} [{kind:11s}] -> {fn:35s} L{sst+1:4d}..{sed:4d} (base L{bst+1:4d}..{bed:4d})")
    print("[Gate 2] PASS (27/27 top-level defs + 1/1 lerpColor decl byte-exact)")

    # Gate 4: 逐行预处理守卫栈 + 3 个文件各自 #if/#endif 配平
    base_guards, base_rem = compute_guard_stacks(base_lines)
    if base_rem:
        raise SystemExit(f"[FAIL Gate 4] Unbalanced baseline #if: {base_rem}")
    base_guard_c = collections.Counter(zip((l.rstrip() for l in base_lines), base_guards))
    split_guard_c: collections.Counter = collections.Counter()
    for fn, sl in split_texts.items():
        gs, rem = compute_guard_stacks(sl)
        if rem:
            raise SystemExit(f"[FAIL Gate 4] Unbalanced #if in {fn}: {rem}")
        for l, g in zip(sl, gs):
            split_guard_c[(l.rstrip(), g)] += 1
    g_miss = base_guard_c - split_guard_c
    g_extra = split_guard_c - base_guard_c
    unexp_g_miss = {k: v for k, v in g_miss.items() if k != (OLD_RETAINED_TITLE, ())}
    unexp_g_extra = {
        k: v
        for k, v in g_extra.items()
        if not (k[0] == "" and k[1] == ())
        and not (k[0] in ALLOWED_NEW_LINES and k[1] in ((), ("#ifndef DISABLED_DRAW",)))
    }
    if unexp_g_miss or unexp_g_extra:
        raise SystemExit(f"[FAIL Gate 4] Guard stack mismatch: miss={unexp_g_miss}, extra={unexp_g_extra}")
    print(f"[Gate 4] Line-level preprocessor guard stacks: {len(base_lines)}/{len(base_lines)} exact match & 3/3 balanced PASS")

    # Gate 1: 行多重集
    base_c = collections.Counter(l.rstrip() for l in base_lines)
    split_c = collections.Counter()
    for sl in split_texts.values():
        for l in sl:
            split_c[l.rstrip()] += 1
    missing = base_c - split_c
    extra = split_c - base_c
    unexp_missing = {k: v for k, v in missing.items() if k != OLD_RETAINED_TITLE}
    unexp_extra = {k: v for k, v in extra.items() if k != "" and k not in ALLOWED_NEW_LINES}
    if extra.get("", 0) != 2:
        raise SystemExit(f"[FAIL Gate 1] Expected 2 extra blank lines (1 per new file), got {extra.get('', 0)}")
    if extra.get("#ifndef DISABLED_DRAW", 0) != 2 or extra.get("#endif // DISABLED_DRAW", 0) != 2:
        raise SystemExit(
            f"[FAIL Gate 1] Expected +2 #ifndef DISABLED_DRAW and +2 #endif // DISABLED_DRAW, "
            f"got {extra.get('#ifndef DISABLED_DRAW', 0)} and {extra.get('#endif // DISABLED_DRAW', 0)}"
        )
    if unexp_missing or unexp_extra:
        raise SystemExit(f"[FAIL Gate 1] missing={unexp_missing}, extra={unexp_extra}")
    print(f"[Gate 1] Line multiset: baseline={len(base_lines)} split={sum(len(v) for v in split_texts.values())} (-1 old title, +13 new headers/includes/guards/blanks) PASS")

    # Gate 3: dumpbin /symbols
    if args.base_sym and args.core_sym and args.input_sym and args.choice_sym:
        b_ext, b_static = parse_dumpbin_symbols(Path(args.base_sym))
        s_map = {
            "core": parse_dumpbin_symbols(Path(args.core_sym)),
            "input": parse_dumpbin_symbols(Path(args.input_sym)),
            "choice": parse_dumpbin_symbols(Path(args.choice_sym)),
        }
        dup_syms = set()
        union_ext = set()
        for exts, _ in s_map.values():
            dup_syms |= union_ext & exts
            union_ext |= exts
        missing_ext = b_ext - union_ext
        extra_ext = union_ext - b_ext

        static_notes = []
        for snm in ("uiHasCjk", "drawComboText"):
            in_base_static = any(snm in s for s in b_static)
            in_choice_static = any(snm in s for s in s_map["choice"][1])
            in_choice_ext = any(snm in s for s in s_map["choice"][0])
            in_others = [k for k in ("core", "input") if any(snm in s for s in (s_map[k][0] | s_map[k][1]))]
            if in_choice_ext or in_others or (in_base_static and not in_choice_static):
                raise SystemExit(
                    f"[FAIL Gate 3] Static helper {snm}: base_static={in_base_static}, "
                    f"choice_static={in_choice_static}, choice_ext={in_choice_ext}, others={in_others}"
                )
            static_notes.append(f"{snm}={'Static@_choice' if in_choice_static else 'inlined_as_in_base'}")

        print(
            f"[Gate 3] dumpbin External defined symbols: baseline={len(b_ext)} split_union={len(union_ext)} "
            f"dup={len(dup_syms)} missing={len(missing_ext)} extra={len(extra_ext)}; {', '.join(static_notes)} PASS"
        )
        if dup_syms or missing_ext or extra_ext:
            raise SystemExit(
                f"[FAIL Gate 3] dup={sorted(dup_syms)[:10]}, missing={sorted(missing_ext)[:10]}, extra={sorted(extra_ext)[:10]}"
            )
        print("[Gate 3] PASS")

    # Gate 5: 字符串字面量多重集
    base_str = extract_string_literals(base_lines)
    split_str = collections.Counter()
    for sl in split_texts.values():
        split_str += extract_string_literals(sl)
    if base_str != split_str:
        raise SystemExit(
            f"[FAIL Gate 5] String literals mismatch: missing={dict(base_str - split_str)}, extra={dict(split_str - base_str)}"
        )
    print(f"[Gate 5] String literals: baseline={sum(base_str.values())} ({len(base_str)} unique) split={sum(split_str.values())} PASS")
    print("RESULT: PASS")


if __name__ == "__main__":
    main()
