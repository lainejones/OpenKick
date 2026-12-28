#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""fsmount.py [TYPE...] - out/ffs.mod as a real device under 3.1: a floppy of tests/fstest.py make in DF0:, mounted a second time as XX: with our file system.
List and Copy must give the same from both. MODEL="A500Plus 68000": the small machine. REF=1: XX: with 3.1's file system, too."""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
import fstest as f

MOUNT = """XX:
  %s  Device = trackdisk.device
  Unit = 0
  Flags = 0
  Surfaces = 2
  BlocksPerTrack = 11
  Reserved = 2
  Interleave = 0
  LowCyl = 0 ; HighCyl = 79
  Buffers = 10
  BufMemType = 3
  StackSize = 2000
  Priority = 5
  GlobVec = %d
  DosType = 0x444F530%s
  Mount = 1
#
"""
RUN = """FailAt 30
Stack 8000
Mount XX: FROM Test:mountlist
%s
echo >>Test:out.txt "ended"
"""
ONE = """List {0}: ALL NOHEAD LFORMAT "%P%N %L %B %A %D %T %C" >Test:{0}.txt
Info {0}: >>Test:out.txt
MakeDir Test:{0}
Copy {0}:size#? Test:{0} QUIET >>Test:out.txt
Copy {0}:Many Test:{0} QUIET >>Test:out.txt
Copy {0}:harddir/two Test:{0} QUIET >>Test:out.txt
Type {0}:soft1 HEX >Test:{0}s.txt
"""


def one(n):
    adf = os.path.join(f.OUT, "DOS%s.adf" % n)
    how = {}
    m = [("[memory]", '[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = true\n\n[memory]' % adf.replace("\\", "/"))]
    rom = f.ROM
    if os.environ.get("MODEL"):
        prof, cpu = os.environ["MODEL"].split()
        m += [('profile = "A4000"', 'profile = "%s"' % prof), ('motherboard = "8M"\n', "")]
        how = dict(cpu=cpu, fpu=False)
        rom = os.path.join(b.OUT, "..", "roms", "A2000.40.63.rom")
    ml = os.path.join(b.OUT, "fs", "m%s" % n)
    os.makedirs(ml, exist_ok=True)
    open(os.path.join(ml, "mountlist"), "w", newline="\n").write(MOUNT % ("" if os.environ.get("REF") else "FileSystem = Test:ffs.mod\n", 0 if int(n) & 1 else -1, n))
    t = b.boot(rom, "fsmount%s" % n, RUN % (ONE.format("XX") + ONE.format("DF0")), [os.path.join(b.OUT, "ffs.mod"), os.path.join(ml, "mountlist")], 900, prepare=f.plain, done=("out.txt", "\nended"), limit=100, machine=m, **how)

    def get(x):
        x = os.path.join(t, x)
        return open(x, encoding="latin1").read() if os.path.exists(x) else None
    a, c = get("XX.txt"), get("DF0.txt")

    def tree(d):
        r = {}
        for p, _, fs in os.walk(os.path.join(t, d)):
            for x in fs:
                r[os.path.relpath(os.path.join(p, x), os.path.join(t, d))] = open(os.path.join(p, x), "rb").read()
        return r
    x, y = tree("XX"), tree("DF0")
    ok = a and a == c.replace("DF0:", "XX:") and x == y and x and get("XXs.txt") == get("DF0s.txt")
    return ok, "DOS%s: list %s lines, same %s; %d and %d files copied, same %s\n%s" % (n, a and a.count("\n"), a == (c or "").replace("DF0:", "XX:"), len(x), len(y), x == y, get("out.txt"))


if __name__ == "__main__":
    with cf.ThreadPoolExecutor(6) as ex:
        r = list(ex.map(one, sys.argv[1:] or list("012345")))
    for ok, t in r:
        print("right" if ok else "WRONG", t)
    sys.exit(not all(ok for ok, t in r))
