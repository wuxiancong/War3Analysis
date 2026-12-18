#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6f 门禁校验脚本：核验 war3hook_lobby.cpp (J1) 与 war3hook_ui.cpp (J2) 拆分等价性。

任一门禁不通过即以非 0 状态码退出：
  1. 行多重集：基线行（除去掉的匿名 namespace 包装外）100% 保留；新增行仅限允许的文件头/include/声明/空行。
  2. 段完整：每个 `// ... Hook 实现` 段在目标文件中作为连续块逐字节原样出现。
  3. 符号表：原文件顶层函数定义拆分后恰好定义一次；如提供 dumpbin /symbols 快照，比对 External 定义符号集合。
  4. 字符串字面量多重集：跳过 #include 与注释，拆分前后 100% 一致。
  5. 编码与换行：全部涉及文件为 UTF-8（无 BOM）+ CRLF。
"""
from __future__ import annotations

import argparse
import collections
import re
import sys
from pathlib import Path

SEG_RE = re.compile(r"^//\s+(.+?)\s+Hook\s+实现")
STR_LIT_RE = re.compile(r'(?:L|u8|u|U)?"(?:[^"\\]|\\.)*"')
FUNC_DEF_RE = re.compile(
    r"^(?:(?:static|inline|extern|__declspec\([^)]*\)|__stdcall|__cdecl|__fastcall|WINAPI|const|unsigned|signed)\s+)*"
    r"(?:void|bool|int|DWORD|BOOL|HRESULT|LRESULT|size_t|char|wchar_t|const\s+char|const\s+wchar_t|float|double|BYTE|UINT|ULONG|LONG|INT|uint32_t|int32_t|uintptr_t)\s*\*?\s*"
    r"(?:__stdcall|__cdecl|__fastcall|WINAPI)?\s*"
    r"([A-Za-z_]\w*)\s*\("
)


def read_checked(path: Path) -> tuple[str, list[str]]:
    raw = path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"[FAIL] UTF-8 BOM detected: {path}")
    lf_count = raw.count(b"\n")
    crlf_count = raw.count(b"\r\n")
    if lf_count != crlf_count:
        raise SystemExit(f"[FAIL] Non-CRLF line endings in {path}: crlf={crlf_count}, lf={lf_count}")
    text = raw.decode("utf-8")
    return text, text.splitlines()


def parse_segments(lines: list[str]):
    segs = []
    for i, line in enumerate(lines):
        m = SEG_RE.match(line)
        if m:
            start = i - 1 if (i >= 1 and lines[i - 1].startswith("// ===")) else i
            segs.append((start, m.group(1)))
    adjusted = []
    for st, name in segs:
        if st >= 1 and re.match(r"^#\s*(ifdef|ifndef)\s+\w+", lines[st - 1].strip()):
            st = st - 1
        adjusted.append((st, name))
    out = []
    for idx, (st, name) in enumerate(adjusted):
        end = adjusted[idx + 1][0] if idx + 1 < len(adjusted) else len(lines)
        chunk = list(lines[st:end])
        if name == "GameCustomGameCreateRoom" and chunk and chunk[0].strip() == "#ifndef DISABLED_HOOK":
            chunk = chunk[1:]
        if name == "CompletedGamesListUpdate" and chunk and chunk[-1].strip() == "#endif":
            chunk = chunk[:-1]
        out.append((name, st, end, chunk))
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
        m = SEG_RE.match(line)
        if m:
            guards[m.group(1)] = tuple(stack)
    return guards


def extract_string_literals(lines: list[str]) -> collections.Counter:
    cleaned = []
    in_block = False
    for line in lines:
        s = line.lstrip()
        if s.startswith("#include"):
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


def extract_top_level_funcs(lines: list[str]) -> collections.Counter:
    funcs = collections.Counter()
    depth = 0
    in_anon_ns = False
    in_block = False
    for i, line in enumerate(lines):
        s = line.strip()
        if depth == 0 and s.startswith("namespace {"):
            in_anon_ns = True
        if (depth == 0 or (in_anon_ns and depth == 1)) and not in_block and not s.startswith("//") and not s.startswith("#"):
            m = FUNC_DEF_RE.match(s)
            if m and not s.endswith(";"):
                name = m.group(1)
                if name not in ("if", "for", "while", "switch", "return", "sizeof"):
                    lookahead = "\n".join(lines[i : min(len(lines), i + 4)])
                    if "{" in lookahead and not re.match(r"^[^\{]*;\s*$", s):
                        funcs[name] += 1
        j = 0
        n = len(line)
        while j < n:
            if in_block:
                end = line.find("*/", j)
                if end < 0:
                    break
                in_block = False
                j = end + 2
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
                while j < n:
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
                if depth == 0:
                    in_anon_ns = False
            j += 1
    return funcs


def parse_dumpbin_externals(sym_files: list[Path]) -> set[str]:
    exts = set()
    # MSVC dumpbin /symbols 格式：
    # 01A 00000000 SECT4  notype ()    External     | ?installLobbyInlineHook@@YA_NABULobbyInlineHookDesc@@@Z (bool __cdecl installLobbyInlineHook(struct LobbyInlineHookDesc const &))
    for sf in sym_files:
        text = sf.read_text(encoding="utf-8", errors="replace")
        for line in text.splitlines():
            if "External" not in line or "UNDEF" in line:
                continue
            if "SECT" not in line:
                continue
            parts = line.split("|", 1)
            if len(parts) != 2:
                continue
            sym = parts[1].strip()
            # 忽略编译器生成的标量删除析构、字符串常量、异常处理/模板 COMDAT
            if sym.startswith("??_C@") or sym.startswith("__real@") or sym.startswith("__xmm@") or sym.startswith("__ehhandler"):
                continue
            # 忽略 std:: / STL 模板实例化
            if "@std@@" in sym or "std::" in sym:
                continue
            exts.add(sym)
    return exts


def verify_group(name: str, baseline_file: Path, split_files: list[Path], allowed_extra_lines: set[str], allowed_removed_lines: set[str], base_syms: list[Path], split_syms: list[Path], allowed_new_ext_substrings: list[str]):
    print(f"================ {name} ================")
    _, base_lines = read_checked(baseline_file)
    split_texts = {}
    for sf in split_files:
        _, sl = read_checked(sf)
        split_texts[sf.name] = sl
    print(f"[Gate 5] UTF-8 no-BOM + CRLF PASS ({len(split_files)} files)")

    # Gate 1: 行多重集
    base_c = collections.Counter(l.rstrip() for l in base_lines if l.rstrip() != "")
    split_c = collections.Counter()
    for sl in split_texts.values():
        for l in sl:
            if l.rstrip() != "":
                split_c[l.rstrip()] += 1

    missing = base_c - split_c
    unexpected_missing = {k: v for k, v in missing.items() if k not in allowed_removed_lines}
    extra = split_c - base_c
    unexpected_extra = {k: v for k, v in extra.items() if k not in allowed_extra_lines}
    print(f"[Gate 1] Non-empty lines: baseline={sum(base_c.values())} split={sum(split_c.values())}")
    print(f"         Removed (expected): {dict(missing)}")
    print(f"         Extra (expected):   {sum(extra.values())} lines across {len(extra)} unique lines")
    if unexpected_missing:
        raise SystemExit(f"[FAIL Gate 1] Unexpected missing lines: {unexpected_missing}")
    if unexpected_extra:
        raise SystemExit(f"[FAIL Gate 1] Unexpected extra lines: {unexpected_extra}")
    print("[Gate 1] PASS")

    # Gate 2: 段完整（连续逐字节匹配）
    base_segs = parse_segments(base_lines)
    print(f"[Gate 2] Segments ({len(base_segs)}):")
    for seg_name, b_st, b_ed, seg_lines in base_segs:
        seg_joined = "\r\n".join(seg_lines)
        found = []
        for fname, sl in split_texts.items():
            # 在 sl 中查找连续子序列
            n = len(seg_lines)
            for idx in range(0, len(sl) - n + 1):
                if sl[idx : idx + n] == seg_lines:
                    found.append((fname, idx + 1, idx + n))
        if len(found) != 1:
            raise SystemExit(f"[FAIL Gate 2] Segment {seg_name} found {len(found)} times: {found}")
        fn, st1, ed1 = found[0]
        print(f"  {seg_name:30s} -> {fn:28s} L{st1:4d}..{ed1:4d} (base L{b_st+1:4d}..{b_ed:4d})")
    print("[Gate 2] PASS")

    # Gate 2b: 预处理守卫栈一致性
    base_guards = compute_segment_guard_stacks(base_lines)
    split_guards = {}
    for fname, sl in split_texts.items():
        if fname.endswith(".h"):
            continue
        split_guards.update(compute_segment_guard_stacks(sl))
    guard_mismatches = {
        k: (base_guards.get(k), split_guards.get(k))
        for k in set(base_guards) | set(split_guards)
        if base_guards.get(k) != split_guards.get(k)
    }
    if guard_mismatches:
        raise SystemExit(f"[FAIL Gate 2b] Preprocessor guard mismatches: {guard_mismatches}")
    print(f"[Gate 2b] Preprocessor guard stacks: {len(base_guards)}/{len(split_guards)} exact match PASS")

    # Gate 3: 函数定义集合 + 可选 dumpbin /symbols
    base_funcs = extract_top_level_funcs(base_lines)
    split_funcs = collections.Counter()
    for fname, sl in split_texts.items():
        if fname.endswith(".h"):
            continue
        split_funcs += extract_top_level_funcs(sl)
    if base_funcs != split_funcs:
        raise SystemExit(
            f"[FAIL Gate 3] Func defs mismatch: missing={dict(base_funcs - split_funcs)}, extra={dict(split_funcs - base_funcs)}"
        )
    print(f"[Gate 3] Source function definitions: {sum(base_funcs.values())}/{sum(split_funcs.values())} exact match")

    if base_syms and split_syms:
        b_ext = parse_dumpbin_externals(base_syms)
        s_ext = parse_dumpbin_externals(split_syms)
        missing_ext = b_ext - s_ext
        extra_ext = s_ext - b_ext
        unexpected_ext = [
            e for e in sorted(extra_ext) if not any(sub in e for sub in allowed_new_ext_substrings)
        ]
        print(f"[Gate 3b] dumpbin External symbols: baseline={len(b_ext)} split={len(s_ext)} missing={len(missing_ext)} extra={len(extra_ext)}")
        for e in sorted(extra_ext):
            print(f"          + {e}")
        if missing_ext:
            raise SystemExit(f"[FAIL Gate 3b] Missing external symbols: {sorted(missing_ext)[:10]}")
        if unexpected_ext:
            raise SystemExit(f"[FAIL Gate 3b] Unexpected extra external symbols: {unexpected_ext[:10]}")
        print("[Gate 3b] PASS")

    # Gate 4: 字符串字面量多重集
    base_str = extract_string_literals(base_lines)
    split_str = collections.Counter()
    for fname, sl in split_texts.items():
        if fname.endswith(".h"):
            continue
        split_str += extract_string_literals(sl)
    if base_str != split_str:
        raise SystemExit(
            f"[FAIL Gate 4] String literals mismatch: missing={dict(base_str - split_str)}, extra={dict(split_str - base_str)}"
        )
    print(f"[Gate 4] String literals: baseline={sum(base_str.values())} ({len(base_str)} unique) split={sum(split_str.values())} PASS")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--baseline-dir", required=True, help="基线 hooker/ 目录")
    ap.add_argument("--split-dir", required=True, help="拆分后 hooker/ 目录")
    ap.add_argument("--stage", choices=["j1", "j2", "all"], default="all")
    ap.add_argument("--base-lobby-sym", nargs="*", default=[])
    ap.add_argument("--split-lobby-sym", nargs="*", default=[])
    ap.add_argument("--base-ui-sym", nargs="*", default=[])
    ap.add_argument("--split-ui-sym", nargs="*", default=[])
    args = ap.parse_args()

    bdir = Path(args.baseline_dir)
    sdir = Path(args.split_dir)

    if args.stage in ("j1", "all"):
        verify_group(
            "J1 war3hook_lobby.cpp",
            bdir / "war3hook_lobby.cpp",
            [
                sdir / "war3hook_internal_lobby.h",
                sdir / "war3hook_lobby.cpp",
                sdir / "war3hook_lobby_bnet.cpp",
                sdir / "war3hook_lobby_ingame.cpp",
                sdir / "war3hook_lobby_list.cpp",
            ],
            allowed_extra_lines={
                "#pragma once",
                "// war3hook_internal_lobby.h —— war3hook_lobby*.cpp 共享内联 Hook 描述符与安装/卸载辅助声明",
                "// war3hook_lobby_bnet.cpp —— 战网登录弹窗、邮箱面板、密码大小写与非法字符 Hook",
                "// war3hook_lobby_ingame.cpp —— 游戏内事件、动作入队与局内聊天 Hook",
                "// war3hook_lobby_list.cpp —— 战网大厅、自定义游戏房间列表与建房/加房 Hook",
                "// 由 war3hook_lobby.cpp 按钩子拆分；共享声明见 war3hook_internal.h",
                '#include "war3hook_internal.h"',
                '#include "war3hook_internal_lobby.h"',
                "bool installLobbyInlineHook(const LobbyInlineHookDesc &d);",
                "bool uninstallLobbyInlineHook(const LobbyInlineHookDesc &d);",
                "#ifndef DISABLED_HOOK",
                "#endif",
            },
            allowed_removed_lines={"namespace {", "} // namespace"},
            base_syms=[Path(x) for x in args.base_lobby_sym],
            split_syms=[Path(x) for x in args.split_lobby_sym],
            allowed_new_ext_substrings=["installLobbyInlineHook", "uninstallLobbyInlineHook"],
        )

    if args.stage in ("j2", "all"):
        verify_group(
            "J2 war3hook_ui.cpp",
            bdir / "war3hook_ui.cpp",
            [
                sdir / "war3hook_ui.cpp",
                sdir / "war3hook_ui_bnet.cpp",
                sdir / "war3hook_ui_ingame.cpp",
                sdir / "war3hook_ui_mainmenu.cpp",
            ],
            allowed_extra_lines={
                "// war3hook_ui_bnet.cpp —— 战网主界面、聊天/加入/登录/连接与房间 vtable Hook",
                "// war3hook_ui_ingame.cpp —— 局内主界面、聊天输入框、镜头 vtable 与倒计时/加载进度 Hook",
                "// war3hook_ui_mainmenu.cpp —— 主菜单界面初始化、隐藏、注销、锁定计数与 vtable Hook",
                "// 由 war3hook_ui.cpp 按钩子拆分；共享声明见 war3hook_internal.h",
                '#include "war3hook_internal.h"',
            },
            allowed_removed_lines=set(),
            base_syms=[Path(x) for x in args.base_ui_sym],
            split_syms=[Path(x) for x in args.split_ui_sym],
            allowed_new_ext_substrings=[],
        )

    print("RESULT: PASS")


if __name__ == "__main__":
    main()
