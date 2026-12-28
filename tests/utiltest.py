#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""utiltest.py [ROUNDS] [SECONDS] - tests/utilcmp.c in Copperline (3.1 ROM): our
utility.library for the 68020 and for the 68000 against the original, side by side."""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

ROM = os.path.join(b.OUT, "..", "roms", "A4000.40.68.rom")


def one(cpu):
    f = "utility." + cpu
    t = b.boot(ROM, "utilcmp" + cpu, "Stack 40000\nTest:utilcmp Test:%s %s >Test:out.txt\nEcho done >>Test:out.txt\n" % (f, rounds),
               [os.path.join(b.OUT, "utilcmp"), os.path.join(b.OUT, f)], seconds)
    p = os.path.join(t, "out.txt")
    return open(p, encoding="latin1").read() if os.path.exists(p) else "(no output)\n"


rounds = sys.argv[1] if len(sys.argv) > 1 else "500"
seconds = int(sys.argv[2]) if len(sys.argv) > 2 else 150
with cf.ThreadPoolExecutor(2) as ex:
    res = list(ex.map(one, ("020", "000")))
for cpu, r in zip(("020", "000"), res):
    print("=== " + cpu)
    print(r)
sys.exit(0 if all("FAILED" not in r and "tests the same" in r and "done" in r for r in res) else 1)
