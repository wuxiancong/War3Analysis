#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6q 自动化校验脚本（5 项静态/符号门禁 + 编码换行），任一项失败退出码非 0。

校验项：
  1. 行多重集（只允许新文件头注释/#include/空行与保留文件第 1 行改写）+ UTF-8 无 BOM + CRLF
  2. 段与定义完整（8 段横幅 + 全部顶层定义，含 naked jumpWhenCall* 的 MSVC 与 GNUC 两个分支）
  3. 符号表（dumpbin /symbols，/GL-：非 COMDAT 外部定义符号基线 == 3 个新 obj 并集，dup=0, missing=0, extra=0）
  4. 预处理守卫栈（每行所在的 #if 栈与原文件一致，Select / GetSockname 仍在 DISABLED_HOOK 之下）
  5. 字符串字面量多重集（完全相同）
"""
from __future__ import annotations

import argparse
import collections
import re
from pathlib import Path

SPLIT_CPPS = [
    "war3hook_net.cpp",
    "war3hook_net_recv.cpp",
    "war3hook_net_poll.cpp",
]

OLD_RETAINED_TITLE = "// war3hook_net.cpp —— ws2_32 Hook：connect/send/WSARecv/closesocket/select/getsockname/IOCP，CheckRevision"
NEW_RETAINED_TITLE = "// war3hook_net.cpp —— ws2_32 Hook：CheckRevision 取地址、connect 与 send"

ALLOWED_NEW_LINES = {
    NEW_RETAINED_TITLE,
    "// war3hook_net_recv.cpp —— ws2_32 Hook：WSARecv 接收与 closesocket 关闭套接字",
    "// war3hook_net_poll.cpp —— ws2_32 Hook：select、getsockname（DISABLED_HOOK）与 IOCP GetQueuedCompletionStatus",
    "// 由 war3hook_net.cpp 按钩子拆分；共享声明见 war3hook_internal.h",
    '#include "war3hook_internal.h"',
}

FUNC_SIG_RE = re.compile(
    r"^(?!\s*(?:if|for|while|switch|else|return|case|default|#))\s*"
    r"(?:(?:static|inline|extern|__declspec\s*\([^)]*\)|__attribute__\s*\(\([^)]*\)\))\s+)*"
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


def parse_banners(lines: list[str]) -> list[tuple[str, int, int, list[str]]]:
    starts = [
        (lines[i], i - 1)
        for i in range(1, len(lines) - 1)
        if lines[i - 1].startswith("// ====") and lines[i + 1].startswith("// ====")
    ]
    res = []
    for k, (title, st) in enumerate(starts):
        ed = starts[k + 1][1] if k + 1 < len(starts) else len(lines)
        for back in range(1, min(4, ed - st + 1)):
            if lines[ed - back].strip() == "#ifndef DISABLED_HOOK":
                ed = ed - back
                break
        res.append((title, st, ed, lines[st:ed]))
    return res


def parse_top_level_defs(lines: list[str]) -> list[tuple[str, str, tuple[str, ...], int, int, list[str]]]:
    guards = compute_guard_stacks(lines)
    defs = []
    i = 0
    n = len(lines)
    while i < n:
        ln = lines[i]
        s = ln.strip()
        if not s or s.startswith(("#", "//", "/*")):
            i += 1
            continue
        mf = FUNC_SIG_RE.match(ln)
        if mf:
            name = mf.group(1)
            guard = guards[i]
            if "__declspec(naked)" in ln:
                kind = "naked_msvc"
            elif "__attribute__((naked))" in ln:
                kind = "naked_gnuc"
            else:
                kind = "func"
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
                defs.append((name, kind, guard, st, k + 1, lines[st : k + 1]))
                i = k + 1
                continue
        i += 1
    return defs


def parse_dumpbin_defined_externals(sym_file: Path) -> set[str]:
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
        exts.add(sym)
    return exts


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--baseline", required=True, help="基线 war3hook_net.cpp 路径")
    ap.add_argument("--split-dir", required=True, help="拆分后 hooker/ 目录")
    ap.add_argument("--base-sym", default="", help="基线 dumpbin /symbols 输出")
    ap.add_argument("--split-sym", nargs="*", default=[], help="3 个拆分 obj 的 dumpbin /symbols 输出")
    args = ap.parse_args()

    base_lines = read_checked(Path(args.baseline))
    sdir = Path(args.split_dir)
    split_texts: dict[str, list[str]] = {fn: read_checked(sdir / fn) for fn in SPLIT_CPPS}
    print(f"[Gate 1/Encoding] UTF-8 no-BOM + CRLF PASS ({len(SPLIT_CPPS)} cpps)")

    # Gate 2: 8 段横幅 + 全部顶层定义（含 naked MSVC + GNUC 双分支）
    base_banners = parse_banners(base_lines)
    if len(base_banners) != 8:
        raise SystemExit(f"[FAIL Gate 2] Expected 8 baseline banners, got {len(base_banners)}")
    split_banner_map: dict[str, list] = collections.defaultdict(list)
    for fn, sl in split_texts.items():
        for b in parse_banners(sl):
            split_banner_map[b[0]].append((fn, *b))

    print("[Gate 2] Banners (8):")
    for title, bst, bed, blines in base_banners:
        cands = split_banner_map.get(title, [])
        if len(cands) != 1 or cands[0][4] != blines:
            raise SystemExit(f"[FAIL Gate 2] Banner {title!r} mismatch (matches={len(cands)})")
        fn, _, sst, sed, _ = cands[0]
        print(f"  {title:44s} -> {fn:24s} L{sst+1:4d}..{sed:4d} (base L{bst+1:4d}..{bed:4d})")

    base_defs = parse_top_level_defs(base_lines)
    split_def_map: dict[tuple[str, tuple[str, ...]], list] = collections.defaultdict(list)
    for fn, sl in split_texts.items():
        for d in parse_top_level_defs(sl):
            split_def_map[(d[0], d[2])].append((fn, *d))

    counts = collections.Counter()
    print(f"[Gate 2] Definitions ({len(base_defs)}):")
    for name, kind, guard, bst, bed, blines in base_defs:
        cands = split_def_map.get((name, guard), [])
        if len(cands) != 1 or cands[0][6] != blines or cands[0][2] != kind:
            raise SystemExit(f"[FAIL Gate 2] Def {name} ({kind}, guard={guard}) mismatch (matches={len(cands)})")
        fn, _, _, _, sst, sed, _ = cands[0]
        counts[kind] += 1
        print(f"  {name:52s} [{kind:10s}] -> {fn:24s} L{sst+1:4d}..{sed:4d} (base L{bst+1:4d}..{bed:4d})")
    print(f"[Gate 2] PASS (8/8 banners + {len(base_defs)}/{len(base_defs)} defs [func={counts['func']}, naked_msvc={counts['naked_msvc']}, naked_gnuc={counts['naked_gnuc']}] byte-exact)")

    # Gate 4: 逐行预处理守卫栈
    base_guard_c = collections.Counter(zip((l.rstrip() for l in base_lines), compute_guard_stacks(base_lines)))
    split_guard_c: collections.Counter = collections.Counter()
    for fn, sl in split_texts.items():
        for l, g in zip(sl, compute_guard_stacks(sl)):
            split_guard_c[(l.rstrip(), g)] += 1
    g_miss = base_guard_c - split_guard_c
    g_extra = split_guard_c - base_guard_c
    unexp_g_miss = {k: v for k, v in g_miss.items() if k != (OLD_RETAINED_TITLE, ())}
    unexp_g_extra = {k: v for k, v in g_extra.items() if not (k[0] == "" and k[1] == ()) and not (k[0] in ALLOWED_NEW_LINES and k[1] == ())}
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
    if extra.get("", 0) != 4:
        raise SystemExit(f"[FAIL Gate 1] Expected 4 extra blank lines (2 per new file), got {extra.get('', 0)}")
    if unexp_missing or unexp_extra:
        raise SystemExit(f"[FAIL Gate 1] missing={unexp_missing}, extra={unexp_extra}")
    print(f"[Gate 1] Line multiset: baseline={len(base_lines)} split={sum(len(v) for v in split_texts.values())} (-1 old title, +11 new headers/includes/blanks) PASS")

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
