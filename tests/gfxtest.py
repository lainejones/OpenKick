#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""gfxtest.py show [SCENE...] - tests/gfxcmp.c in Copperline: what graphics.library answers. ROM=file: another ROM than 3.1's, MODEL="A500Plus 68030" (with roms/A2000.40.63.rom)
gfxtest.py rnd FROM TO - 3.1's calls against ours, eight machines at once
gfxtest.py speed"""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
from fstest import ROM, plain


def one(name, cmd, files=(), limit=60):
    run = "Stack 60000\nFailAt 30\nTest:gfxcmp >Test:out.txt %s\n" % cmd
    how = {}
    if os.environ.get("MODEL"):
        m = os.environ["MODEL"].split()
        how = dict(cpu=m[1], fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % m[0]), ('motherboard = "8M"\n', "")])
    t = b.boot(os.environ.get("ROM", ROM), "gfx-" + os.environ.get("NAME", name), run, [os.path.join(b.OUT, "gfxcmp")] + list(files), 900, prepare=plain, done=("out.txt", "\nended"), limit=int(os.environ.get("LIMIT", limit)), **how)
    p = os.path.join(t, "out.txt")
    return open(p, encoding="latin1").read() if os.path.exists(p) else "(nothing)\n"


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[0] == "rnd":
        lo, hi = int(a[1]), int(a[2])
        n = max(1, (hi - lo + 7) // 8)
        with cf.ThreadPoolExecutor(8) as ex:
            for r in ex.map(lambda k: one("rnd%d" % ((k - lo) // n), "rnd %d %d" % (k, min(hi, k + n))), range(lo, hi, n)):
                print("\n".join(r.strip().split("\n")[-int(os.environ.get("SHOW", 4)):]))
    else:
        print(one(a[0], " ".join(a)))
