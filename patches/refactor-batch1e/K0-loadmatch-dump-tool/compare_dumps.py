# -*- coding: utf-8 -*-
"""比较两份 loadmatch_dump 输出。任何差异退出码为 1，并打印第一处 JSON 路径。"""
import json
import sys
from pathlib import Path


def walk(a, b, path):
    if type(a) != type(b):
        return path, a, b
    if isinstance(a, dict):
        ak, bk = list(a.keys()), list(b.keys())
        if ak != bk:
            return path + ".keys", ak, bk
        for key in ak:
            found = walk(a[key], b[key], path + "." + key)
            if found:
                return found
        return None
    if isinstance(a, list):
        if len(a) != len(b):
            return path + ".length", len(a), len(b)
        for i, (ai, bi) in enumerate(zip(a, b)):
            found = walk(ai, bi, "%s[%d]" % (path, i))
            if found:
                return found
        return None
    if a != b:
        return path, a, b
    return None


def main():
    if len(sys.argv) != 3:
        print("用法: compare_dumps.py <基线输出> <新输出>", file=sys.stderr)
        return 2
    left = Path(sys.argv[1])
    right = Path(sys.argv[2])
    left_files = sorted(p.name for p in left.glob("*.json"))
    right_files = sorted(p.name for p in right.glob("*.json"))
    if left_files != right_files:
        print("文件集合不同")
        print("  仅基线:", sorted(set(left_files) - set(right_files))[:8])
        print("  仅新输出:", sorted(set(right_files) - set(left_files))[:8])
        return 1
    for name in left_files:
        a = json.loads((left / name).read_text(encoding="utf-8"))
        b = json.loads((right / name).read_text(encoding="utf-8"))
        found = walk(a, b, name)
        if found:
            path, va, vb = found
            print("第一处差异:", path)
            print("  基线:", repr(va)[:300])
            print("  新输出:", repr(vb)[:300])
            return 1
    print("files=%d identical" % len(left_files))
    return 0


if __name__ == "__main__":
    sys.exit(main())
