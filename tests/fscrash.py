#!/usr/bin/env python3
"""The power fails: the disk as it was after so many writes of a random run (tests/fscmp.c, "snap") is given to the file system again, which has to repair it.

  fscrash.py [ref] [TYPE...] [@SEED] [SNAP...]     counts how many disks are whole after it. ref: with 3.1 instead of ours
  fscrash.py back [TYPE...]                        3.1 reads disks that ours has written (out/boot/fs-ours-..., from fstest.py): the same as ours reads
"""
import concurrent.futures as cf
import os
import shutil
import sys

import fscheck
import fstest as f

BOOT = os.path.join(f.b.OUT, "boot")


def crash(side, n, seed, k):
    src = os.path.join(f.OUT, "DOS%s.adf" % n)
    t, o = f.one(side, src, ["w", "snap", str(k), "rndw", str(seed), "save"], "snap%s-%s" % (seed, k))
    cut = os.path.join(f.OUT, "cut-%s-%s-%s-%s.adf" % (side, n, seed, k))
    if "\nended" not in o or not os.path.exists(os.path.join(t, "after.adf")):
        return n, k, ["first run did not finish"], [], ""
    shutil.copy(os.path.join(t, "after.adf"), cut)
    before = fscheck.check(open(cut, "rb").read())[0]
    t, o = f.one(side, cut, ["w", "walk", "info", "save"], "again")
    if "\nended" not in o:
        return n, k, before, ["second run did not finish"], o
    return n, k, before, fscheck.check(open(os.path.join(t, "after.adf"), "rb").read())[0], o


def main():
    a = sys.argv[1:]
    side = "ref" if a[:1] == ["ref"] else "ours"
    a = [x for x in a if x != "ref"]
    bad = 0
    with cf.ThreadPoolExecutor(8) as ex:
        if a[:1] == ["back"]:
            jobs = []
            for n in a[1:] or "012345":
                for d in sorted(os.listdir(BOOT)):
                    p = os.path.join(BOOT, d, "test", "after.adf")
                    if d.startswith("fs-ours-DOS%s.adf-" % n) and "snap" not in d and os.path.exists(p):
                        to = os.path.join(f.OUT, "back-" + d.split("-")[-1] + n + ".adf")
                        shutil.copy(p, to)
                        jobs.append((d, to))
            jobs = [j for j in jobs if any(x in j[0] for x in ("files", "dirs", "links", "attrs", "rndw", "label", "full"))]
            ours = {j: ex.submit(f.one, "ours", j[1], ["w", "walk", "info", "read"], "bo") for j in jobs}
            ref = {j: ex.submit(f.one, "ref", j[1], ["w", "walk", "info", "read"], "br") for j in jobs}
            for j in jobs:
                p, q = f.known(ref[j].result()[1]), f.known(ours[j].result()[1])
                ok = p == q and "\nended" in p
                bad += not ok
                print("%-28s %5d lines  %s" % (j[0], p.count("\n"), "the same" if ok else "DIFFERENT"), flush=True)
            return 1 if bad else 0
        types = [x for x in a if len(x) == 1 and x in "012345"] or ["1"]
        seed = ([x[1:] for x in a if x[0] == "@"] or ["1"])[0]
        snaps = [x for x in a if x[0] != "@" and len(x) > 1] or [str(x) for x in range(10, 170, 20)]
        for n, k, before, after, o in ex.map(lambda j: crash(side, j[0], seed, j[1]), [(n, k) for n in types for k in snaps]):
            bad += bool(after)
            print("DOS%s after write %-4s %s -> %s" % (n, k, "; ".join(x[:80] for x in before[:3]) or "whole", "; ".join(x[:90] for x in after[:3]) or "whole"), flush=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
