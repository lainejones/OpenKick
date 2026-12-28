#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""fpucmp.py PC.txt AMIGA.txt ... - fpuprog's output compared: units in the last place, worst for each function."""
import struct
import sys


def load(f):
    return open(f, encoding="latin1").read().replace("\r", "").strip().splitlines()


def i64(h):
    v = int(h, 16)
    return v if v < 1 << 63 else (1 << 63) - v


pc = [l for l in load(sys.argv[1])]
rc = 0
for f in sys.argv[2:]:
    am = [l for l in load(f) if not l.startswith("rc=") and l]
    worst, odd = {}, []
    if len(am) != len(pc):
        odd.append("%d lines instead of %d" % (len(am), len(pc)))
    for a, b in zip(pc, am):
        x, y = a.split(), b.split()
        if a == b:
            continue
        if len(x) == len(y) == 3 and x[:2] == y[:2] and len(x[2]) == 16:
            worst[x[0]] = max(worst.get(x[0], 0), abs(i64(x[2]) - i64(y[2])))
        else:
            odd.append("%s / %s" % (a, b))
    bad = {k: v for k, v in worst.items() if v > (64 if k in ("pow", "gauss", "fft") else 4)}
    print("%s: %s  worst: %s" % (f.replace("\\", "/").split("/")[-1], "FAIL " + str(bad) + str(odd[:4]) if bad or odd else "ok", ", ".join("%s %d" % (k, v) for k, v in sorted(worst.items(), key=lambda t: -t[1])[:6]) or "identical"))
    rc |= bool(bad or odd)
sys.exit(rc)
