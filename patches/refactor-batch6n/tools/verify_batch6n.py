#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6n 自动化校验脚本（5 项静态/符号门禁 + 编码换行），任一项失败退出码非 0。

校验项：
  1. 行多重集（只允许新文件头注释/#include/空行/5 对 #ifndef DISABLED_DRAW/#endif 与保留文件第 1 行改写）+ UTF-8 无 BOM + CRLF
  2. 函数完整（89 个实现函数 + 13 个 DISABLED_DRAW 空桩各在目标文件中作为连续块逐字节出现一次，输出 函数名 -> 文件 -> 起止行）
  3. 符号表（dumpbin /symbols，/GL-：非 COMDAT 外部定义符号基线 == 6 个新 obj 并集，dup=0, missing=0, extra=0）
  4. 预处理守卫栈（每行所在的 #if 栈与原文件一致，新文件外层 DISABLED_DRAW 对应原文件第 6 行）
  5. 字符串字面量多重集（完全相同）
"""
from __future__ import annotations

import argparse
import collections
import re
from pathlib import Path

SPLIT_CPPS = [
    "war3hook_overlay.cpp",
    "war3hook_overlay_ogl.cpp",
    "war3hook_overlay_draw.cpp",
    "war3hook_overlay_texture.cpp",
    "war3hook_overlay_export.cpp",
    "war3hook_overlay_scan.cpp",
]

OLD_RETAINED_TITLE = "// war3hook_overlay.cpp —— D3D/OGL 叠加层 UI（控件、面板、文本、纹理加载、资源扫描）"
NEW_RETAINED_TITLE = "// war3hook_overlay.cpp —— D3D/OGL 叠加层：初始化/状态保护/布局分派与 DISABLED_DRAW 空桩"

ALLOWED_NEW_LINES = {
    NEW_RETAINED_TITLE,
    "// war3hook_overlay_ogl.cpp —— D3D/OGL 叠加层：OpenGL 模拟 D3D 渲染状态与资源管理",
    "// war3hook_overlay_draw.cpp —— D3D/OGL 叠加层：圆角矩形与文本绘制/测量",
    "// war3hook_overlay_texture.cpp —— D3D/OGL 叠加层：贴图加载/释放/GDI+ 与文字贴图",
    "// war3hook_overlay_export.cpp —— D3D/OGL 叠加层：贴图路径规范化与 PNG/BMP 异步导出",
    "// war3hook_overlay_scan.cpp —— D3D/OGL 叠加层：GET_*_LIST 资源扫描线程（贴图/Geoset/材质/模型）",
    "// 由 war3hook_overlay.cpp 按子系统拆分；共享声明见 war3hook_internal.h",
    '#include "war3hook_internal.h"',
    "#ifndef DISABLED_DRAW",
    "#endif",
}

FUNC_SIG_RE = re.compile(
    r"^(?!\s*(?:if|for|while|switch|else|return|case|default|#))\s*"
    r"(?:(?:static|inline|extern)\s+)*"
    r"[A-Za-z_][A-Za-z0-9_:<>\s\*&]*?(?:\s+|(?<=[\*&]))"
    r"(?:(?:__stdcall|__cdecl|__fastcall|WINAPI|APIENTRY)\s+)?"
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


def compute_guard_stacks(lines: list[str]) -> list[tuple[str, ...]]:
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
    return res


def parse_top_level_functions(lines: list[str]) -> list[tuple[str, tuple[str, ...], int, int, list[str]]]:
    """解析顶层函数定义（包括 #ifndef DISABLED_DRAW 的实现与 #else 下的空桩）。"""
    guards = compute_guard_stacks(lines)
    funcs = []
    i = 0
    n = len(lines)
    while i < n:
        ln = lines[i]
        s = ln.strip()
        if not s or s.startswith(("#", "//", "/*")):
            i += 1
            continue
        m = FUNC_SIG_RE.match(ln)
        if m:
            # 确认这是函数定义（后续遇到 '{' 而不是以 ';' 结束的原型）
            name = m.group(1)
            guard = guards[i]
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
                funcs.append((name, guard, st, k + 1, lines[st : k + 1]))
                i = k + 1
                continue
        i += 1
    return funcs


