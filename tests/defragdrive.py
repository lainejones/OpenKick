#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""defragdrive.py [ref|ours] [KIND...] - out/DiskDefrag on a floppy in the drive of the emulated machine, under 3.1's file system (DF0:) or out/ffs.mod (XX:), on the disks that
`KEEP=1 defragtest.py out/fs/DOS[0-5].adf` leaves in out/defrag: scattered all over, and half done. With something open on the disk it must refuse; then it puts the disk in order, and the file system
lists it, reads it and writes to it. Seconds for listing and reading, before and after. MODEL="A500Plus 68000": the small machine.
The Shell's usual stack; STACK=: another one."""
import concurrent.futures as cf
import os
import re
import shutil
import sys

import boottest as b
import fscheck
import fsmount as m
import fstest as f
from defragtest import look, same

START = """FailAt 30
Stack """ + os.environ.get("STACK", "4096") + """
Copy C:List RAM:List
Copy C:Copy RAM:Copy
Copy Test:fsreal RAM:fsreal
Copy Test:DiskDefrag RAM:DiskDefrag
{mount}
"""
END = """RAM:fsreal >>RAM:o STAMP end
Copy RAM:o Test:out.txt
echo >>Test:out.txt "ended"
"""
LOOK = """RAM:fsreal >>RAM:o STAMP list
RAM:List >Test:list {0}: ALL
RAM:fsreal >>RAM:o STAMP read
RAM:Copy {0}:Many RAM:x ALL QUIET
"""
BEFORE = START + LOOK + """RAM:fsreal >>RAM:o STAMP rest
Assign HELD: {0}:Dir1
RAM:DiskDefrag >Test:held.txt {0}: START
echo >>Test:held.txt "rc $RC"
Assign HELD: REMOVE
RAM:DiskDefrag >Test:look.txt {0}:
""" + END
ORDER = START + """RAM:fsreal >>RAM:o STAMP defrag
RAM:DiskDefrag >Test:run.txt {0}: START
echo >>Test:run.txt "rc $RC"
""" + LOOK + """RAM:fsreal >>RAM:o STAMP rest
echo >{0}:Dir1/new "written afterwards"
Rename {0}:Dir1/new {0}:moved
Wait 8
""" + END


# "List ALL" ends at soft2, a link to nothing; whether Dir1/Sub comes before it depends on where the blocks are
AFTERLINK = re.compile(r'\s*$|TOTAL|Directory "XX:Dir1/Sub"|two  |1 file - ')


def one(job):
    side, what, n, part = job
    ml = os.path.join(b.OUT, "defrag", "%s-%s%d-%s" % job)
    shutil.rmtree(ml, ignore_errors=True)
    os.makedirs(ml)
    adf = os.path.join(ml, "disk.adf")
    shutil.copy(os.path.join(b.OUT, "defrag", "%s-DOS%d.adf" % (what, n)), adf)
    before = look(open(adf, "rb").read(), True)[1]
    how, rom, mach = {}, f.ROM, [("[memory]", '[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = false\n\n[memory]' % adf.replace("\\", "/"))]
    if os.environ.get("MODEL"):
        prof, cpu = os.environ["MODEL"].split()
        mach += [('profile = "A4000"', 'profile = "%s"' % prof), ('motherboard = "8M"\n', "")]
        how, rom = dict(cpu=cpu, fpu=False), os.path.join(b.OUT, "..", "roms", "A2000.40.63.rom")
    open(os.path.join(ml, "mountlist"), "w", newline="\n").write((m.MOUNT % ("FileSystem = Test:ffs.mod\n", -1, n)).replace("Buffers = 10", "Buffers = 30"))
    run = (BEFORE if part == "before" else ORDER).replace("{mount}", "Mount XX: FROM Test:mountlist\nRAM:DiskDefrag >Test:two.txt XX: START\necho >>Test:two.txt \"rc $RC\"\nRAM:fsreal INHIBIT DF0: 1" if side == "ours" else "AddBuffers DF0: 25").replace("{0}", "XX" if side == "ours" else "DF0")
    open(os.path.join(ml, "work"), "w", newline="\n").write(run)
    t = b.boot(rom, "defrag-%s-%s%d-%s" % job, "Execute Test:work\n", [os.path.join(b.OUT, x) for x in ("DiskDefrag", "fsreal", "ffs.mod")] + [os.path.join(ml, x) for x in ("mountlist", "work")], 2400,
               prepare=f.plain, done=("out.txt", "\nended"), limit=int(os.environ.get("LIMIT", "105")), machine=mach, **how)

    def get(x):
        x = os.path.join(t, x)
        return open(x, encoding="latin1").read().replace("\r", "\n") if os.path.exists(x) else "(none)"
    faults, after = look(open(adf, "rb").read(), True)
    bad = []
    if "ended" not in get("out.txt"):
        bad.append("not at the end in time")
    if part == "before":
        if "in use" not in get("held.txt") or "rc 10" not in get("held.txt"):
            bad.append("went on with a drawer in use: " + get("held.txt")[-300:])
        if side == "ours" and ("another drive" not in get("two.txt") or "rc 10" not in get("two.txt")):
            bad.append("mounted twice: " + get("two.txt")[-300:])
    else:
        new = after.pop("/moved", None) or after.pop("moved", None)
        if not new or b"written" not in (new.get("data") or b""):
            bad.append("writing afterwards: %s" % new)
        if "Done." not in get("run.txt") or "rc 0" not in get("run.txt"):
            bad.append("run: " + get("run.txt")[-500:])
    s = [d for d in same(before, after) if not re.match(r"/?Dir1: \['date'\]", d)]
    if faults or s:
        bad.append("disk: %s %s" % (faults[:3], s))
    x = re.findall(r"@(\S+) (\d+)", get("out.txt"))
    times = " ".join("%s %.1f" % (p[0], (int(q[1]) - int(p[1])) / 50) for p, q in zip(x, x[1:]) if p[0] != "rest")
    return job, times, get("run.txt" if part == "order" else "look.txt"), bad, sorted(re.sub(r" (Today|Yesterday|\d\d-\w+-\d\d) .*", "", y) for y in get("list").split("\n") if not AFTERLINK.match(y))


if __name__ == "__main__":
    a = sys.argv[1:]
    sides = [x for x in a if x in ("ref", "ours")] or ["ref", "ours"]
    kinds = [int(x) for x in a if x.isdigit()] or range(6)
    what = os.environ.get("WHAT", "scatter half").split()
    wrong, seen = 0, {}
    with cf.ThreadPoolExecutor(int(os.environ.get("JOBS", "8"))) as ex:
        for job, o, r, bad, listed in ex.map(one, [(s, w, k, p) for s in sides for w in what for k in kinds for p in os.environ.get("PARTS", "before order").split()]):
            if seen.setdefault(job[:3], listed) != listed:
                bad.append("listed otherwise than before")
            wrong += bool(bad)
            print("%-4s %-7s DOS%d %-6s %s | %s%s" % (*job, "WRONG" if bad else "right", o, "".join("\n     " + x for x in bad)))
            if os.environ.get("SHOW"):
                print(r)
    sys.exit(bool(wrong))
