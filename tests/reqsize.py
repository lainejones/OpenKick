#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""reqsize.py 3.1.rom OURS.rom - tests/reqsize.c on both: requesters in 17 screen modes. MONITORS: a drawer with the monitor files of 3.1 (Storage/Monitors), not ours to pass on; without it the usual modes only.
Known: when a requester is wider than the screen, 3.1's ground pattern goes on past the edge; ours ends with the window"""
import concurrent.futures as cf, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

M = [os.path.join(os.environ["MONITORS"], n) for n in ("DblPAL", "VGAOnly", "Multiscan", "Euro72", "Super72", "Euro36")] if os.environ.get("MONITORS") else []


def go(j):
    t = b.boot(j[1], "reqsize%d" % j[0], "FailAt 30\nStack 20000\n" + "".join("Test:%s\n" % os.path.basename(m) for m in M) + "Wait 1\nTest:reqsize >Test:o\nEcho >>Test:o finished\n", M + [os.path.join(b.OUT, "reqsize")], 60, done=("o", "finished"), limit=60)
    # not compared: the text object's own size (3.1 fills it in)
    return [re.sub(r" \(\d+,\d+ \d+x\d+ d-1\)$", "", l.strip()) for l in open(os.path.join(t, "o"), encoding="latin1") if "case" in l or "no screen" in l]


with cf.ThreadPoolExecutor(2) as e:
    x, y = e.map(go, enumerate(sys.argv[1:3]))
d = [(p, q) for p, q in zip(x, y) if p != q]
for p, q in d:
    print("3.1 ", p); print("ours", q)
print("%d and %d lines, %d differ" % (len(x), len(y), len(d)))
