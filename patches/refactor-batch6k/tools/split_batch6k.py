#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6k 可重放切分脚本：按函数名锚点将 war3hook_proto_bncs.cpp 拆分为 5 个文件 + war3hook_internal_bncs.h，并更新 CMakeLists.txt。

用法：
  python split_batch6k.py --repo <干净 War3Launcher 目录（core.autocrlf=true）> [--diff-out <输出 diff 路径>]

特点：
  - 不使用硬编码行号，全部按唯一函数名锚点切分；任一锚点缺失或重复匹配即报错退出。
  - `hooker/war3hook_internal_bncs.h` 中的 82 条声明由函数定义行自动生成（去掉 `static `，末尾加 `;`），不手写。
  - 工作区文件严格写入 UTF-8（无 BOM）+ CRLF；在 core.autocrlf=true 的 git 仓库中 `git diff` 产出标准 LF 补丁，
    同时兼容 `git apply` 与 `git apply --cached`。
"""
from __future__ import annotations

import argparse
import re
import subprocess
from pathlib import Path

# 6 个无缝连续锚点：(切片名, 目标文件, 锚点前缀)
ANCHORS = [
    ("core", "war3hook_proto_bncs.cpp", "static void logBNCS_0x00_SID_NULL("),
    ("logon", "war3hook_proto_bncs_logon.cpp", "static void logBNCS_0x1D_SID_LOGONCHALLENGEEX("),
    ("realm", "war3hook_proto_bncs_realm.cpp", "static void logBNCS_0x37_SID_unknown_37("),
    ("auth", "war3hook_proto_bncs_auth.cpp", "static void logBNCS_0x50_SID_AUTH_INFO("),
    ("social", "war3hook_proto_bncs_social.cpp", "static void logBNCS_0x65_SID_FRIENDSLIST("),
    ("dispatcher", "war3hook_proto_bncs.cpp", "std::string logBNCSPacketDetails("),
]

FILE_HEADERS = {
    "war3hook_proto_bncs.cpp": [
        "// war3hook_proto_bncs.cpp —— BNCS (0xFF) 0x00..0x1C（心跳/大厅/聊天/频道/广告）日志解析与分派器",
        "// 由 war3hook_proto.cpp::logBNCSPacketDetails 拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        '#include "war3hook_internal_bncs.h"',
        "",
        "#ifdef ENABLED_LOG",
        "",
    ],
    "war3hook_proto_bncs_logon.cpp": [
        "// war3hook_proto_bncs_logon.cpp —— BNCS (0xFF) 0x1D..0x36（旧版登录/用户数据/天梯/CD-Key/Realm 查询）日志解析",
        "// 由 war3hook_proto_bncs.cpp 按包号拆分；共享声明见 war3hook_internal_bncs.h",
        '#include "war3hook_internal.h"',
        '#include "war3hook_internal_bncs.h"',
        "",
        "#ifdef ENABLED_LOG",
        "",
    ],
    "war3hook_proto_bncs_realm.cpp": [
        "// war3hook_proto_bncs_realm.cpp —— BNCS (0xFF) 0x37..0x4E（LOGONRESPONSE2/LOGONREALMEX/WARCRAFTGENERAL/新闻/Work）日志解析",
        "// 由 war3hook_proto_bncs.cpp 按包号拆分；共享声明见 war3hook_internal_bncs.h",
        '#include "war3hook_internal.h"',
        '#include "war3hook_internal_bncs.h"',
        "",
        "#ifdef ENABLED_LOG",
        "",
    ],
    "war3hook_proto_bncs_auth.cpp": [
        "// war3hook_proto_bncs_auth.cpp —— BNCS (0xFF) 0x50..0x60（AUTH_*/邮箱密码/产品/崩溃报告/Warden）日志解析",
        "// 由 war3hook_proto_bncs.cpp 按包号拆分；共享声明见 war3hook_internal_bncs.h",
        '#include "war3hook_internal.h"',
        '#include "war3hook_internal_bncs.h"',
        "",
        "#ifdef ENABLED_LOG",
        "",
    ],
    "war3hook_proto_bncs_social.cpp": [
        "// war3hook_proto_bncs_social.cpp —— BNCS (0xFF) 0x65..0x81（好友与战队系统）日志解析",
        "// 由 war3hook_proto_bncs.cpp 按包号拆分；共享声明见 war3hook_internal_bncs.h",
        '#include "war3hook_internal.h"',
        '#include "war3hook_internal_bncs.h"',
        "",
        "#ifdef ENABLED_LOG",
        "",
    ],
}

MOVED_GROUP_ORDER = [
    ("war3hook_proto_bncs_logon.cpp", "0x1D..0x36 — war3hook_proto_bncs_logon.cpp"),
    ("war3hook_proto_bncs_realm.cpp", "0x37..0x4E — war3hook_proto_bncs_realm.cpp"),
    ("war3hook_proto_bncs_auth.cpp", "0x50..0x60 — war3hook_proto_bncs_auth.cpp"),
    ("war3hook_proto_bncs_social.cpp", "0x65..0x81 — war3hook_proto_bncs_social.cpp"),
]

NEW_HEADER = "hooker/war3hook_internal_bncs.h"
NEW_CPP_FILES_SORTED = [
    "hooker/war3hook_proto_bncs_auth.cpp",
    "hooker/war3hook_proto_bncs_logon.cpp",
    "hooker/war3hook_proto_bncs_realm.cpp",
    "hooker/war3hook_proto_bncs_social.cpp",
]


def find_unique_anchor(lines: list[str], prefix: str) -> int:
    hits = [i for i, l in enumerate(lines) if l.startswith(prefix)]
    if len(hits) != 1:
        raise SystemExit(f"[ERROR] Anchor {prefix!r} expected 1 match, got {len(hits)}: {[h + 1 for h in hits]}")
    return hits[0]


def write_crlf(path: Path, lines: list[str]) -> None:
    text = "\r\n".join(lines) + "\r\n"
    path.write_bytes(text.encode("utf-8"))


def split_bncs(repo: Path) -> None:
    hooker = repo / "hooker"
    bncs_path = hooker / "war3hook_proto_bncs.cpp"
    if not bncs_path.exists():
        raise SystemExit(f"[ERROR] Not found: {bncs_path}")
    raw = bncs_path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"[ERROR] Input has UTF-8 BOM: {bncs_path}")
    lines = raw.decode("utf-8").splitlines()

    if lines[-1].strip() != "#endif":
        raise SystemExit(f"[ERROR] Expected '#endif' at EOF, got: {lines[-1]!r}")
    body_end = len(lines) - 1  # 去掉末尾的 #endif，由各文件统一补 #endif

    positions = []
    for sname, target, prefix in ANCHORS:
        pos = find_unique_anchor(lines, prefix)
        positions.append((pos, sname, target))
    for k in range(1, len(positions)):
        if positions[k][0] <= positions[k - 1][0]:
            raise SystemExit(f"[ERROR] Anchor order violated: {positions[k-1]} vs {positions[k]}")

    # 切出 6 段
    buckets: dict[str, list[str]] = {fn: list(hdr) for fn, hdr in FILE_HEADERS.items()}
    decls_by_file: dict[str, list[str]] = {fn: [] for fn, _ in MOVED_GROUP_ORDER}

    for idx, (st, sname, target) in enumerate(positions):
        ed = positions[idx + 1][0] if idx + 1 < len(positions) else body_end
        chunk = list(lines[st:ed])
        if target != "war3hook_proto_bncs.cpp":
            # 去掉 static void logBNCS_* 的 static，并自动收集声明
            transformed = []
            for ln in chunk:
                if ln.startswith("static void logBNCS_"):
                    no_static = ln[len("static ") :]
                    transformed.append(no_static)
                    decl = no_static.rstrip()
                    if decl.endswith("{"):
                        decl = decl[:-1].rstrip()
                    decls_by_file[target].append(decl + ";")
                else:
                    transformed.append(ln)
            buckets[target].extend(transformed)
        else:
            buckets[target].extend(chunk)

    # 写出 5 个 .cpp（末尾加 #endif）
    for fname, out_lines in buckets.items():
        # 去掉末尾多余空行再闭合 #endif（保留与原文件一致的紧贴闭合）
        while out_lines and out_lines[-1] == "":
            out_lines.pop()
        out_lines.append("#endif")
        write_crlf(hooker / fname, out_lines)

    # 自动生成 hooker/war3hook_internal_bncs.h
    hdr_lines = [
        "#pragma once",
        "// war3hook_internal_bncs.h —— BNCS (0xFF) 跨文件日志解析函数声明（由 split_batch6k.py 自动生成）",
        "// 由 war3hook_proto_bncs.cpp 按包号拆分；仅供 war3hook_proto_bncs*.cpp 使用",
        '#include "war3hook_internal.h"',
        "",
        "#ifdef ENABLED_LOG",
    ]
    total_decls = 0
    for fn, group_title in MOVED_GROUP_ORDER:
        hdr_lines.append("")
        hdr_lines.append(f"// {group_title} ({len(decls_by_file[fn])} 个)")
        hdr_lines.extend(decls_by_file[fn])
        total_decls += len(decls_by_file[fn])
    hdr_lines.append("")
    hdr_lines.append("#endif")
    write_crlf(hooker / "war3hook_internal_bncs.h", hdr_lines)

    # 更新 CMakeLists.txt
    cm_path = repo / "CMakeLists.txt"
    cm_lines = cm_path.read_bytes().decode("utf-8").splitlines()
    if sum(1 for l in cm_lines if l.strip() == "hooker/war3hook_internal_lobby.h") != 1:
        raise SystemExit("[ERROR] CMakeLists.txt anchor 'hooker/war3hook_internal_lobby.h' not unique")
    if sum(1 for l in cm_lines if l.strip() == "hooker/war3hook_proto_bncs.cpp") != 1:
        raise SystemExit("[ERROR] CMakeLists.txt anchor 'hooker/war3hook_proto_bncs.cpp' not unique")
    existing = set(l.strip() for l in cm_lines)
    for nf in [NEW_HEADER, *NEW_CPP_FILES_SORTED]:
        if nf in existing:
            raise SystemExit(f"[ERROR] CMakeLists.txt already contains {nf}")

    new_cm = []
    for l in cm_lines:
        new_cm.append(l)
        if l.strip() == "hooker/war3hook_internal_lobby.h":
            indent = l[: len(l) - len(l.lstrip())]
            new_cm.append(f"{indent}{NEW_HEADER}")
        elif l.strip() == "hooker/war3hook_proto_bncs.cpp":
            indent = l[: len(l) - len(l.lstrip())]
            for nf in NEW_CPP_FILES_SORTED:
                new_cm.append(f"{indent}{nf}")
    write_crlf(cm_path, new_cm)
    print(f"[OK] Split war3hook_proto_bncs.cpp into 5 files + {NEW_HEADER} ({total_decls} decls) in {repo}")


def export_diff(repo: Path, diff_out: Path) -> None:
    subprocess.run(
        ["git", "-C", str(repo), "add", "-N", NEW_HEADER, *NEW_CPP_FILES_SORTED],
        check=True,
    )
    res = subprocess.run(
        ["git", "-C", str(repo), "diff", "--", "CMakeLists.txt", NEW_HEADER, "hooker/war3hook_proto_bncs.cpp", *NEW_CPP_FILES_SORTED],
        check=True,
        capture_output=True,
    )
    diff_out.parent.mkdir(parents=True, exist_ok=True)
    diff_out.write_bytes(res.stdout)
    print(f"[OK] Exported diff ({len(res.stdout)} bytes, crlf={res.stdout.count(b'\\r\\n')}) -> {diff_out}")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", required=True, help="干净的 War3Launcher 根目录")
    ap.add_argument("--diff-out", default="", help="可选：导出 git diff 到指定路径")
    args = ap.parse_args()
    repo = Path(args.repo)
    split_bncs(repo)
    if args.diff_out:
        export_diff(repo, Path(args.diff_out))


if __name__ == "__main__":
    main()
