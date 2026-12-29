#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""aftershow.py FILE - the text that tests/afterdump.c says over the bus. FILE: "seconds data" lines from tests/busseq.py"""
import collections
import sys
V = collections.defaultdict(collections.Counter)
for l in open(sys.argv[1]):
    p = l.split()
    if len(p) == 2 and p[1][0] == "9":
        d = int(p[1], 16)
        V[d >> 16 & 0xFFF][d & 0xFFFF] += 1
top = max((i for i in V if V[i].most_common(1)[0][1] > 1), default=-1)
t = ""
for i in range(top + 1):
    v = V[i].most_common(1)[0][0] if V.get(i) else 0x3F3F
    t += "".join(chr(b) if 32 <= b < 127 or b == 10 else "?" if b else "" for b in (v >> 8, v & 255))
print(t)
