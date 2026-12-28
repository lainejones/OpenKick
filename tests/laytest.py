#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""laytest.py rnd FROM TO [STEPS [KINDS]] - random work on two bitmaps, 3.1's library and ours, compared after every step (eight machines at once; KINDS: 1 simple, 2 smart, 4 super)
laytest.py nomem FROM TO [STEPS] - the same with requests for memory that fail
laytest.py win ROM ROM [STEPS [COUNT]] - tests/laywin.c, windows through intuition, under both ROMs with COUNT seeds: the screen after every step; GFX=1: the second one with gfxpatch
laytest.py show [SCENE...] - tests/laycmp.c in Copperline with 3.1's layers.library and with out/layers.raw: the same scenes, compared. REF=1: only 3.1's."""
import concurrent.futures as cf
import difflib
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
from fstest import ROM, plain

OUT = os.path.join(b.OUT, "layers")


def one(name, cmd, files, limit=100):
    run = "Stack 60000\nFailAt 30\n" + "Test:laycmp >Test:out.txt %s\n" % cmd
    t = b.boot(ROM, "lay-" + name, run, [os.path.join(b.OUT, "laycmp")] + files, 900, prepare=plain, done=("out.txt", "\nended"), limit=int(os.environ.get("LIMIT", limit)))
    p = os.path.join(t, "out.txt")
    return open(p, encoding="latin1").read() if os.path.exists(p) else "(nothing)\n"


def win(i, rom, args, name):
    t = b.boot(rom, "lay-" + name, ("Test:gfxpatch\n" if os.environ.get("GFX") and name[-1] == "1" else "") + "Stack 20000\nTest:laywin >Test:out.txt %s\n" % args, [os.path.join(b.OUT, x) for x in ("laywin", "gfxpatch")], 900, prepare=plain, done=("out.txt", "\nended"), limit=int(os.environ.get("LIMIT", 100)))
    p = os.path.join(t, "out.txt")
    return open(p, encoding="latin1").read() if os.path.exists(p) else "(nothing)\n"


def main():
    a = sys.argv[1:]
    os.makedirs(OUT, exist_ok=True)
    raw = os.path.join(b.OUT, "layers.raw")
    with cf.ThreadPoolExecutor(8) as ex:
        if a[0] == "show":
            s = " ".join(["show"] + a[1:])
            x = ex.submit(one, "rom", "rom " + s, [])
            y = None if os.environ.get("REF") else ex.submit(one, "ours", "Test:layers.raw " + s, [raw])
            open(os.path.join(OUT, "rom.txt"), "w").write(x.result())
            if y:
                open(os.path.join(OUT, "ours.txt"), "w").write(y.result())
                d = [l for l in difflib.unified_diff(x.result().split("\n"), y.result().split("\n"), lineterm="", n=int(os.environ.get("N", 1)))]
                print("\n".join(d[:int(os.environ.get("SHOW", 60))]) or "the same")
        if a[0] == "win":
            steps, count = a[3] if len(a) > 3 else "60", int(a[4]) if len(a) > 4 else 4
            jobs = [[ex.submit(win, i, r, "%d %s%s" % (n * 77 + 5, steps, " s" if os.environ.get("SPEED") else " " + os.environ["DUMP"] if os.environ.get("DUMP") else ""), "win%d%s" % (n, i)) for i, r in enumerate(a[1:3])] for n in range(count)]
            for n, (x, y) in enumerate(jobs):
                x, y = x.result(), y.result()
                d = list(difflib.unified_diff(x.split("\n"), y.split("\n"), lineterm="", n=0))
                print("seed %d: %d lines, %s" % (n, x.count("\n"), "\n".join(d[:12]) or "the same"), x.split("\n")[-4:-1] if os.environ.get("SPEED") or "\nended" not in x else "")
        elif a[0] in ("rnd", "nomem"):
            lo, hi = int(a[1]), int(a[2])
            n = max(1, (hi - lo + 7) // 8)
            jobs = [ex.submit(one, "rnd%d" % i, "Test:layers.raw %s %d %d %s" % (a[0], k, min(hi, k + n), " ".join(a[3:])), [raw]) for i, k in enumerate(range(lo, hi, n))]
            for j in jobs:
                print("\n".join(j.result().strip().split("\n")[-int(os.environ.get("SHOW", 6)):]))
        else:
            print("ended" if "\nended" in x.result() else "NOT FINISHED")


if __name__ == "__main__":
    sys.exit(main())
