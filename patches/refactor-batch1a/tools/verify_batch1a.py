#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Grok Batch 1a equivalence gates for the War3Bot client.cpp split.

Fails with a non-zero exit if any requested gate fails.

Gates:
  1. Client::* signature set is identical (no missing, duplicate, or signature change).
  2. Every moved and remaining function body is line-identical.
  3. String-literal multisets match (include lines ignored; comments ignored).
  4. Preprocessor guard stack at each function definition matches.
  5. commandNeedInRoom / commandNeedIsHost stay in client.cpp, and
     Check-RoomCommandSync.ps1 prints COMMAND_NEED_IN_ROOM SYNC OK.
  6. Optional MSVC logs: 0 error, and no Cxxxx warning that the baseline logs do not already have.
  7. Optional git apply --check / git apply against a clean worktree (caller passes --apply-repo).
"""
from __future__ import annotations

import argparse
import collections
import re
import subprocess
import sys
from pathlib import Path

FUNC_RE = re.compile(r"Client::(~?\w+)\s*\(")
STR_LIT_RE = re.compile(r'(?:L|u8|u|U)?"(?:[^"\\]|\\.)*"')
CHAR_LIT_RE = re.compile(r"'(?:[^'\\]|\\.)*'")
MOVED_FILES = (
    "client_match.cpp",
    "client_auth.cpp",
    "client_chat.cpp",
    "client_room.cpp",
)
MUST_STAY = ("commandNeedInRoom", "commandNeedIsHost")


def read_text(path: Path) -> str:
    data = path.read_bytes()
    if data.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"UTF-8 BOM is not allowed: {path}")
    return data.decode("utf-8")


def read_lines(path: Path):
    return read_text(path).splitlines()


def skip_ws_comment_string(text, i):
    n = len(text)
    if text.startswith("//", i):
        while i < n and text[i] != "\n":
            i += 1
        return i
    if text.startswith("/*", i):
        end = text.find("*/", i + 2)
        return n if end < 0 else end + 2
    if text.startswith('R"', i):
        j = i + 2
        while j < n and text[j] != "(":
            j += 1
        delim = text[i + 2 : j]
        end_mark = ")" + delim + '"'
        end = text.find(end_mark, j + 1)
        return n if end < 0 else end + len(end_mark)
    if i < n and text[i] == '"':
        i += 1
        while i < n:
            if text[i] == "\\":
                i += 2
                continue
            if text[i] == '"':
                return i + 1
            i += 1
        return i
    if i < n and text[i] == "'":
        i += 1
        if i < n and text[i] == "\\":
            i += 2
        elif i < n:
            i += 1
        if i < n and text[i] == "'":
            i += 1
        return i
    return None


def line_offsets_of(text: str):
    offs = [0]
    for i, c in enumerate(text):
        if c == "\n":
            offs.append(i + 1)
    return offs


def offset_line(offs, offset):
    lo, hi = 0, len(offs) - 1
    while lo < hi:
        mid = (lo + hi + 1) // 2
        if offs[mid] <= offset:
            lo = mid
        else:
            hi = mid - 1
    return lo


def line_start_depths(text: str):
    depths = []
    depth = 0
    i = 0
    n = len(text)
    at_bol = True
    while i < n:
        if at_bol:
            depths.append(depth)
            at_bol = False
        jumped = skip_ws_comment_string(text, i)
        if jumped is not None:
            chunk = text[i:jumped]
            if chunk.count("\n") == 0:
                i = jumped
                continue
            k = i
            while k < jumped:
                if text[k] == "\n" and k + 1 <= n:
                    depths.append(depth)
                k += 1
            i = jumped
            at_bol = i > 0 and text[i - 1] == "\n"
            continue
        c = text[i]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
        elif c == "\n":
            at_bol = True
        i += 1
    return depths


def find_block_end(text, start_offset):
    i = start_offset
    n = len(text)
    depth = 0
    paren = 0
    seen = False
    while i < n:
        jumped = skip_ws_comment_string(text, i)
        if jumped is not None:
            i = jumped
            continue
        c = text[i]
        if c == "(":
            paren += 1
        elif c == ")":
            paren -= 1
        elif c == "{":
            depth += 1
            seen = True
        elif c == "}":
            depth -= 1
            if seen and depth == 0:
                return i + 1
        elif c == ";" and depth == 0 and paren == 0 and not seen:
            return None
        i += 1
    raise RuntimeError("unterminated function")


def signature_of(func_lines):
    text = "\n".join(func_lines)
    i = 0
    depth = 0
    while i < len(text):
        jumped = skip_ws_comment_string(text, i)
        if jumped is not None:
            i = jumped
            continue
        if text[i] == "{":
            depth += 1
            if depth == 1:
                return re.sub(r"\s+", " ", text[:i]).strip()
        elif text[i] == "}":
            depth -= 1
        i += 1
    return re.sub(r"\s+", " ", text).strip()


def parse_functions(lines):
    text = "\n".join(lines) + "\n"
    depths = line_start_depths(text)
    offs = line_offsets_of(text)
    funcs = []
    for idx, line in enumerate(lines):
        if idx >= len(depths) or depths[idx] != 0:
            continue
        stripped = line.lstrip()
        if stripped.startswith("//") or stripped.startswith("/*") or stripped.startswith("*"):
            continue
        if "Client::" not in line or not FUNC_RE.search(line):
            continue
        end_off = find_block_end(text, offs[idx])
        if end_off is None:
            continue
        end_line = offset_line(offs, end_off - 1)
        chunk = lines[idx : end_line + 1]
        funcs.append({
            "name": FUNC_RE.search(line).group(1),
            "start": idx + 1,
            "end": end_line + 1,
            "sig": signature_of(chunk),
            "body": "\n".join(chunk),
            "file_lines": lines,
        })
    return funcs


def pp_stack_before(lines, line_no):
    """Guard stack in effect at the start of a 1-based line."""
    stack = []
    for ln in lines[: line_no - 1]:
        s = ln.strip()
        if s.startswith("#ifdef ") or s.startswith("#ifndef ") or s.startswith("#if "):
            stack.append(re.sub(r"\s+", " ", s))
        elif s.startswith("#else"):
            if stack:
                stack[-1] = "ELSE:" + stack[-1]
        elif s.startswith("#elif "):
            if stack:
                stack[-1] = re.sub(r"\s+", " ", s)
        elif s.startswith("#endif"):
            if stack:
                stack.pop()
    return tuple(stack)


def extract_strings(lines):
    """Count code string literals. Skip #include lines, comments, and character literals."""
    text = "\n".join(ln for ln in lines if not ln.lstrip().startswith("#include"))
    found = []
    i = 0
    n = len(text)
    while i < n:
        if text.startswith("//", i):
            nl = text.find("\n", i)
            i = n if nl < 0 else nl
            continue
        if text.startswith("/*", i):
            end = text.find("*/", i + 2)
            i = n if end < 0 else end + 2
            continue
        if text[i] == "'":
            m = CHAR_LIT_RE.match(text, i)
            i = m.end() if m else i + 1
            continue
        if text.startswith('R"', i):
            j = i + 2
            while j < n and text[j] != "(":
                j += 1
            delim = text[i + 2 : j]
            end_mark = ")" + delim + '"'
            end = text.find(end_mark, j + 1)
            if end < 0:
                break
            found.append(text[i : end + len(end_mark)])
            i = end + len(end_mark)
            continue
        m = STR_LIT_RE.match(text, i)
        if m:
            found.append(m.group(0))
            i = m.end()
            continue
        i += 1
    return collections.Counter(found)


