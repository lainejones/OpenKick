#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""busdump.py FILE [IMAGE] - what an exec built with -DBUSDUMP says after an alert. FILE: "seconds data" lines from tests/busseq.py"""
import collections
import sys
V = [collections.Counter() for _ in range(208)]
for l in open(sys.argv[1]):
    d = int(l.split()[1], 16)
    if d >> 16 == d & 0xFFFF and d not in (0, 0xFFFFFFFF) and (d >> 8 & 0xFF) < 208:
        V[d >> 8 & 0xFF][d & 0xFF] += 1
b = [c.most_common(1)[0] if c else (0, 0) for c in V]
L = ["".join("%02x" % x if n > 1 else "??" for x, n in b[i:i + 4]) for i in range(0, 208, 4)]
for t, i, n in (("d0-d7", 0, 8), ("a0-a7", 8, 8), ("stack", 16, 32), ("base, task, memlist, resmodules", 48, 4)):
    print(t)
    for k in range(i, i + n, 8):
        print("   ", *L[k:min(k + 8, i + n)])
