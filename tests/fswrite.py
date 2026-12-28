#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""fswrite.py [TYPE...] - out/ffs.mod writes to a (simulated) floppy through trackdisk.device: XX: is DF0: with our file system. 3.1's own commands format it, copy, rename and delete;
then 3.1's file system reads the disk as DF0:, and fscheck.py looks at the image. MODEL="A500Plus 68000": the small machine. FULL=1: with all tracks formatted."""
import concurrent.futures as cf
import os
import shutil
import sys

import boottest as b
import fscheck
import fsmount as m
import fstest as f

RUN = """FailAt 30
Stack 8000
Mount XX: FROM Test:mountlist
echo "1" >>Test:out.txt
SYS:System/Format <NIL: >>Test:out.txt DRIVE XX: NAME Written %s NOICONS %s
echo "2" >>Test:out.txt
MakeDir XX:c
Copy C:[A-L]#? XX:c QUIET CLONE >>Test:out.txt
MakeDir XX:many XX:many/deep
Copy S: XX:many/deep ALL QUIET >>Test:out.txt
Copy Test:mountlist XX:many/list
Filenote XX:many/list "a note"
Protect XX:many/list rwd
Rename XX:c/List XX:many/deep/moved
Copy XX:c/Dir XX:twice QUIET >>Test:out.txt
Copy C:Copy XX:twice QUIET >>Test:out.txt
Delete XX:c/E#? QUIET >>Test:out.txt
echo "one" >XX:lines
echo "two" >>XX:lines
MakeLink XX:link XX:lines HARD
Relabel XX: Renamed
List XX: ALL NOHEAD LFORMAT "%%P%%N %%L %%B %%A %%D %%T %%C" >Test:XX.txt
Info XX: >>Test:out.txt
MakeDir Test:XX Test:DF0
Copy XX: Test:XX ALL QUIET >>Test:out.txt
Wait 4
DiskChange DF0:
Wait 2
List DF0: ALL NOHEAD LFORMAT "%%P%%N %%L %%B %%A %%D %%T %%C" >Test:DF0.txt
Info DF0: >>Test:out.txt
Copy DF0: Test:DF0 ALL QUIET >>Test:out.txt
echo >>Test:out.txt "ended"
"""


def one(n):
    ml = os.path.join(b.OUT, "fs", "w%s" % n)
    os.makedirs(ml, exist_ok=True)
    adf = os.path.join(ml, "disk.adf")
    shutil.copy(os.path.join(f.OUT, "DOS%s.adf" % n), adf)
    how, mach, rom = {}, [("[memory]", '[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = false\n\n[memory]' % adf.replace("\\", "/"))], f.ROM
    if os.environ.get("MODEL"):
        prof, cpu = os.environ["MODEL"].split()
        mach += [('profile = "A4000"', 'profile = "%s"' % prof), ('motherboard = "8M"\n', "")]
        how, rom = dict(cpu=cpu, fpu=False), os.path.join(b.OUT, "..", "roms", "A2000.40.63.rom")
    open(os.path.join(ml, "mountlist"), "w", newline="\n").write(m.MOUNT % ("FileSystem = Test:ffs.mod\n", -1, n))
    kind = (["", "FFS", "INTL", "FFS INTL", "DIRCACHE", "FFS DIRCACHE"])[int(n)]
    t = b.boot(rom, "fswrite%s" % n, RUN % (kind, "" if os.environ.get("FULL") else "QUICK"), [os.path.join(b.OUT, "ffs.mod"), os.path.join(ml, "mountlist")], 1500, prepare=f.plain, done=("out.txt", "\nended"), limit=int(os.environ.get("LIMIT", "110")), machine=mach, **how)

    def get(x):
        x = os.path.join(t, x)
        return open(x, encoding="latin1").read() if os.path.exists(x) else ""

    def tree(d):
        r = {}
        for p, _, fs in os.walk(os.path.join(t, d)):
            for x in (x for x in fs if not x.endswith(".uaem")):
                r[os.path.relpath(os.path.join(p, x), os.path.join(t, d))] = open(os.path.join(p, x), "rb").read()
        return r
    x, y = tree("XX"), tree("DF0")
    p, q = get("XX.txt"), get("DF0.txt").replace("DF0:", "XX:")
    faults = fscheck.check(open(adf, "rb").read())
    ok = p and p == q and x and x == y and not faults[0]
    return ok, "DOS%s: %d lines, 3.1 lists the same %s; %d files, 3.1 reads the same %s; image: %d entries %s\n%s" % (n, p.count("\n"), p == q, len(x), x == y, len(faults[1]), faults[0][:4] or "whole", get("out.txt"))


if __name__ == "__main__":
    with cf.ThreadPoolExecutor(6) as ex:
        r = list(ex.map(one, sys.argv[1:] or list("012345")))
    for ok, t in r:
        print("right" if ok else "WRONG", t)
    sys.exit(not all(ok for ok, t in r))
