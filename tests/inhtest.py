#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""inhtest.py ROM [ROM ...] - three PFS3 volumes on one drive (pfs3aio 19.2, Copperline), written to, inhibited and released again and again (tests/inhloop.c). None may hang, and
what was written last must be on the disk 4 s later without anybody asking. COUNT=150 SEEDS=1-8 LANES=8 (a minute). HANDLERS= and out/vol/pfs-*.vol: see fsvol.py (fsvol.py make). docs/timer.md has the story."""
import concurrent.futures as cf
import os
import sys

import boottest as b
import fsvol
import pfscheck

COUNT = int(os.environ.get("COUNT", "150"))
A, Z = (os.environ.get("SEEDS", "1-8") + "-").split("-")[:2]
SEEDS = range(int(A), int(Z or A) + 1)
VOLS = ["pfs-a", "pfs-b", "pfs-c"]


def one(job):
    rom, seed = job
    tag = os.path.splitext(os.path.basename(rom))[0]
    data = {v: open(os.path.join(fsvol.D, v + ".vol"), "rb").read() for v in VOLS}
    get, after, _ = fsvol.boot("inh-%s-%d" % (tag, seed), VOLS, "Test:inhloop >>Test:o %d %d V0: V1: V2:\nWait 4\n" % (COUNT, seed), [os.path.join(b.OUT, "inhloop")],
                               limit=int(os.environ.get("LIMIT", "75")), data=data, rom=rom, seconds=36000)
    o, bad = get("o"), []
    if "\nended" not in o:
        bad.append("HUNG after: " + (o.strip().split("\n") or ["nothing"])[-1])
    elif " 0 failed" not in o:
        bad.append(o.strip()[-300:])
    for v in VOLS if not bad else []:
        faults, tree = pfscheck.check(after[v])
        last = [e.get("data") for p, e in tree.items() if e.get("name") == b"inh9"]
        if faults:
            bad.append("%s: %s" % (v, faults[:3]))
        if last != [b"round %d\n" % COUNT]:
            bad.append("%s: the last file is not on the disk: %s" % (v, last))
    return "%-10s seed %d: %s" % (tag, seed, "; ".join(bad) or "ok, " + [x for x in o.split("\n") if "in all" in x][0])


def main():
    todo = [(r, s) for r in sys.argv[1:] for s in SEEDS]
    fails = 0
    with cf.ThreadPoolExecutor(int(os.environ.get("LANES", "8"))) as ex:
        for x in ex.map(one, todo):
            print(x, flush=True)
            fails += ": ok" not in x
    print("%d of %d passed" % (len(todo) - fails, len(todo)))
    return fails > 0


if __name__ == "__main__":
    sys.exit(main())
