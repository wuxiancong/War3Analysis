#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6m 自动化校验脚本（7 项门禁），任一项失败退出码非 0。

校验项：
  1. 行多重集（只允许新文件头注释/#include/开头空行与保留文件第 1 行改写）+ UTF-8 无 BOM + CRLF
  2. 段完整（5 段在各自文件里作为连续块逐字节相同）
  3. 全局定义完整（原文件每个命名空间作用域 g_* 定义在拆分后恰好出现一次）
  4. 符号表（dumpbin /symbols，开 ENABLE_TEST_HOOKS + /GL-：基线外部定义集合 == 5 个新 obj 并集，零重复、零缺漏、零多余）
  5. 预处理守卫栈（每行所在的 #if 栈与原文件一致）
  6. 字符串字面量多重集（完全相同）
  7. 初始化顺序检查 (a) 被搬全局初始化式不引用别的 g_*；(b) 其他 hooker/*.cpp 命名空间作用域初始化式不读被搬全局
"""
from __future__ import annotations

import argparse
import collections
import re
from pathlib import Path

SPLIT_CPPS = [
    "war3hook_offsets.cpp",
    "war3hook_offsets_ui.cpp",
    "war3hook_offsets_game.cpp",
    "war3hook_offsets_net.cpp",
    "war3hook_offsets_dump.cpp",
]

CUT_ANCHORS = [
    ("ui", "war3hook_offsets_ui.cpp", "// 版本偏移映射"),
    ("game", "war3hook_offsets_game.cpp", "const VersionOffsetTable g_offsetsForGameGetFirstVisibleIndex"),
    ("net", "war3hook_offsets_net.cpp", "const VersionOffsetTable g_offsetsForGameMapFileSizeUnLimit_1"),
    ("dump", "war3hook_offsets_dump.cpp", "#ifdef ENABLE_TEST_HOOKS"),
]

OLD_RETAINED_TITLE = "// war3hook_offsets.cpp —— 各版本偏移表 / 特征码 / 原始函数指针 / 原始字节"
NEW_RETAINED_TITLE = "// war3hook_offsets.cpp —— 运行时偏移与状态变量 / 原始函数指针 / Hook 字节码与 Trampoline"

ALLOWED_NEW_HEADERS = {
    NEW_RETAINED_TITLE,
    "// war3hook_offsets_ui.cpp —— 各版本偏移表 / 特征码：主菜单 / 战网大厅 / 登录 / 聊天 / 镜头 / 自定义游戏列表",
    "// war3hook_offsets_game.cpp —— 各版本偏移表 / 特征码：房间与局内事件 / JASS / 提示 / 单位与小地图 / 渲染钩子",
    "// war3hook_offsets_net.cpp —— 各版本偏移表 / 特征码：地图与帧率限制 / 网络路由与建房 / Ws2_32 / 许可服务器白名单",
    "// war3hook_offsets_dump.cpp —— 测试用偏移表导出（ENABLE_TEST_HOOKS）",
    "// 由 war3hook_offsets.cpp 按子系统拆分；共享声明见 war3hook_internal_offsets.h",
    '#include "war3hook_internal.h"',
}

GLOBAL_DEF_RE = re.compile(
    r"^\s*(?:extern\s+)?(?:const\s+)?(?:volatile\s+)?(?:static\s+)?"
    r"[A-Za-z0-9_:<>,\s\*&]+?\b(g_[A-Za-z0-9_]+)\s*(?:\[[^\]]*\])*\s*(?:=|\{|;)"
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


def extract_namespace_globals(lines: list[str]) -> list[tuple[str, tuple[str, ...], int]]:
    """提取命名空间作用域（brace==0）下的所有 g_* 定义（含预处理守卫栈，排除纯 extern 前向声明）。"""
    guards = compute_guard_stacks(lines)
    found = []
    brace = 0
    in_block = False
    for idx, ln in enumerate(lines, 1):
        code, in_block = strip_comments_and_strings(ln, in_block)
        if brace == 0:
            s = code.strip()
            if s and not s.startswith("#") and not (s.startswith("extern ") and "=" not in s and "{" not in s):
                m = GLOBAL_DEF_RE.match(code)
                if m:
                    found.append((m.group(1), guards[idx - 1], idx))
        brace += code.count("{") - code.count("}")
    return found


def parse_dumpbin_defined_externals(sym_file: Path) -> set[str]:
    """提取非 COMDAT（非 Pick any）的外部定义符号，自动排除内联头/模板/CRT COMDAT 符号。"""
    lines = sym_file.read_text(encoding="utf-8", errors="replace").splitlines()
    # 第一遍：收集所有 COMDAT (Selection = Pick any / Associative) 的 SECT 编号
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
    ap.add_argument("--baseline", required=True, help="基线 war3hook_offsets.cpp 路径")
    ap.add_argument("--split-dir", required=True, help="拆分后 hooker/ 目录")
    ap.add_argument("--base-sym", default="", help="基线 dumpbin /symbols 输出")
    ap.add_argument("--split-sym", nargs="*", default=[], help="5 个拆分 obj 的 dumpbin /symbols 输出")
    args = ap.parse_args()

    base_lines = read_checked(Path(args.baseline))
    sdir = Path(args.split_dir)
    split_texts: dict[str, list[str]] = {fn: read_checked(sdir / fn) for fn in SPLIT_CPPS}
    print(f"[Gate 1/Encoding] UTF-8 no-BOM + CRLF PASS ({len(SPLIT_CPPS)} cpps)")

    # 定位 4 个锚点（用于段完整度与守卫栈比对）
    cuts = []
    for sname, fname, pfx in CUT_ANCHORS:
        hits = [i for i, l in enumerate(base_lines) if l.startswith(pfx)]
        if len(hits) != 1:
            raise SystemExit(f"[FAIL Gate 2] Anchor {pfx!r} matched {len(hits)} times")
        cuts.append((hits[0], sname, fname))

    segments = [
        ("core", "war3hook_offsets.cpp", 0, cuts[0][0], 0),
        ("ui", "war3hook_offsets_ui.cpp", cuts[0][0], cuts[1][0], 4),
        ("game", "war3hook_offsets_game.cpp", cuts[1][0], cuts[2][0], 4),
        ("net", "war3hook_offsets_net.cpp", cuts[2][0], cuts[3][0], 4),
        ("dump", "war3hook_offsets_dump.cpp", cuts[3][0], len(base_lines), 4),
    ]

    # Gate 2 & Gate 5: 段逐字节完整 + 逐行预处理守卫栈一致
    base_guards = compute_guard_stacks(base_lines)
    print("[Gate 2] Segments (5):")
    for sname, fname, bst, bed, hdr_len in segments:
        sl = split_texts[fname]
        s_guards = compute_guard_stacks(sl)
        if sname == "core":
            if sl[0] != NEW_RETAINED_TITLE or sl[1:] != base_lines[1:bed]:
                raise SystemExit(f"[FAIL Gate 2] Segment {sname} ({fname}) mismatch!")
            if s_guards != base_guards[0:bed]:
                raise SystemExit(f"[FAIL Gate 5] Guard stack mismatch in {fname}")
            print(f"  {sname:6s} -> {fname:28s} L   1..{len(sl):4d} (base L   1..{bed:4d}, {bed} lines)")
        else:
            if sl[hdr_len:] != base_lines[bst:bed]:
                raise SystemExit(f"[FAIL Gate 2] Segment {sname} ({fname}) mismatch!")
            if s_guards[hdr_len:] != base_guards[bst:bed]:
                raise SystemExit(f"[FAIL Gate 5] Guard stack mismatch in {fname}")
            print(f"  {sname:6s} -> {fname:28s} L{hdr_len+1:4d}..{len(sl):4d} (base L{bst+1:4d}..{bed:4d}, {bed-bst} lines)")
    print("[Gate 2] PASS (5/5 contiguous segments byte-exact)")
    print(f"[Gate 5] Preprocessor guard stacks: {len(base_lines)}/{len(base_lines)} lines exact match PASS")

    # Gate 1: 行多重集（全行，含空行）
    base_c = collections.Counter(l.rstrip() for l in base_lines)
    split_c = collections.Counter()
    for sl in split_texts.values():
        for l in sl:
            split_c[l.rstrip()] += 1
    missing = base_c - split_c
    extra = split_c - base_c
    unexp_missing = {k: v for k, v in missing.items() if k != OLD_RETAINED_TITLE}
    unexp_extra = {k: v for k, v in extra.items() if k != "" and k not in ALLOWED_NEW_HEADERS}
    if extra.get("", 0) != 4:
        raise SystemExit(f"[FAIL Gate 1] Expected exactly 4 extra blank lines (1 per new file), got {extra.get('', 0)}")
    if unexp_missing or unexp_extra:
        raise SystemExit(f"[FAIL Gate 1] missing={unexp_missing}, extra={unexp_extra}")
    print(f"[Gate 1] Line multiset: baseline={len(base_lines)} split={sum(len(v) for v in split_texts.values())} (-1 old title, +17 new headers/includes/blanks) PASS")

    # Gate 3: 命名空间作用域 g_* 全局定义完整（按 (name, guard_stack) 校验，兼容 #ifdef/#else 互斥分支）
    base_globs = extract_namespace_globals(base_lines)
    base_glob_counter = collections.Counter((nm, gd) for nm, gd, _ in base_globs)
    split_glob_counter: collections.Counter = collections.Counter()
    per_file_counts: dict[str, int] = {}
    moved_glob_names: set[str] = set()
    for fn in SPLIT_CPPS:
        fg = extract_namespace_globals(split_texts[fn])
        per_file_counts[fn] = len(fg)
        for nm, gd, _ in fg:
            split_glob_counter[(nm, gd)] += 1
            if fn != "war3hook_offsets.cpp":
                moved_glob_names.add(nm)
    if base_glob_counter != split_glob_counter:
        raise SystemExit(
            f"[FAIL Gate 3] Globals mismatch: missing={dict(base_glob_counter - split_glob_counter)}, "
            f"extra={dict(split_glob_counter - base_glob_counter)}"
        )
    dups = {k: v for k, v in split_glob_counter.items() if v != 1}
    if dups:
        raise SystemExit(f"[FAIL Gate 3] Duplicate (g_*, guard) definitions: {dups}")
    unique_names = len({nm for nm, _, _ in base_globs})
    summary_pf = ", ".join(f"{fn}={cnt}" for fn, cnt in per_file_counts.items())
    print(f"[Gate 3] Namespace-scope g_* definitions: total={len(base_globs)} (unique_names={unique_names}; {summary_pf}) PASS")

    # Gate 4: dumpbin /symbols 外部定义符号比对（ENABLE_TEST_HOOKS ON, /GL-）
    if args.base_sym and args.split_sym:
        b_ext = parse_dumpbin_defined_externals(Path(args.base_sym))
        split_sets = [parse_dumpbin_defined_externals(Path(x)) for x in args.split_sym]
        dup_syms = set()
        union_ext = set()
        for ss in split_sets:
            dup_syms |= (union_ext & ss)
            union_ext |= ss
        missing_ext = b_ext - union_ext
        extra_ext = union_ext - b_ext
        print(
            f"[Gate 4] dumpbin External defined symbols (ENABLE_TEST_HOOKS): "
            f"baseline={len(b_ext)} split_union={len(union_ext)} dup={len(dup_syms)} "
            f"missing={len(missing_ext)} extra={len(extra_ext)}"
        )
        if dup_syms or missing_ext or extra_ext:
            raise SystemExit(
                f"[FAIL Gate 4] dup={sorted(dup_syms)[:10]}, missing={sorted(missing_ext)[:10]}, extra={sorted(extra_ext)[:10]}"
            )
        print("[Gate 4] PASS")

    # Gate 6: 字符串字面量多重集
    base_str = extract_string_literals(base_lines)
    split_str = collections.Counter()
    for sl in split_texts.values():
        split_str += extract_string_literals(sl)
    if base_str != split_str:
        raise SystemExit(
            f"[FAIL Gate 6] String literals mismatch: missing={dict(base_str - split_str)}, extra={dict(split_str - base_str)}"
        )
    print(f"[Gate 6] String literals: baseline={sum(base_str.values())} ({len(base_str)} unique) split={sum(split_str.values())} PASS")

    # Gate 7: 初始化顺序检查 (a) 被搬全局初始化式不引用别的 g_*; (b) 其他 hooker/*.cpp 命名空间作用域不引用被搬 g_*
    bad_a = []
    for fn in ("war3hook_offsets_ui.cpp", "war3hook_offsets_game.cpp", "war3hook_offsets_net.cpp"):
        in_blk = False
        for idx, ln in enumerate(split_texts[fn], 1):
            code, in_blk = strip_comments_and_strings(ln, in_blk)
            m = GLOBAL_DEF_RE.match(code)
            if m:
                nm = m.group(1)
                rhs = code[m.end() :]
                refs = [r for r in re.findall(r"\bg_[A-Za-z0-9_]+\b", rhs) if r != nm]
                if refs:
                    bad_a.append((fn, idx, nm, refs))
            else:
                refs = re.findall(r"\bg_[A-Za-z0-9_]+\b", code)
                if refs:
                    bad_a.append((fn, idx, "<init>", refs))

    bad_b = []
    for cpp in sorted(sdir.glob("*.cpp")):
        if cpp.name in ("war3hook_offsets_ui.cpp", "war3hook_offsets_game.cpp", "war3hook_offsets_net.cpp", "war3hook_offsets_dump.cpp"):
            continue
        clines = cpp.read_bytes().decode("utf-8", errors="replace").splitlines()
        brace = 0
        in_blk = False
        for idx, ln in enumerate(clines, 1):
            code, in_blk = strip_comments_and_strings(ln, in_blk)
            if brace == 0 and not code.strip().startswith("extern "):
                for r in re.findall(r"\bg_[A-Za-z0-9_]+\b", code):
                    if r in moved_glob_names:
                        bad_b.append((cpp.name, idx, r))
            brace += code.count("{") - code.count("}")

    if bad_a or bad_b:
        raise SystemExit(f"[FAIL Gate 7] Init-order violation: (a)={bad_a[:5]}, (b)={bad_b[:5]}")
    print(f"[Gate 7] Init-order check: (a) moved_globals={len(moved_glob_names)} cross_g_refs=0; (b) other_hooker_ns_refs=0 PASS")
    print("RESULT: PASS")


if __name__ == "__main__":
    main()
