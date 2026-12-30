#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""logotest.py ROM [REFERENCE] - out/logocmp in Copperline on 3.1 and on the ROM: paired sprites, sprites of a covered screen, quiet screens on a bitmap with a picture. The CD32's start picture needs all of it."""
import concurrent.futures as cf, difflib, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
from fstest import plain
def run(j):
    n, rom = j; t = b.boot(rom, "logo-" + n, "Test:logocmp >Test:a.txt\nEcho >Test:done x\n", [os.path.join(b.OUT, "logocmp")], 60, prepare=plain, done=("done", "x")); p = os.path.join(t, "a.txt"); return open(p, encoding="latin1").read() if os.path.exists(p) else "nothing\n"
ref = sys.argv[2] if len(sys.argv) > 2 else os.path.join(b.OUT, "..", "roms", "A4000.40.68.rom")
with cf.ThreadPoolExecutor(2) as x: a, o = x.map(run, [("ref", ref), ("our", sys.argv[1])])
d = list(difflib.unified_diff(a.splitlines(), o.splitlines(), "3.1", "ours", n=0, lineterm="")); print("\n".join(l[:260] for l in d)); ok = "end" in a.split() and a == o; print("%d lines, %s" % (len(a.splitlines()), "the same" if ok else "DIFFERENT")); sys.exit(not ok)
