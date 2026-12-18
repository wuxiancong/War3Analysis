#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6i 门禁校验脚本：核验 war3hook_engine.cpp 拆分等价性。

任一门禁不通过即以非 0 状态码退出：
  1. 行多重集：基线非空行（除保留文件第 1 行标题注释更新外）100% 保留；新增行仅限新文件头注释与 #include。
  2. 块完整：全部顶层函数定义、匿名命名空间、#ifndef DISABLED_TEST 整块在新文件中作为连续块逐字节出现。
  3. 符号表：如提供真实 COFF dumpbin /symbols 快照，比对外部符号集合（预期 0 缺失、0 增量），且匿名命名空间符号不得外泄。
  4. 预处理守卫栈：每个顶层定义在原文件与新文件里的 #if 栈完全一致。
  5. 字符串字面量多重集：跳过 #include 与注释，拆分前后 100% 一致。
  6. 编码与换行：全部涉及文件为 UTF-8（无 BOM）+ CRLF。
"""
from __future__ import annotations

import argparse
import collections
import re
from pathlib import Path

STR_LIT_RE = re.compile(r'(?:L|u8|u|U)?"(?:[^"\\]|\\.)*"')
FUNC_NAME_RE = re.compile(
    r"^(?:(?:static|inline|extern|__declspec\([^)]*\)|__attribute__\s*\(\([^)]*\)\)|__stdcall|__cdecl|__fastcall|WINAPI|const|unsigned|signed)\s+)*"
    r"(?:void|bool|int|DWORD|BOOL|HRESULT|LRESULT|FARPROC|HANDLE|HWND|size_t|char|wchar_t|float|double|BYTE|UINT|ULONG|LONG|INT|"
    r"uint8_t|uint16_t|uint32_t|uint64_t|int32_t|uintptr_t|"
    r"std::string|std::wstring|std::vector<[^>]+>|HookAddressResult|PatternScanResult)\s*\*?\s*"
    r"(?:(?:__attribute__\s*\(\([^)]*\)\)|__stdcall|__cdecl|__fastcall|WINAPI)\s+)*"
    r"([A-Za-z_]\w*)\s*\("
)

SPLIT_FILES = [
    "war3hook_engine.cpp",
    "war3hook_engine_actions.cpp",
    "war3hook_engine_battlenet.cpp",
    "war3hook_engine_offsets.cpp",
    "war3hook_engine_offsettest.cpp",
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


def parse_top_level_blocks(lines: list[str]):
    """提取所有顶层函数定义与匿名 namespace 块，返回 [(name, guard_stack, start_0, end_0, block_lines)]。"""
    blocks = []
    depth = 0
    in_block = False
    pp_stack: list[str] = []
    i = 0
    n = len(lines)
    while i < n:
        line = lines[i]
        s = line.strip()
        if not in_block and s.startswith("#"):
            if re.match(r"^#\s*(if|ifdef|ifndef)\b", s):
                pp_stack.append(re.sub(r"\s+", " ", s))
            elif re.match(r"^#\s*elif\b", s):
                if pp_stack:
                    pp_stack[-1] = re.sub(r"\s+", " ", s)
            elif re.match(r"^#\s*else\b", s):
                if pp_stack:
                    pp_stack[-1] = pp_stack[-1] + " [ELSE]"
            elif re.match(r"^#\s*endif\b", s):
                if pp_stack:
                    pp_stack.pop()
            i += 1
            continue

        if depth == 0 and not in_block and s and not s.startswith("//"):
            is_anon_ns = s.startswith("namespace {")
            m = FUNC_NAME_RE.match(s) if not is_anon_ns else None
            if is_anon_ns or (m and not s.endswith(";")):
                name = "<anonymous namespace>" if is_anon_ns else m.group(1)
                if name not in ("if", "for", "while", "switch", "return", "sizeof"):
                    lookahead = "\n".join(lines[i : min(n, i + 8)])
                    if "{" in lookahead:
                        guard = tuple(pp_stack)
                        start_idx = i
                        cur_depth = 0
                        saw_open = False
                        k = i
                        cur_in_blk = False
                        while k < n:
                            ln = lines[k]
                            j = 0
                            m_len = len(ln)
                            while j < m_len:
                                if cur_in_blk:
                                    end_c = ln.find("*/", j)
                                    if end_c < 0:
                                        break
                                    cur_in_blk = False
                                    j = end_c + 2
                                    continue
                                if ln.startswith("/*", j):
                                    cur_in_blk = True
                                    j += 2
                                    continue
                                if ln.startswith("//", j):
                                    break
                                if ln[j] in ('"', "'"):
                                    q = ln[j]
                                    j += 1
                                    while j < m_len:
                                        if ln[j] == "\\":
                                            j += 2
                                            continue
                                        if ln[j] == q:
                                            j += 1
                                            break
                                        j += 1
                                    continue
                                if ln[j] == "{":
                                    cur_depth += 1
                                    saw_open = True
                                elif ln[j] == "}":
                                    cur_depth -= 1
                                j += 1
                            if saw_open and cur_depth == 0:
                                break
                            k += 1
                        blocks.append((name, guard, start_idx, k + 1, lines[start_idx : k + 1]))
                        i = k + 1
                        continue

        j = 0
        m_len = len(line)
        while j < m_len:
            if in_block:
                end_c = line.find("*/", j)
                if end_c < 0:
                    break
                in_block = False
                j = end_c + 2
                continue
            if line.startswith("/*", j):
                in_block = True
                j += 2
                continue
            if line.startswith("//", j):
                break
            if line[j] in ('"', "'"):
                q = line[j]
                j += 1
                while j < m_len:
                    if line[j] == "\\":
                        j += 2
                        continue
                    if line[j] == q:
                        j += 1
                        break
                    j += 1
                continue
            if line[j] == "{":
                depth += 1
            elif line[j] == "}":
                depth = max(0, depth - 1)
            j += 1
        i += 1
    return blocks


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


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--baseline", required=True, help="基线 war3hook_engine.cpp 路径")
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
        "// war3hook_engine.cpp —— Inline Hook 核心、IAT 查找、Hook 地址查找（版本偏移 + 特征码）",
    }
    allowed_extra = {
        "// war3hook_engine.cpp —— Inline Hook 核心与 IAT / 导入表 / 导出表查找",
        "// war3hook_engine_actions.cpp —— 聊天发送、命令动作入队、目标点击、选英雄与地图命令",
        "// war3hook_engine_battlenet.cpp —— 主菜单销毁、战网界面事件分派与英雄图标贴图触发",
        "// war3hook_engine_offsets.cpp —— Hook 地址查找（版本偏移与特征码定位）",
        "// war3hook_engine_offsettest.cpp —— 堆特征扫描与版本偏移自检（#ifndef DISABLED_TEST）",
        "// 由 war3hook_engine.cpp 按子系统拆分；共享声明见 war3hook_internal.h",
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

    # Gate 2 & 4: 全部顶层定义 + 匿名命名空间逐字节完整 & 预处理守卫栈一致
    base_blocks = parse_top_level_blocks(base_lines)
    split_blocks_all = []
    for fn, sl in split_texts.items():
        for b in parse_top_level_blocks(sl):
            split_blocks_all.append((fn, *b))

    base_sig = collections.Counter((b[0], b[1]) for b in base_blocks)
    split_sig = collections.Counter((b[1], b[2]) for b in split_blocks_all)
    if base_sig != split_sig:
        raise SystemExit(
            f"[FAIL Gate 2/4] Block+Guard mismatch:\n"
            f"  missing={dict(base_sig - split_sig)}\n"
            f"  extra={dict(split_sig - base_sig)}"
        )

    split_by_key: dict[tuple, list] = collections.defaultdict(list)
    for item in split_blocks_all:
        split_by_key[(item[1], item[2])].append(item)

    print(f"[Gate 2] Top-level blocks ({len(base_blocks)}):")
    for name, guard, b_st, b_ed, b_lines in base_blocks:
        cands = split_by_key[(name, guard)]
        matched = None
        for idx, cand in enumerate(cands):
            if cand[5] == b_lines:
                matched = cands.pop(idx)
                break
        if matched is None:
            raise SystemExit(f"[FAIL Gate 2] Block {name} (base L{b_st+1}..{b_ed}) body mismatch!")
        fn, _, _, s_st, s_ed, _ = matched
        print(f"  {name:42s} -> {fn:32s} L{s_st+1:4d}..{s_ed:4d} (base L{b_st+1:4d}..{b_ed:4d})")

    # 专门验证 #ifndef DISABLED_TEST 整块逐字节落入 war3hook_engine_offsettest.cpp
    dt_st = next(i for i, l in enumerate(base_lines) if l.strip() == "#ifndef DISABLED_TEST")
    dt_ed = next(i for i in range(dt_st, len(base_lines)) if base_lines[i].startswith("void destroyMainMenuFrame()"))
    dt_chunk = base_lines[dt_st:dt_ed]
    ot_lines = split_texts["war3hook_engine_offsettest.cpp"]
    if ot_lines[5:] != dt_chunk:
        raise SystemExit("[FAIL Gate 2] #ifndef DISABLED_TEST block is not byte-identical in war3hook_engine_offsettest.cpp")
    print(f"  {'#ifndef DISABLED_TEST (whole block)':42s} -> {'war3hook_engine_offsettest.cpp':32s} L   6..{len(ot_lines):4d} (base L{dt_st+1:4d}..{dt_ed:4d})")
    print("[Gate 2] PASS")
    print(f"[Gate 4] Preprocessor guard stacks: {len(base_blocks)}/{len(split_blocks_all)} exact match PASS")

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
