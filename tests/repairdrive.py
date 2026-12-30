#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""repairdrive.py [SEED...] - out/DiskRepair on a floppy in the drive of the emulated machine: check, repair with an undo file, copy, then 3.1 lists the disk. MODEL="A500Plus 68000": the small machine.
The Shell's usual stack; STACK=: another one."""
import concurrent.futures as cf
import os
import random
import sys

import boottest as b
import fscheck
import fstest as f
import repairtest as r

RUN = """FailAt 30
Stack """ + os.environ.get("STACK", "4096") + """
Test:DiskRepair >Test:check.txt DF0:
echo >>Test:check.txt "rc $RC"
Test:DiskRepair >Test:same.txt DF0: REPAIR UNDO=DF0:undo
Test:DiskRepair >Test:none.txt DF0: REPAIR
Test:DiskRepair >Test:repair.txt DF0: REPAIR UNDO=Test:undo %s
Wait 3
List DF0: ALL NOHEAD LFORMAT "%%P%%N %%L" >Test:list.txt
Info DF0: >Test:info.txt
Test:DiskRepair >Test:again.txt DF0:
echo >Test:out.txt "*Nended"
"""


def one(seed):
    kind = seed % 6
    src = open(os.path.join(f.OUT, "DOS%d.adf" % kind), "rb").read()
    objs = {o["key"]: o for p, o in fscheck.check(src)[1].items() if p}
    used = sorted({x for k, o in objs.items() if o["type"] == -3 for x in r.blocks(src, k)} | set(objs) | {880})
    d, rnd = bytearray(src), random.Random(seed)
    story = []
    while len(story) < 3:           # not "flag": 3.1 checks such a disk at once and asks the user about every fault
        x = bytearray(d)
        k, s = r.damage(x, rnd, list(objs), used)
        if k not in (0, 880) and "map" not in s:
            d = x
            story.append(s)
    adf = os.path.join(f.OUT, "repair%d.adf" % seed)
    open(adf, "wb").write(d)
    how, rom, mach = {}, f.ROM, [("[memory]", '[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = false\n\n[memory]' % adf.replace("\\", "/"))]
    if os.environ.get("MODEL"):
        prof, cpu = os.environ["MODEL"].split()
        mach += [('profile = "A4000"', 'profile = "%s"' % prof), ('motherboard = "8M"\n', "")]
        how, rom = dict(cpu=cpu, fpu=False), os.path.join(b.OUT, "..", "roms", "A2000.40.63.rom")
    t = b.boot(rom, "repair%d" % seed, RUN % ("COPY=Test:copy" if seed == 1 else ""), [os.path.join(b.OUT, "DiskRepair")], 900, prepare=f.plain, done=("out.txt", "\nended"), limit=int(os.environ.get("LIMIT", "110")), machine=mach, **how)

    def get(x):
        x = os.path.join(t, x + ".txt")
        return open(x, encoding="latin1").read() if os.path.exists(x) else "(none)"
    faults, tree = fscheck.check(open(adf, "rb").read())
    ok = not faults and "in order" in get("again") and get("list").count("\n") >= (len(tree) - 1 if kind > 3 else len(tree) - 1 - 159)      # 3.1's List ALL leaves out most of the large drawer there, with its own file system too and "another disk" in get("same") and "needs UNDO" in get("none")
    return ok, "DOS%d %d %s: %s; %d entries, 3.1 lists %d\n   check: %s\n   repair: %s\n   again: %s\n   same: %s\n   info: %s" % (kind, seed, story, faults[:3] or "whole", len(tree) - 1, get("list").count("\n"),
        *[get(x).strip().replace("\n", "\n      ")[-900:] for x in ("check", "repair", "again", "same", "info")])


if __name__ == "__main__":
    with cf.ThreadPoolExecutor(int(os.environ.get("JOBS", "6"))) as ex:
        res = list(ex.map(one, [int(x) for x in sys.argv[1:]] or range(1, 7)))
    for ok, t in res:
        print("right" if ok else "WRONG", t if not ok or os.environ.get("SHOW") else t.split("\n")[0])
    sys.exit(not all(ok for ok, _ in res))
