#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Batch 6h 可重放切分脚本：按段首注释锚点将 war3hook_jass.cpp 拆分为 4 个文件并更新 CMakeLists.txt。

用法：
  python split_batch6h.py --repo <干净 War3Launcher 目录（core.autocrlf=true）> [--diff-out <输出 diff 路径>]

特点：
  - 不使用硬编码行号，全部 21 个钩子段按唯一段首注释锚点定位；任一锚点缺失或重复匹配即报错退出。
  - 工作区文件严格写入 UTF-8（无 BOM）+ CRLF；在 core.autocrlf=true 的 git 仓库中 `git diff` 产出标准 LF 补丁，
    同时兼容 `git apply` 与 `git apply --cached`。
"""
from __future__ import annotations

import argparse
import re
import subprocess
from pathlib import Path

# 21 个钩子段的唯一段首注释前缀与目标文件归属
SEG_TARGETS = [
    ("GameCameraPropertyGetter", "// GameCameraPropertyGetter Hook 实现", "war3hook_jass.cpp"),
    ("GameJassVariableSetter_1", "// GameJassVariableSetter_1 Hook 实现", "war3hook_jass.cpp"),
    ("GameJassVariableSetter_2", "// GameJassVariableSetter_2 Hook 实现", "war3hook_jass.cpp"),
    ("GameNativeFuncEntryPoint", "// GameNativeFuncEntryPoint Hook 实现", "war3hook_jass.cpp"),
    ("GameGxDeviceCreateResult", "// GameGxDeviceCreateResult Hook 实现", "war3hook_jass.cpp"),
    ("GameStringToHandleRegEnd", "// GameStringToHandleRegEnd Hook 实现", "war3hook_jass_registry.cpp"),
    ("GameSimpleButtonTexture_", "// GameSimpleButtonTexture_ Hook 实现", "war3hook_jass_tooltip.cpp"),
    ("GameShowTooltipMessage_1", "// GameShowTooltipMessage_1 Hook 实现", "war3hook_jass_tooltip.cpp"),
    ("GameShowTooltipMessage_2", "// GameShowTooltipMessage_2 Hook 实现", "war3hook_jass_tooltip.cpp"),
    ("GameShowTooltipMessage_3", "// GameShowTooltipMessage_3 Hook 实现", "war3hook_jass_tooltip.cpp"),
    ("GameShowTooltipMessage_4", "// GameShowTooltipMessage_4 Hook 实现", "war3hook_jass_tooltip.cpp"),
    ("GameShowTooltipMessage_5", "// GameShowTooltipMessage_5 Hook 实现", "war3hook_jass_tooltip.cpp"),
    ("GameShowTooltipMessage_6", "// GameShowTooltipMessage_6 Hook 实现", "war3hook_jass_tooltip.cpp"),
    ("GameShowTooltipMessage_7", "// GameShowTooltipMessage_7 Hook 实现", "war3hook_jass_tooltip.cpp"),
    ("GameShowTooltipMessage_8", "// GameShowTooltipMessage_8 Hook 实现", "war3hook_jass_tooltip.cpp"),
    ("GameHandle2AgentRegistry", "// GameHandle2AgentRegistry Hook 实现", "war3hook_jass_registry.cpp"),
    ("GameCurrentUnitSelection", "// GameCurrentUnitSelection Hook 实现", "war3hook_jass_registry.cpp"),
    ("GameMinimapPreferencePtr", "// GameMinimapPreferencePtr Hook 实现", "war3hook_jass_ping.cpp"),
    ("GameNetCommandAllyPingXY", "// GameNetCommandAllyPingXY：", "war3hook_jass_ping.cpp"),
    ("GamePreferenceWriteValue", "// GamePreferenceWriteValue Hook 实现", "war3hook_jass_ping.cpp"),
    ("GamePlayerPingProcessing", "// GamePlayerPingProcessing Hook 实现", "war3hook_jass_ping.cpp"),
]

FILE_HEADERS = {
    "war3hook_jass.cpp": [
        "// war3hook_jass.cpp —— 相机属性、JASS 变量/原生函数与 GX 设备创建 Hook",
        "// 由 war3hook.cpp 按子系统拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_jass_ping.cpp": [
        "// war3hook_jass_ping.cpp —— 小地图偏好/友军信号、偏好写入与玩家 Ping 处理 Hook",
        "// 由 war3hook_jass.cpp 按钩子拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_jass_registry.cpp": [
        "// war3hook_jass_registry.cpp —— 字符串/句柄/Agent 注册表与当前选中单位 Hook",
        "// 由 war3hook_jass.cpp 按钩子拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
    "war3hook_jass_tooltip.cpp": [
        "// war3hook_jass_tooltip.cpp —— SimpleButton 贴图与 8 处提示框（ShowTooltipMessage_1..8）Hook",
        "// 由 war3hook_jass.cpp 按钩子拆分；共享声明见 war3hook_internal.h",
        '#include "war3hook_internal.h"',
        "",
        "",
    ],
}

NEW_CPP_FILES_SORTED = [
    "hooker/war3hook_jass_ping.cpp",
    "hooker/war3hook_jass_registry.cpp",
    "hooker/war3hook_jass_tooltip.cpp",
]


def find_banner_anchor(lines: list[str], prefix: str) -> int:
    hits = [i for i, l in enumerate(lines) if l.startswith(prefix)]
    if len(hits) != 1:
        raise SystemExit(f"[ERROR] Anchor {prefix!r} expected 1 match, got {len(hits)}: {[h + 1 for h in hits]}")
    idx = hits[0] - 1
    if idx < 0 or not lines[idx].startswith("// ==="):
        raise SystemExit(f"[ERROR] Expected '// ===' banner line above {prefix!r} at L{idx + 1}")
    return idx


def write_crlf(path: Path, lines: list[str]) -> None:
    text = "\r\n".join(lines) + "\r\n"
    path.write_bytes(text.encode("utf-8"))


def split_jass(repo: Path) -> None:
    hooker = repo / "hooker"
    jass_path = hooker / "war3hook_jass.cpp"
    if not jass_path.exists():
        raise SystemExit(f"[ERROR] Not found: {jass_path}")
    raw = jass_path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raise SystemExit(f"[ERROR] Input has UTF-8 BOM: {jass_path}")
    lines = raw.decode("utf-8").splitlines()

    positions = []
    for name, prefix, target in SEG_TARGETS:
        pos = find_banner_anchor(lines, prefix)
        positions.append((pos, name, target))

    # 按实际出现顺序排序，确认全部 21 段覆盖无遗漏
    positions.sort(key=lambda x: x[0])

    buckets: dict[str, list[str]] = {fn: list(hdr) for fn, hdr in FILE_HEADERS.items()}
    for idx, (st, name, target) in enumerate(positions):
        ed = positions[idx + 1][0] if idx + 1 < len(positions) else len(lines)
        buckets[target].extend(lines[st:ed])

    for fname, content_lines in buckets.items():
        write_crlf(hooker / fname, content_lines)

    # 更新 CMakeLists.txt
    cm_path = repo / "CMakeLists.txt"
    cm_lines = cm_path.read_bytes().decode("utf-8").splitlines()
    cm_hits = [i for i, l in enumerate(cm_lines) if l.strip() == "hooker/war3hook_jass.cpp"]
    if len(cm_hits) != 1:
        raise SystemExit(f"[ERROR] CMakeLists.txt anchor 'hooker/war3hook_jass.cpp' matches={len(cm_hits)}")
    existing = set(l.strip() for l in cm_lines)
    for nf in NEW_CPP_FILES_SORTED:
        if nf in existing:
            raise SystemExit(f"[ERROR] CMakeLists.txt already contains {nf}")

    new_cm = []
    for l in cm_lines:
        new_cm.append(l)
        if l.strip() == "hooker/war3hook_jass.cpp":
            indent = l[: len(l) - len(l.lstrip())]
            for nf in NEW_CPP_FILES_SORTED:
                new_cm.append(f"{indent}{nf}")
    write_crlf(cm_path, new_cm)
    print(f"[OK] Split war3hook_jass.cpp (21 segments) into 4 files and updated CMakeLists.txt in {repo}")


def export_diff(repo: Path, diff_out: Path) -> None:
    subprocess.run(
        ["git", "-C", str(repo), "add", "-N", *NEW_CPP_FILES_SORTED],
        check=True,
    )
    res = subprocess.run(
        ["git", "-C", str(repo), "diff", "--", "CMakeLists.txt", "hooker/war3hook_jass.cpp", *NEW_CPP_FILES_SORTED],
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
    split_jass(repo)
    if args.diff_out:
        export_diff(repo, Path(args.diff_out))


if __name__ == "__main__":
    main()
