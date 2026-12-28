#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""blittest.py PROGRAM ARGUMENTS... - one of the blitter tests (blitown, blitcmp) in Copperline. ROM, MODEL, NAME, LIMIT as in gfxtest.py; FASTMEM=8M: fast memory for MODEL (without it our code runs in chip memory while the original is in the ROM: no fair speeds), PATCH=1: first our calls into the running library, FILES more files for Test:, ARGS more for the emulator, as real mouse clicks
blittest.py rnd FROM TO [KIND] - blitcmp rnd on eight machines"""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
from fstest import ROM, plain


def one(name, prog, cmd):
    run = "Stack 60000\nFailAt 30\n%sTest:%s >Test:out.txt %s\n" % ("Test:gfxpatch\n" if os.environ.get("PATCH") else "", prog, cmd)
    how = {}
    if os.environ.get("MODEL"):
        m = os.environ["MODEL"].split()
        if m[0] == "A500":                      # its Agnus cannot have 2 MB; with them the machine does not start
            how = dict(cpu=m[1], fpu=False, machine=[('profile = "A4000"', 'profile = "A500"'), ('chip = "2M"\nmotherboard = "8M"\n', 'chip = "1M"\nslow = "512K"\nfast = "%s"\n' % os.environ.get("FASTMEM", "4M"))])
        else: how = dict(cpu=m[1], fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % m[0]), ('motherboard = "8M"\n', 'fast = "%s"\n' % os.environ["FASTMEM"] if os.environ.get("FASTMEM") else "")])
    t = b.boot(os.environ.get("ROM", ROM), "blit-" + os.environ.get("NAME", "") + name, run, [os.path.join(b.OUT, prog), os.path.join(b.OUT, "gfxpatch")] + os.environ.get("FILES", "").split(), 900, prepare=plain, done=("out.txt", "\nended"), limit=int(os.environ.get("LIMIT", 60)), args=os.environ.get("ARGS", "").split(), **how)
    p = os.path.join(t, "out.txt")
    return open(p, encoding="latin1").read() if os.path.exists(p) else "(nothing)\n"


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[0] == "rnd":
        lo, hi = int(a[1]), int(a[2])
        n = max(1, (hi - lo + 7) // 8)
        with cf.ThreadPoolExecutor(8) as ex:
            for r in ex.map(lambda k: one("rnd%d" % ((k - lo) // n), "blitcmp", "rnd %d %d %s" % (k, min(hi, k + n), " ".join(a[3:]))), range(lo, hi, n)):
                print("\n".join(x[:int(os.environ.get("WIDE", 300))] for x in r.strip().split("\n")[-int(os.environ.get("SHOW", 4)):]))
    elif a[0] == "rnd1":  # one machine
        print(one("", "blitcmp", "rnd " + " ".join(a[1:])))
    else:
        print(one(a[0], a[0], " ".join(a[1:])))
