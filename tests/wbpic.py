#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""wbpic.py THEIRS OURS [X Y W H] - two screens saved by `wbspy PIC': where they differ (the memory numbers in the title bar are left out), or a part of both as text"""
import sys

def pic(p):
    d = open(p, "rb").read()
    w, h = int.from_bytes(d[:2], "big"), int.from_bytes(d[2:4], "big")
    return w, h, [d[4 + y * w:4 + (y + 1) * w] for y in range(h)]

w, h, a = pic(sys.argv[1])
b = pic(sys.argv[2])[2]
if len(sys.argv) > 3:
    x, y, n, m = map(int, sys.argv[3:7])
    for r in range(y, y + m):
        print("%3d %s | %s" % (r, *("".join(".#o*XO+-"[c & 7] for c in p[r][x:x + n]) for p in (a, b))))
    raise SystemExit
bad = {(x // 16, y // 8) for y in range(11, h) for x in range(w) if a[y][x] != b[y][x]}
n = sum(a[y][x] != b[y][x] for y in range(11, h) for x in range(w))
rows = {}
for x, y in bad:
    rows.setdefault(y * 8, []).append(x * 16)
print(n, "pixels differ", {y: (min(v), max(v) + 15) for y, v in sorted(rows.items())} if n else "")
