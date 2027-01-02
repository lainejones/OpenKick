#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""srtest.py ROM [A500ROM] - tests/srtest.c (MOVE from SR in a program) on several processors. The A500's ROM for the 68000 and 68010"""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b


def one(a):
    cpu, rom = a
    t = b.boot(rom, "srtest" + cpu, "FailAt 30\nTest:srtest >Test:out.txt\nEcho done >Test:end\n", [os.path.join(b.OUT, "srtest")], 120, cpu=cpu, fpu=cpu in ("68030", "68040"), done=("end", "done"),
               machine=[("[memory]", 'unimplemented = "native"\n\n[memory]')] if cpu == "68060" else [] if cpu[3:] not in ("00", "10") else [('profile = "A4000"', 'profile = "A500Plus"'), ('motherboard = "8M"\n', "")])
    p = os.path.join(t, "out.txt")
    return cpu, open(p, encoding="latin1").read() if os.path.exists(p) else "nothing\n"


if __name__ == "__main__":
    jobs = [(c, sys.argv[1]) for c in ("68030", "68040", "68060")] + [(c, sys.argv[2]) for c in ("68000", "68010") if len(sys.argv) > 2]
    ok = True
    with cf.ThreadPoolExecutor(5) as ex:
        for cpu, x in ex.map(one, jobs):
            good = "\n0 wrong" in x
            ok &= good
            print(cpu, "right" if good else x)
            if os.environ.get("SHOW"):
                print(x)
    sys.exit(not ok)
