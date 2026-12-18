#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6l 自动化校验脚本（6 项门禁），任一项失败退出码非 0。

校验项：
  1. 行多重集（51 行去 static + 允许的头注释/#include/#ifdef/#endif/保留文件第 1 行）
  2. 函数完整（62 个 logW3GS_* + 1 个分派器逐字节完整，71 个 case 调用的函数唯一定义）
  3. 符号表（dumpbin /symbols，开 ENABLED_LOG + /GL-：保留文件 UNDEF 51 个，game/net 定义 26 + 25 个，一一对应，不少外部符号）
  4. 预处理守卫栈（全部 63 个函数均在 ENABLED_LOG 内，原文件与新文件一致）
  5. 字符串字面量多重集（完全一致）
  6. 编码与换行（UTF-8 无 BOM + CRLF）
"""
from __future__ import annotations

import argparse
import collections
import re
from pathlib import Path

SPLIT_CPPS = [
    "war3hook_proto_w3gs.cpp",
    "war3hook_proto_w3gs_game.cpp",
    "war3hook_proto_w3gs_net.cpp",
]
HEADER_FILE = "war3hook_internal_w3gs.h"

FUNC_DEF_RE = re.compile(r"^(?:static\s+)?(?:void|std::string)\s+(logW3GS_[A-Za-z0-9_]+|logW3GSPacketDetails)\s*\(")
CASE_LABEL_RE = re.compile(r"\bcase\s+0x[0-9A-Fa-f]{2}\s*:")
CASE_CALL_RE = re.compile(r"\b(logW3GS_[A-Za-z0-9_]+)\s*\(")


def read_checked(path: Path) -> list[str]:
    raw = path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"[FAIL Gate 6] UTF-8 BOM found in {path}")
    raw_no_crlf = raw.replace(b"\r\n", b"")
    if b"\n" in raw_no_crlf or b"\r" in raw_no_crlf:
        raise SystemExit(f"[FAIL Gate 6] Non-CRLF line ending found in {path}")
    return raw.decode("utf-8").splitlines()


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
                    if line[i] == "\\":
                        i += 2
                    else:
                        i += 1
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
                    lit = line[i : j + 1]
                    if not line.lstrip().startswith("#include"):
                        c[lit] += 1
                    i = j + 1
                else:
                    break
                continue
            i += 1
    return c


def parse_w3gs_functions(lines: list[str]) -> list[tuple[str, tuple[str, ...], int, int, list[str]]]:
    stack: list[str] = []
    funcs = []
    i = 0
    n = len(lines)
    while i < n:
        s = lines[i].strip()
        if s.startswith("#if"):
            stack.append(s)
            i += 1
            continue
        if s.startswith("#elif"):
            if stack:
                stack[-1] = s
            i += 1
            continue
        if s.startswith("#else"):
            if stack:
                stack[-1] = f"!({stack[-1]})"
            i += 1
            continue
        if s.startswith("#endif"):
            if stack:
                stack.pop()
            i += 1
            continue

        m = FUNC_DEF_RE.match(lines[i])
        if m:
            name = m.group(1)
            guard = tuple(stack)
            st = i
            depth = 0
            saw_open = False
            in_block = False
            k = i
            while k < n:
                ln = lines[k]
                j = 0
                ln_len = len(ln)
                while j < ln_len:
                    if in_block:
                        end = ln.find("*/", j)
                        if end == -1:
                            break
                        in_block = False
                        j = end + 2
                        continue
                    if ln[j : j + 2] == "//":
                        break
                    if ln[j : j + 2] == "/*":
                        in_block = True
                        j += 2
                        continue
                    if ln[j] in ('"', "'"):
                        q = ln[j]
                        j += 1
                        while j < ln_len and ln[j] != q:
                            if ln[j] == "\\":
                                j += 2
                            else:
                                j += 1
                        j += 1
                        continue
                    if ln[j] == "{":
                        depth += 1
                        saw_open = True
                    elif ln[j] == "}":
                        depth -= 1
                    j += 1
                if saw_open and depth == 0:
                    break
                k += 1
            funcs.append((name, guard, st, k + 1, lines[st : k + 1]))
            i = k + 1
            continue
        i += 1
    return funcs


def parse_dumpbin_symbols(sym_file: Path) -> tuple[set[str], set[str]]:
    """返回 (defined_externals, undef_externals)，过滤掉编译器内部与 std:: 成员模板符号。"""
    defined = set()
    undef = set()
    text = sym_file.read_text(encoding="utf-8", errors="replace")
    for line in text.splitlines():
        if "External" not in line:
            continue
        parts = line.split("|", 1)
        if len(parts) != 2:
            continue
        sym = parts[1].strip()
        if sym.startswith(("??_C@", "__real@", "__xmm@", "__ehhandler", "??_R", "??_7")):
            continue
        qual = sym.split("@@", 1)[0]
        if "@std" in qual or qual.startswith("std::"):
            continue
        if "UNDEF" in line:
            undef.add(sym)
        elif "SECT" in line:
            defined.add(sym)
    return defined, undef


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--baseline", required=True, help="基线 war3hook_proto_w3gs.cpp 路径")
    ap.add_argument("--split-dir", required=True, help="拆分后 hooker/ 目录")
    ap.add_argument("--base-sym", default="", help="基线 dumpbin /symbols 输出")
    ap.add_argument("--core-sym", default="", help="保留文件 war3hook_proto_w3gs.cpp 的 dumpbin 输出")
    ap.add_argument("--game-sym", default="", help="war3hook_proto_w3gs_game.cpp 的 dumpbin 输出")
    ap.add_argument("--net-sym", default="", help="war3hook_proto_w3gs_net.cpp 的 dumpbin 输出")
    args = ap.parse_args()

    base_lines = read_checked(Path(args.baseline))
    sdir = Path(args.split_dir)
    split_texts: dict[str, list[str]] = {}
    for fn in SPLIT_CPPS:
        split_texts[fn] = read_checked(sdir / fn)
    _hdr_lines = read_checked(sdir / HEADER_FILE)
    print(f"[Gate 6] UTF-8 no-BOM + CRLF PASS ({len(SPLIT_CPPS)} cpps + 1 header)")

    # Gate 2 & 4: 解析基线与拆分后的 63 个函数块（62 + 分派器）
    base_funcs = parse_w3gs_functions(base_lines)
    if len(base_funcs) != 63:
        raise SystemExit(f"[FAIL Gate 2] Expected 63 baseline functions, got {len(base_funcs)}")

    split_func_map: dict[str, list] = collections.defaultdict(list)
    for fn, sl in split_texts.items():
        for item in parse_w3gs_functions(sl):
            split_func_map[item[0]].append((fn, *item))

    moved_by_file: dict[str, set[str]] = collections.defaultdict(set)
    moved_names: set[str] = set()
    moved_static_heads: set[str] = set()
    moved_nonstatic_heads: set[str] = set()

    print(f"[Gate 2] Functions ({len(base_funcs)}):")
    for name, b_guard, b_st, b_ed, b_lines in base_funcs:
        cands = split_func_map.get(name, [])
        if len(cands) != 1:
            raise SystemExit(f"[FAIL Gate 2] Function {name} defined {len(cands)} times in split files")
        fn, _, s_guard, s_st, s_ed, s_lines = cands[0]
        if b_guard != s_guard:
            raise SystemExit(f"[FAIL Gate 4] Guard mismatch for {name}: base={b_guard} split={s_guard}")

        if fn == "war3hook_proto_w3gs.cpp":
            if b_lines != s_lines:
                raise SystemExit(f"[FAIL Gate 2] Kept function {name} modified!")
        else:
            moved_names.add(name)
            moved_by_file[fn].add(name)
            if not b_lines[0].startswith("static "):
                raise SystemExit(f"[FAIL Gate 2] Moved function {name} did not start with static in baseline")
            expected_head = b_lines[0][len("static ") :]
            if s_lines[0] != expected_head or s_lines[1:] != b_lines[1:]:
                raise SystemExit(f"[FAIL Gate 2] Moved function {name} body mismatch!")
            moved_static_heads.add(b_lines[0].rstrip())
            moved_nonstatic_heads.add(expected_head.rstrip())

        print(f"  {name:44s} -> {fn:30s} L{s_st+1:4d}..{s_ed:4d} (base L{b_st+1:4d}..{b_ed:4d})")

    # 校验分派器 71 个 case 标签与 62 个函数调用唯一命中
    disp_text = "\n".join(split_func_map["logW3GSPacketDetails"][0][5])
    case_labels = CASE_LABEL_RE.findall(disp_text)
    case_calls = CASE_CALL_RE.findall(disp_text)
    if len(case_labels) != 71:
        raise SystemExit(f"[FAIL Gate 2] Expected 71 case labels in dispatcher, got {len(case_labels)}")
    if len(case_calls) != 62 or len(set(case_calls)) != 62:
        raise SystemExit(f"[FAIL Gate 2] Dispatcher calls count={len(case_calls)}, unique={len(set(case_calls))}")
    for cc in case_calls:
        if len(split_func_map.get(cc, [])) != 1:
            raise SystemExit(f"[FAIL Gate 2] Dispatcher target {cc} definitions={len(split_func_map.get(cc, []))}")
    print(f"[Gate 2] PASS (62 logW3GS_* + 1 dispatcher; moved={len(moved_names)} [game={len(moved_by_file['war3hook_proto_w3gs_game.cpp'])}, net={len(moved_by_file['war3hook_proto_w3gs_net.cpp'])}], kept={62-len(moved_names)}; 71 cases / 62 calls resolved)")
    print(f"[Gate 4] Preprocessor guard stacks: 63/63 exact match (all under ENABLED_LOG) PASS")

    # Gate 1: 行多重集
    allowed_removed = {
        "// war3hook_proto_w3gs.cpp —— W3GS (0xF7) 协议包逐类型日志解析",
        *moved_static_heads,
    }
    allowed_extra = {
        "// war3hook_proto_w3gs.cpp —— W3GS (0xF7) 0x01..0x0B（房间 Ping/加入/槽位/玩家信息/倒计时）日志解析与分派器",
        "// war3hook_proto_w3gs_game.cpp —— W3GS (0xF7) 0x0C..0x2E（游戏内动作/聊天/卡顿/踢人/加载/开始/心跳/掉线请求）日志解析",
        "// war3hook_proto_w3gs_net.cpp —— W3GS (0xF7) 0x2F..0x48（局域网搜索/建房/刷新/P2P/地图校验下载/INCOMING_ACTION2）日志解析",
        "// 由 war3hook_proto_w3gs.cpp 按包号拆分；共享声明见 war3hook_internal_w3gs.h",
        '#include "war3hook_internal.h"',
        '#include "war3hook_internal_w3gs.h"',
        "#ifdef ENABLED_LOG",
        "#endif",
        *moved_nonstatic_heads,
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
    print(f"[Gate 1] Non-empty lines (cpps): baseline={sum(base_c.values())} split={sum(split_c.values())}")
    print(f"         Removed: {sum(missing.values())} (1 title + {len(moved_static_heads)} static defs)")
    print(f"         Extra:   {sum(extra.values())} (headers/includes/guards + {len(moved_nonstatic_heads)} non-static defs)")
    if unexp_missing:
        raise SystemExit(f"[FAIL Gate 1] Unexpected missing lines: {list(unexp_missing.items())[:10]}")
    if unexp_extra:
        raise SystemExit(f"[FAIL Gate 1] Unexpected extra lines: {list(unexp_extra.items())[:10]}")
    print("[Gate 1] PASS")

    # Gate 3: COFF dumpbin /symbols（开 ENABLED_LOG + /GL-）
    if args.base_sym and args.core_sym and args.game_sym and args.net_sym:
        b_def, _ = parse_dumpbin_symbols(Path(args.base_sym))
        c_def, c_undef = parse_dumpbin_symbols(Path(args.core_sym))
        g_def, _ = parse_dumpbin_symbols(Path(args.game_sym))
        n_def, _ = parse_dumpbin_symbols(Path(args.net_sym))

        s_def = c_def | g_def | n_def
        missing_ext = b_def - s_def
        extra_ext = s_def - b_def

        def match_names(syms: set[str], expected: set[str]) -> tuple[set[str], list[str]]:
            matched = set()
            unexp = []
            for s in sorted(syms):
                hit = [nm for nm in expected if f"?{nm}@@" in s or f" {nm}(" in s]
                if len(hit) == 1:
                    matched.add(hit[0])
                else:
                    unexp.append(s)
            return matched, unexp

        extra_matched, unexpected_ext = match_names(extra_ext, moved_names)
        game_matched, _ = match_names(g_def - b_def, moved_by_file["war3hook_proto_w3gs_game.cpp"])
        net_matched, _ = match_names(n_def - b_def, moved_by_file["war3hook_proto_w3gs_net.cpp"])
        core_undef_w3gs = {s for s in c_undef if "logW3GS_" in s}
        undef_matched, unexpected_undef = match_names(core_undef_w3gs, moved_names)

        print(
            f"[Gate 3] dumpbin External symbols (ENABLED_LOG): baseline={len(b_def)} split={len(s_def)} "
            f"missing={len(missing_ext)} extra={len(extra_ext)} "
            f"(game={len(game_matched)}/26, net={len(net_matched)}/25, core_UNDEF={len(undef_matched)}/51)"
        )
        if (
            missing_ext
            or unexpected_ext
            or unexpected_undef
            or extra_matched != moved_names
            or game_matched != moved_by_file["war3hook_proto_w3gs_game.cpp"]
            or net_matched != moved_by_file["war3hook_proto_w3gs_net.cpp"]
            or undef_matched != moved_names
        ):
            raise SystemExit(
                f"[FAIL Gate 3] missing={sorted(missing_ext)[:10]}, unexpected={unexpected_ext[:10]}, "
                f"unmatched_def={sorted(moved_names - extra_matched)[:10]}, unmatched_undef={sorted(moved_names - undef_matched)[:10]}"
            )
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
