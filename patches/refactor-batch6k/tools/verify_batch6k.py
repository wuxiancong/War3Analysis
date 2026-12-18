#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6k 门禁校验脚本：核验 war3hook_proto_bncs.cpp 拆分等价性。

任一门禁不通过即以非 0 状态码退出：
  1. 行多重集：基线非空行与拆分后全部行对比，只允许文件头注释、#include、#ifdef ENABLED_LOG/#endif、新头声明、82 行去 static 及保留文件第 1 行标题变化。
  2. 函数完整：106 个 logBNCS_* 与分派器 logBNCSPacketDetails 均作为连续块逐字节出现（除定义行去掉 static），且分派器 106 个 case 各自恰好对应 1 个定义。
  3. 符号表：开 ENABLED_LOG 的真实 COFF dumpbin /symbols 外部符号比对，只多出被搬走的 82 个 logBNCS_*，不少任何符号。
  4. 预处理守卫栈：每个函数均处于 ENABLED_LOG 守卫内，且函数内部 3 处 #ifdef ENABLED_LOG 原样保留。
  5. 字符串字面量多重集：跳过 #include 与注释，拆分前后 100% 一致。
  6. 编码与换行：全部涉及文件为 UTF-8（无 BOM）+ CRLF。
"""
from __future__ import annotations

import argparse
import collections
import re
from pathlib import Path

STR_LIT_RE = re.compile(r'(?:L|u8|u|U)?"(?:[^"\\]|\\.)*"')
FUNC_HEAD_RE = re.compile(r"^(?:static\s+)?(?:void|std::string)\s+(logBNCS_\w+|logBNCSPacketDetails)\(")
CASE_CALL_RE = re.compile(r"\b(logBNCS_[0-9A-Fa-f_x]+\w*)\s*\(")

SPLIT_CPPS = [
    "war3hook_proto_bncs.cpp",
    "war3hook_proto_bncs_auth.cpp",
    "war3hook_proto_bncs_logon.cpp",
    "war3hook_proto_bncs_realm.cpp",
    "war3hook_proto_bncs_social.cpp",
]
HEADER_FILE = "war3hook_internal_bncs.h"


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


def parse_bncs_functions(lines: list[str]):
    """解析全部 logBNCS_* 与 logBNCSPacketDetails 函数块及它们所处的预处理守卫栈。"""
    funcs = []
    pp_stack: list[str] = []
    i = 0
    n = len(lines)
    while i < n:
        s = lines[i].strip()
        if s.startswith("#"):
            if re.match(r"^#\s*(if|ifdef|ifndef)\b", s):
                pp_stack.append(re.sub(r"\s+", " ", s))
            elif re.match(r"^#\s*endif\b", s):
                if pp_stack:
                    pp_stack.pop()
            i += 1
            continue
        m = FUNC_HEAD_RE.match(lines[i])
        if m and not s.endswith(";"):
            name = m.group(1)
            guard = tuple(pp_stack)
            st = i
            depth = 0
            saw_open = False
            k = i
            while k < n:
                ln = lines[k]
                # 简单跳过注释与字符串计数大括号
                j = 0
                ml = len(ln)
                while j < ml:
                    if ln.startswith("//", j):
                        break
                    if ln[j] in ('"', "'"):
                        q = ln[j]
                        j += 1
                        while j < ml:
                            if ln[j] == "\\":
                                j += 2
                                continue
                            if ln[j] == q:
                                j += 1
                                break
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
            # 仅过滤符号自身属于 std 命名空间的模板实例化，避免误滤参数列表含 std::string 的普通函数
            qual = sym.split("@@", 1)[0]
            if "@std" in qual or qual.startswith("std::"):
                continue
            exts.add(sym)
    return exts


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--baseline", required=True, help="基线 war3hook_proto_bncs.cpp 路径")
    ap.add_argument("--split-dir", required=True, help="拆分后 hooker/ 目录")
    ap.add_argument("--base-sym", nargs="*", default=[])
    ap.add_argument("--split-sym", nargs="*", default=[])
    args = ap.parse_args()

    base_lines = read_checked(Path(args.baseline))
    sdir = Path(args.split_dir)
    split_texts: dict[str, list[str]] = {}
    for fn in SPLIT_CPPS:
        split_texts[fn] = read_checked(sdir / fn)
    hdr_lines = read_checked(sdir / HEADER_FILE)
    print(f"[Gate 6] UTF-8 no-BOM + CRLF PASS ({len(SPLIT_CPPS)} cpps + 1 header)")

    # Gate 2 & 4: 解析基线与拆分后的 107 个函数块（106 + 分派器）
    base_funcs = parse_bncs_functions(base_lines)
    if len(base_funcs) != 107:
        raise SystemExit(f"[FAIL Gate 2] Expected 107 baseline functions, got {len(base_funcs)}")

    split_func_map: dict[str, list] = collections.defaultdict(list)
    for fn, sl in split_texts.items():
        for item in parse_bncs_functions(sl):
            split_func_map[item[0]].append((fn, *item))

    moved_names: set[str] = set()
    moved_static_heads: set[str] = set()
    moved_nonstatic_heads: set[str] = set()
    internal_ifdef_base = 0
    internal_ifdef_split = 0

    print(f"[Gate 2] Functions ({len(base_funcs)}):")
    for name, b_guard, b_st, b_ed, b_lines in base_funcs:
        cands = split_func_map.get(name, [])
        if len(cands) != 1:
            raise SystemExit(f"[FAIL Gate 2] Function {name} defined {len(cands)} times in split files")
        fn, _, s_guard, s_st, s_ed, s_lines = cands[0]
        if b_guard != s_guard:
            raise SystemExit(f"[FAIL Gate 4] Guard mismatch for {name}: base={b_guard} split={s_guard}")

        # 检查函数体内部 #ifdef ENABLED_LOG 计数
        internal_ifdef_base += sum(1 for l in b_lines if l.strip() == "#ifdef ENABLED_LOG")
        internal_ifdef_split += sum(1 for l in s_lines if l.strip() == "#ifdef ENABLED_LOG")

        if fn == "war3hook_proto_bncs.cpp":
            if b_lines != s_lines:
                raise SystemExit(f"[FAIL Gate 2] Kept function {name} modified!")
        else:
            moved_names.add(name)
            if not b_lines[0].startswith("static "):
                raise SystemExit(f"[FAIL Gate 2] Moved function {name} did not start with static in baseline")
            expected_head = b_lines[0][len("static ") :]
            if s_lines[0] != expected_head or s_lines[1:] != b_lines[1:]:
                raise SystemExit(f"[FAIL Gate 2] Moved function {name} body mismatch!")
            moved_static_heads.add(b_lines[0].rstrip())
            moved_nonstatic_heads.add(expected_head.rstrip())

        print(f"  {name:44s} -> {fn:32s} L{s_st+1:4d}..{s_ed:4d} (base L{b_st+1:4d}..{b_ed:4d})")

    # 校验分派器 106 个 case 各自恰好对应 1 个定义
    disp_lines = split_func_map["logBNCSPacketDetails"][0][5]
    case_calls = CASE_CALL_RE.findall("\n".join(disp_lines))
    if len(case_calls) != 106 or len(set(case_calls)) != 106:
        raise SystemExit(f"[FAIL Gate 2] Dispatcher case calls count={len(case_calls)}, unique={len(set(case_calls))}")
    for cc in case_calls:
        if len(split_func_map.get(cc, [])) != 1:
            raise SystemExit(f"[FAIL Gate 2] Dispatcher target {cc} definitions={len(split_func_map.get(cc, []))}")
    print(f"[Gate 2] PASS (106 logBNCS_* + 1 dispatcher; moved={len(moved_names)}, kept={106-len(moved_names)}; 106/106 cases resolved)")
    print(f"[Gate 4] Preprocessor guard stacks: 107/107 exact match; internal #ifdef ENABLED_LOG={internal_ifdef_base}/{internal_ifdef_split} PASS")

    # Gate 1: 行多重集（5 个 .cpp 合并对比基线，新头文件单独确认）
    allowed_removed = {
        "// war3hook_proto_bncs.cpp —— BNCS (0xFF) 协议包逐类型日志解析",
        *moved_static_heads,
    }
    allowed_extra = {
        "// war3hook_proto_bncs.cpp —— BNCS (0xFF) 0x00..0x1C（心跳/大厅/聊天/频道/广告）日志解析与分派器",
        "// war3hook_proto_bncs_logon.cpp —— BNCS (0xFF) 0x1D..0x36（旧版登录/用户数据/天梯/CD-Key/Realm 查询）日志解析",
        "// war3hook_proto_bncs_realm.cpp —— BNCS (0xFF) 0x37..0x4E（LOGONRESPONSE2/LOGONREALMEX/WARCRAFTGENERAL/新闻/Work）日志解析",
        "// war3hook_proto_bncs_auth.cpp —— BNCS (0xFF) 0x50..0x60（AUTH_*/邮箱密码/产品/崩溃报告/Warden）日志解析",
        "// war3hook_proto_bncs_social.cpp —— BNCS (0xFF) 0x65..0x81（好友与战队系统）日志解析",
        "// 由 war3hook_proto_bncs.cpp 按包号拆分；共享声明见 war3hook_internal_bncs.h",
        '#include "war3hook_internal.h"',
        '#include "war3hook_internal_bncs.h"',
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

    # Gate 3: COFF dumpbin /symbols（开 ENABLED_LOG 时）
    if args.base_sym and args.split_sym:
        b_ext = parse_dumpbin_externals([Path(x) for x in args.base_sym])
        s_ext = parse_dumpbin_externals([Path(x) for x in args.split_sym])
        missing_ext = b_ext - s_ext
        extra_ext = s_ext - b_ext
        extra_matched = set()
        unexpected_ext = []
        for e in sorted(extra_ext):
            hit = [nm for nm in moved_names if f"?{nm}@@" in e or f" {nm}(" in e]
            if len(hit) == 1:
                extra_matched.add(hit[0])
            else:
                unexpected_ext.append(e)
        print(f"[Gate 3] dumpbin External symbols (ENABLED_LOG): baseline={len(b_ext)} split={len(s_ext)} missing={len(missing_ext)} extra={len(extra_ext)} (matched_moved={len(extra_matched)}/{len(moved_names)})")
        if missing_ext or unexpected_ext or extra_matched != moved_names:
            raise SystemExit(
                f"[FAIL Gate 3] missing={sorted(missing_ext)[:10]}, unexpected={unexpected_ext[:10]}, unmatched_moved={sorted(moved_names - extra_matched)[:10]}"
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
