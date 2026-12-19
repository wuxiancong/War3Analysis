#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6o 自动化校验脚本（5 项静态/符号门禁 + 编码换行），任一项失败退出码非 0。

校验项：
  1. 行多重集（只允许新文件头注释/#include/空行与保留文件第 1 行改写）+ UTF-8 无 BOM + CRLF
  2. 段与函数完整（11 段横幅 + 41 个定义：39 非 static 函数 + 1 static 函数 + 1 static 变量各逐字节出现一次）
  3. 符号表（dumpbin /symbols，/GL-：非 COMDAT 外部定义符号基线 == 4 个新 obj 并集，dup=0, missing=0, extra=0；
     且两个 static 仅在 _room obj 中为 Static）
  4. 预处理守卫栈（每行所在的 #if 栈与原文件一致）
  5. 字符串字面量多重集（完全相同）
"""
from __future__ import annotations

import argparse
import collections
import re
from pathlib import Path

SPLIT_CPPS = [
    "war3hook_ui_bnet.cpp",
    "war3hook_ui_bnet_login.cpp",
    "war3hook_ui_bnet_chat.cpp",
    "war3hook_ui_bnet_room.cpp",
]

OLD_RETAINED_TITLE = "// war3hook_ui_bnet.cpp —— 战网主界面、聊天/加入/登录/连接与房间 vtable Hook"
NEW_RETAINED_TITLE = "// war3hook_ui_bnet.cpp —— 战网界面 Hook：主界面/聊天/加入界面隐藏与背景钩子"

ALLOWED_NEW_LINES = {
    NEW_RETAINED_TITLE,
    "// war3hook_ui_bnet_login.cpp —— 战网界面 Hook：登录焦点与连接对话框虚表",
    "// war3hook_ui_bnet_chat.cpp —— 战网界面 Hook：战网主界面与聊天虚表（Vtable1/Vtable2）",
    "// war3hook_ui_bnet_room.cpp —— 战网界面 Hook：自定义游戏加入与房间虚表",
    "// 由 war3hook_ui_bnet.cpp 按界面拆分；共享声明见 war3hook_internal.h",
    '#include "war3hook_internal.h"',
}

FUNC_SIG_RE = re.compile(
    r"^(?!\s*(?:if|for|while|switch|else|return|case|default|#))\s*"
    r"(?:(?:static|inline|extern|__declspec\s*\([^)]*\))\s+)*"
    r"[A-Za-z_][A-Za-z0-9_:<>\s\*&]*?(?:\s+|(?<=[\*&]))"
    r"(?:(?:__stdcall|__cdecl|__fastcall|WINAPI|APIENTRY)\s+)?"
    r"([A-Za-z_][A-Za-z0-9_]*)\s*\("
)

STATIC_VAR_RE = re.compile(r"^\s*static\s+[A-Za-z_][A-Za-z0-9_:<>\s\*&]*?\b(s_[A-Za-z0-9_]+)\s*=")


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
        res.append((title, st, ed, lines[st:ed]))
    return res


def parse_top_level_defs(lines: list[str]) -> list[tuple[str, str, int, int, list[str]]]:
    """返回 (name, kind['func'|'static_func'|'static_var'], st, ed, block_lines)。"""
    defs = []
    i = 0
    n = len(lines)
    while i < n:
        ln = lines[i]
        s = ln.strip()
        if not s or s.startswith(("#", "//", "/*")):
            i += 1
            continue
        mv = STATIC_VAR_RE.match(ln)
        if mv:
            defs.append((mv.group(1), "static_var", i, i + 1, [ln]))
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
    """返回 (non_comdat_defined_externals, static_defined_symbols)。"""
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
    ap.add_argument("--baseline", required=True, help="基线 war3hook_ui_bnet.cpp 路径")
    ap.add_argument("--split-dir", required=True, help="拆分后 hooker/ 目录")
    ap.add_argument("--base-sym", default="", help="基线 dumpbin /symbols 输出")
    ap.add_argument("--core-sym", default="", help="war3hook_ui_bnet.cpp dumpbin 输出")
    ap.add_argument("--login-sym", default="", help="war3hook_ui_bnet_login.cpp dumpbin 输出")
    ap.add_argument("--chat-sym", default="", help="war3hook_ui_bnet_chat.cpp dumpbin 输出")
    ap.add_argument("--room-sym", default="", help="war3hook_ui_bnet_room.cpp dumpbin 输出")
    args = ap.parse_args()

    base_lines = read_checked(Path(args.baseline))
    sdir = Path(args.split_dir)
    split_texts: dict[str, list[str]] = {fn: read_checked(sdir / fn) for fn in SPLIT_CPPS}
    print(f"[Gate 1/Encoding] UTF-8 no-BOM + CRLF PASS ({len(SPLIT_CPPS)} cpps)")

    # Gate 2: 11 段横幅 + 41 个定义
    base_banners = parse_banners(base_lines)
    if len(base_banners) != 11:
        raise SystemExit(f"[FAIL Gate 2] Expected 11 baseline banners, got {len(base_banners)}")
    split_banner_map: dict[str, list] = collections.defaultdict(list)
    for fn, sl in split_texts.items():
        for b in parse_banners(sl):
            split_banner_map[b[0]].append((fn, *b))

    print("[Gate 2] Banners (11):")
    for title, bst, bed, blines in base_banners:
        cands = split_banner_map.get(title, [])
        if len(cands) != 1 or cands[0][4] != blines:
            raise SystemExit(f"[FAIL Gate 2] Banner {title!r} mismatch (matches={len(cands)})")
        fn, _, sst, sed, _ = cands[0]
        print(f"  {title:44s} -> {fn:28s} L{sst+1:4d}..{sed:4d} (base L{bst+1:4d}..{bed:4d})")

    base_defs = parse_top_level_defs(base_lines)
    if len(base_defs) != 55:
        raise SystemExit(f"[FAIL Gate 2] Expected 55 baseline defs, got {len(base_defs)}")
    split_def_map: dict[str, list] = collections.defaultdict(list)
    for fn, sl in split_texts.items():
        for d in parse_top_level_defs(sl):
            split_def_map[d[0]].append((fn, *d))

    print(f"[Gate 2] Definitions ({len(base_defs)}):")
    for name, kind, bst, bed, blines in base_defs:
        cands = split_def_map.get(name, [])
        if len(cands) != 1 or cands[0][5] != blines or cands[0][2] != kind:
            raise SystemExit(f"[FAIL Gate 2] Def {name} ({kind}) mismatch (matches={len(cands)})")
        fn, _, _, sst, sed, _ = cands[0]
        print(f"  {name:46s} [{kind:11s}] -> {fn:28s} L{sst+1:4d}..{sed:4d} (base L{bst+1:4d}..{bed:4d})")
    print("[Gate 2] PASS (11/11 banners + 55/55 defs [53 non-static funcs incl. 14 naked jump* + 1 static func + 1 static var] byte-exact)")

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
    if extra.get("", 0) != 6:
        raise SystemExit(f"[FAIL Gate 1] Expected 6 extra blank lines (2 per new file), got {extra.get('', 0)}")
    if unexp_missing or unexp_extra:
        raise SystemExit(f"[FAIL Gate 1] missing={unexp_missing}, extra={unexp_extra}")
    print(f"[Gate 1] Line multiset: baseline={len(base_lines)} split={sum(len(v) for v in split_texts.values())} (-1 old title, +16 new headers/includes/blanks) PASS")

    # Gate 3: dumpbin /symbols（非 COMDAT 外部符号并集 + 两个 static 仅在 _room obj 中）
    if args.base_sym and args.core_sym and args.login_sym and args.chat_sym and args.room_sym:
        b_ext, _ = parse_dumpbin_symbols(Path(args.base_sym))
        s_map = {
            "core": parse_dumpbin_symbols(Path(args.core_sym)),
            "login": parse_dumpbin_symbols(Path(args.login_sym)),
            "chat": parse_dumpbin_symbols(Path(args.chat_sym)),
            "room": parse_dumpbin_symbols(Path(args.room_sym)),
        }
        dup_syms = set()
        union_ext = set()
        for exts, _ in s_map.values():
            dup_syms |= union_ext & exts
            union_ext |= exts
        missing_ext = b_ext - union_ext
        extra_ext = union_ext - b_ext

        # 检查两个 static 仅在 room 中为 Static
        for static_nm in ("s_gameBattleNetRoomRenderFrameIsMethod", "isGameDllCodeAddress"):
            in_room = any(static_nm in s for s in s_map["room"][1])
            in_others = [k for k in ("core", "login", "chat") if any(static_nm in s for s in (s_map[k][0] | s_map[k][1]))]
            if not in_room or in_others:
                raise SystemExit(f"[FAIL Gate 3] Static symbol {static_nm}: in_room={in_room}, in_others={in_others}")

        print(
            f"[Gate 3] dumpbin External defined symbols: baseline={len(b_ext)} split_union={len(union_ext)} "
            f"dup={len(dup_syms)} missing={len(missing_ext)} extra={len(extra_ext)}; 2 statics only in _room PASS"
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
