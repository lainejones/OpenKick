#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""wbfail.py ROM31 ROM - tests/wbfail.c on both, with Workbenches of several modes and depths in ScreenMode.prefs; says where the outcome differs (-v: shows both).
Not compared: which bitmaps are tried on the way (3.1 now and then asks twice for one in one piece, ours then asks for one plane by plane), and the type a program's own screen has that says it is the Workbench"""
import concurrent.futures as cf
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

MODES = ((0x29000, 640, 256, 8), (0x29000, 640, 256, 4), (0x29004, 640, 512, 8), (0x29000, 720, 300, 5), (0x21000, 640, 256, 3), (0x29000, 640, 256, 2))


def prep(mode, w, h, depth):
    def f(sysd):
        d = b"PRHD" + struct.pack(">I", 6) + bytes(6) + b"SCRM" + struct.pack(">I", 28) + bytes(16) + struct.pack(">IHHHH", mode, w, h, depth, 1)
        form = b"FORM" + struct.pack(">I", 4 + len(d)) + b"PREF" + d
        found = [os.path.join(p, x) for p, _, n in os.walk(sysd) for x in n if x.lower() == "screenmode.prefs"]
        for x in found or [os.path.join(sysd, "Prefs/Env-Archive/Sys/screenmode.prefs")]:
            os.makedirs(os.path.dirname(x), exist_ok=True)
            with open(x, "wb") as o:
                o.write(form)
    return f


def one(a):
    k, rom, i = a
    t = b.boot(rom, "wbfail-%s-%d" % (k, i), "Wait 5\nTest:wbfail >Test:o 99 99 7 4 2 1 0\n", [os.path.join(b.OUT, "wbfail")], 140, prepare=prep(*MODES[i]), done=("o", "ended"))
    p = os.path.join(t, "o")
    return open(p, encoding="latin-1").read() if os.path.exists(p) else "nothing written"


def outcome(text):
    return re.sub(r"flags (\w+)[1f]$", r"flags \1", re.sub(r"(?m)^ .*\n", "", text), flags=re.M).split()


if __name__ == "__main__":
    jobs = [(k, r, i) for i in range(len(MODES)) for k, r in (("31", sys.argv[1]), ("ok", sys.argv[2]))]
    with cf.ThreadPoolExecutor(6) as x:
        res = list(x.map(one, jobs))
    bad = 0
    for i, m in enumerate(MODES):
        a, o = res[2 * i:2 * i + 2]
        same = outcome(a) == outcome(o) and "ended" in a
        bad += not same
        print("%-5s mode %x %dx%dx%d" % ("same" if same else "DIFF", *m))
        if not same and "-v" in sys.argv:
            print("--- 3.1\n" + a + "--- ours\n" + o)
    print(bad, "different")
    sys.exit(bad != 0)
