#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""inttest.py rnd FROM TO [KIND...] - out/intcmp in Copperline: 3.1's intuition.library and our calls with the same random input, every kind (draw, object, ic, misc, sys) in a machine of its own.
inttest.py speed | show [SCENE...] | ours [SCENE...] - one machine. ROM, MODEL, FASTMEM, LIMIT: as in blittest.py"""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from blittest import one

if __name__ == "__main__":
    a = sys.argv[1:]
    if a[0] != "rnd":
        print(one("int", "intcmp", " ".join(a)))
        sys.exit()
    kinds = a[3:] or ["draw", "object", "ic", "misc", "sys"]
    bad = 0
    with cf.ThreadPoolExecutor(5) as ex:
        for k, r in zip(kinds, ex.map(lambda k: one("int" + k, "intcmp", "rnd %s %s %s" % (a[1], a[2], k)), kinds)):
            ok = ", 0 differ" in r and "bytes left" not in r
            bad += not ok
            print("%-7s %s" % (k, r.strip().replace("\nended", "") if ok else "WRONG\n" + r[:3000]))
    sys.exit(bad)