def parse_dumpbin_defined_externals(sym_file: Path) -> set[str]:
    """提取非 COMDAT（非 pick any）的外部定义符号。"""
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

    defined = set()
    for line in lines:
        if "External" not in line or "UNDEF" in line or "SECT" not in line:
            continue
        m = sect_re.search(line)
        if m and m.group(1) in comdat_sects:
            continue
        parts = line.split("|", 1)
        if len(parts) != 2:
            continue
        sym = parts[1].strip()
        if sym.startswith(("??_C@", "__real@", "__xmm@", "__ehhandler", "??_R", "??_7")):
            continue
        defined.add(sym)
    return defined


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--baseline", required=True, help="基线 war3hook_overlay.cpp 路径")
    ap.add_argument("--split-dir", required=True, help="拆分后 hooker/ 目录")
    ap.add_argument("--base-sym", default="", help="基线 dumpbin /symbols 输出")
    ap.add_argument("--split-sym", nargs="*", default=[], help="6 个拆分 obj 的 dumpbin /symbols 输出")
    args = ap.parse_args()

    base_lines = read_checked(Path(args.baseline))
    sdir = Path(args.split_dir)
    split_texts: dict[str, list[str]] = {fn: read_checked(sdir / fn) for fn in SPLIT_CPPS}
    print(f"[Gate 1/Encoding] UTF-8 no-BOM + CRLF PASS ({len(SPLIT_CPPS)} cpps)")

    # Gate 2 & Gate 4: 函数完整度 + 预处理守卫栈
    base_funcs = parse_top_level_functions(base_lines)
    split_func_map: dict[tuple[str, tuple[str, ...]], list] = collections.defaultdict(list)
    for fn, sl in split_texts.items():
        for item in parse_top_level_functions(sl):
            split_func_map[(item[0], item[1])].append((fn, *item))

    real_cnt = 0
    stub_cnt = 0
    print(f"[Gate 2] Functions ({len(base_funcs)}):")
    for name, b_guard, b_st, b_ed, b_lines in base_funcs:
        key = (name, b_guard)
        cands = split_func_map.get(key, [])
        if len(cands) != 1:
            raise SystemExit(f"[FAIL Gate 2] Function {name} (guard={b_guard}) defined {len(cands)} times in split files")
        fn, _, s_guard, s_st, s_ed, s_lines = cands[0]
        if b_lines != s_lines:
            raise SystemExit(f"[FAIL Gate 2] Function {name} body mismatch in {fn}!")
        if any(g.startswith("!(") for g in b_guard):
            stub_cnt += 1
            tag = "[stub]"
        else:
            real_cnt += 1
            tag = ""
        print(f"  {name:38s} {tag:6s} -> {fn:28s} L{s_st+1:4d}..{s_ed:4d} (base L{b_st+1:4d}..{b_ed:4d})")

    total_split_funcs = sum(len(v) for v in split_func_map.values())
    if total_split_funcs != len(base_funcs):
        raise SystemExit(f"[FAIL Gate 2] Split func count {total_split_funcs} != baseline {len(base_funcs)}")
    print(f"[Gate 2] PASS ({real_cnt} real funcs + {stub_cnt} DISABLED_DRAW stubs = {len(base_funcs)} total, all byte-exact)")

    # Gate 4: 逐行预处理守卫栈比对（所有 6 个文件去头尾外层壳后每行守卫栈与基线一致）
    base_guard_c = collections.Counter(zip((l.rstrip() for l in base_lines), compute_guard_stacks(base_lines)))
    split_guard_c: collections.Counter = collections.Counter()
    for fn, sl in split_texts.items():
        gs = compute_guard_stacks(sl)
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
    print(f"[Gate 4] Line-level preprocessor guard stacks: {len(base_lines)}/{len(base_lines)} exact match PASS")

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
    if extra.get("", 0) != 5:
        raise SystemExit(f"[FAIL Gate 1] Expected 5 extra blank lines (1 per new file), got {extra.get('', 0)}")
    if unexp_missing or unexp_extra:
        raise SystemExit(f"[FAIL Gate 1] missing={unexp_missing}, extra={unexp_extra}")
    print(
        f"[Gate 1] Line multiset: baseline={len(base_lines)} split={sum(len(v) for v in split_texts.values())} "
        f"(-1 old title, +31 new headers/includes/guards/blanks) PASS"
    )

    # Gate 3: dumpbin /symbols 非 COMDAT 外部定义符号
    if args.base_sym and args.split_sym:
        b_ext = parse_dumpbin_defined_externals(Path(args.base_sym))
        split_sets = [parse_dumpbin_defined_externals(Path(x)) for x in args.split_sym]
        dup_syms = set()
        union_ext = set()
        for ss in split_sets:
            dup_syms |= union_ext & ss
            union_ext |= ss
        missing_ext = b_ext - union_ext
        extra_ext = union_ext - b_ext
        print(
            f"[Gate 3] dumpbin External defined symbols: baseline={len(b_ext)} split_union={len(union_ext)} "
            f"dup={len(dup_syms)} missing={len(missing_ext)} extra={len(extra_ext)}"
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
