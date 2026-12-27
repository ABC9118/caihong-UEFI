#!/usr/bin/env python3
"""黄金回归 json 字段对账（Python 版 vs C 版）：递归扁平化后逐字段比对。

用法: python3 json_cmp.py <py.json> <c.json>
退出码 0=全字段一致；1=有差异（打印 DIFF 行）。
豁免：out（输出路径/文件名——双跑 py-*/c-* 命名差异=调用口径非语义差异，
      与 gen_combined_ctool.py P3/P3b 对账口径一致）。
"""
import json
import sys

EXEMPT = {"out"}


def flat(d, prefix=""):
    out = {}
    if isinstance(d, dict):
        for k, v in d.items():
            out.update(flat(v, "%s.%s" % (prefix, k) if prefix else k))
    else:
        out[prefix] = d
    return out


def main(a_path, b_path):
    with open(a_path, encoding="utf-8") as f:
        a = json.load(f)
    with open(b_path, encoding="utf-8") as f:
        b = json.load(f)
    fa, fb = flat(a), flat(b)
    keys = sorted(set(fa) | set(fb))
    bad = []
    for k in keys:
        if k in EXEMPT:
            continue
        va, vb = fa.get(k, "<MISSING>"), fb.get(k, "<MISSING>")
        if va != vb:
            bad.append((k, va, vb))
    if bad:
        for k, va, vb in bad:
            print("DIFF %s: py=%r c=%r" % (k, va, vb))
        sys.exit(1)
    print("JSON_MATCH %d fields" % len(keys))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