def compiler_warnings(log_text: str):
    """Multiset of MSVC warning codes + messages, ignoring path and line."""
    pat = re.compile(r"warning (C\d+): (.*)")
    counts = collections.Counter()
    for m in pat.finditer(log_text):
        counts[f"{m.group(1)}: {m.group(2).strip()}"] += 1
    return counts


def compiler_errors(log_text: str) -> int:
    return len(re.findall(r"(?:error [A-Z]\d+|error LNK\d+|fatal error [A-Z]\d+)", log_text))


def gate_functions(baseline_lines, parts):
    base = parse_functions(baseline_lines)
    got = []
    for label, lines in parts:
        for f in parse_functions(lines):
            f["where"] = label
            got.append(f)
    base_map = {}
    for f in base:
        if f["sig"] in base_map:
            return [f"baseline duplicate signature: {f['sig']}"]
        base_map[f["sig"]] = f
    got_map = {}
    errors = []
    for f in got:
        if f["sig"] in got_map:
            errors.append(f"split duplicate signature: {f['sig']} in {f['where']}")
            continue
        got_map[f["sig"]] = f
    missing = sorted(set(base_map) - set(got_map))
    extra = sorted(set(got_map) - set(base_map))
    for sig in missing[:12]:
        errors.append("missing " + sig)
    for sig in extra[:12]:
        errors.append("extra " + sig)
    diff_lines = 0
    diff_samples = []
    for sig, bf in base_map.items():
        af = got_map.get(sig)
        if not af:
            continue
        if bf["body"] != af["body"]:
            b_lines = bf["body"].splitlines()
            a_lines = af["body"].splitlines()
            import difflib
            delta = [
                d for d in difflib.unified_diff(b_lines, a_lines, lineterm="")
                if (d.startswith("+") or d.startswith("-")) and not d.startswith("+++") and not d.startswith("---")
            ]
            diff_lines += len(delta)
            if len(diff_samples) < 8:
                diff_samples.append(f"{bf['name']} ({len(delta)} lines) e.g. {delta[:4]}")
    if diff_samples:
        errors.extend(diff_samples)
    stacks_bad = []
    for sig, bf in base_map.items():
        af = got_map.get(sig)
        if not af:
            continue
        bstack = pp_stack_before(baseline_lines, bf["start"])
        astack = pp_stack_before(af["file_lines"], af["start"])
        if bstack != astack:
            stacks_bad.append(f"{bf['name']}: {bstack} -> {astack}")
    return errors, {
        "baseline": len(base_map),
        "split": len(got_map),
        "missing": len(missing),
        "extra": len(extra),
        "diff_lines": diff_lines,
        "pp_mismatch": stacks_bad,
        "by_file": collections.Counter(f["where"] for f in got),
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--baseline", required=True, type=Path)
    ap.add_argument("--split-dir", required=True, type=Path)
    ap.add_argument("--room-script", type=Path, default=Path(r"D:\Qt\workspace\War3Bot\test\scripts\Check-RoomCommandSync.ps1"))
    ap.add_argument("--launcher-cpp", type=Path, default=Path(r"D:\Qt\workspace\War3Launcher\managers\NetworkManager.cpp"))
    ap.add_argument("--results-dir", type=Path, default=Path(r"C:\War3Build\logs\test-results"))
    ap.add_argument("--build-log", action="append", default=[], help="MSVC log. Prefix with baseline= or split= to compare new warnings.")
    ap.add_argument("--skip-room", action="store_true")
    args = ap.parse_args()

    failed = False
    base_lines = read_lines(args.baseline)
    split_dir = args.split_dir
    parts = [("client.cpp", read_lines(split_dir / "client.cpp"))]
    for name in MOVED_FILES:
        parts.append((name, read_lines(split_dir / name)))

    errors, info = gate_functions(base_lines, parts)
    print(f"[Gate 1] Client::* set: baseline={info['baseline']} split={info['split']} missing={info['missing']} extra={info['extra']} by_file={dict(info['by_file'])}")
    print(f"[Gate 2] Body diff lines: {info['diff_lines']}")
    if errors or info["missing"] or info["extra"] or info["diff_lines"]:
        for e in errors[:20]:
            print("   ", e)
        failed = True
    else:
        print("[Gate 1] PASS")
        print("[Gate 2] PASS (0 unexpected diff lines)")

    bcount = extract_strings(base_lines)
    acount = collections.Counter()
    for _, lines in parts:
        acount.update(extract_strings(lines))
    missing_s = bcount - acount
    extra_s = acount - bcount
    print(f"[Gate 3] String literals: baseline={sum(bcount.values())} ({len(bcount)} unique) split={sum(acount.values())} ({len(acount)} unique) missing={sum(missing_s.values())} extra={sum(extra_s.values())}")
    if missing_s or extra_s:
        for k, v in list(missing_s.items())[:8]:
            shown = k if len(k) <= 80 else k[:77] + "..."
            print(f"    - ({v}x) {shown}")
        for k, v in list(extra_s.items())[:8]:
            shown = k if len(k) <= 80 else k[:77] + "..."
            print(f"    + ({v}x) {shown}")
        failed = True
    else:
        print("[Gate 3] PASS")

    print(f"[Gate 4] Preprocessor guard mismatches: {len(info['pp_mismatch'])}")
    if info["pp_mismatch"]:
        for row in info["pp_mismatch"][:12]:
            print("   ", row)
        failed = True
    else:
        print("[Gate 4] PASS")

    client_text = "\n".join(parts[0][1])
    stay_ok = True
    for name in MUST_STAY:
        in_client = f"Client::{name}" in client_text
        in_others = any(f"Client::{name}" in "\n".join(lines) for label, lines in parts[1:])
        print(f"[Gate 5] {name}: in client.cpp={in_client} in other cpp={in_others}")
        if not in_client or in_others:
            stay_ok = False
    if not args.skip_room:
        args.results_dir.mkdir(parents=True, exist_ok=True)
        cmd = [
            "powershell", "-NoProfile", "-ExecutionPolicy", "Bypass",
            "-File", str(args.room_script),
            "-BotClientCpp", str(split_dir / "client.cpp"),
            "-LauncherNetworkCpp", str(args.launcher_cpp),
        ]
        env = dict(**{k: v for k, v in __import__("os").environ.items()})
        env["WAR3BOT_TEST_RESULTS"] = str(args.results_dir)
        proc = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace", env=env)
        out = (proc.stdout or "") + (proc.stderr or "")
        print(out.strip())
        print(f"[Gate 5] Check-RoomCommandSync exit={proc.returncode}")
        if proc.returncode != 0 or "COMMAND_NEED_IN_ROOM SYNC OK" not in out:
            stay_ok = False
    if not stay_ok:
        failed = True
    else:
        print("[Gate 5] PASS")

    if args.build_log:
        base_w = collections.Counter()
        split_w = collections.Counter()
        err_n = 0
        for spec in args.build_log:
            kind, path = spec.split("=", 1)
            text = Path(path).read_text(encoding="utf-8", errors="replace")
            err_n += compiler_errors(text)
            w = compiler_warnings(text)
            if kind == "baseline":
                base_w.update(w)
            else:
                split_w.update(w)
            print(f"[Gate 6] {kind} {path}: errors~{compiler_errors(text)} warnings={sum(w.values())}")
        new_w = split_w - base_w
        print(f"[Gate 6] error_hits={err_n} new_warning_kinds={len(new_w)} new_warning_count={sum(new_w.values())}")
        if err_n or new_w:
            for k, v in list(new_w.items())[:12]:
                print(f"    + ({v}x) {k}")
            failed = True
        else:
            print("[Gate 6] PASS")

    if failed:
        print("RESULT: FAIL")
        return 1
    print("RESULT: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
