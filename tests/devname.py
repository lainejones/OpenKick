#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""devname.py ROM... - tests/devname.c in Copperline with a floppy in DF0:, one machine for each ROM; prints the answers. Every ROM must say 11 blocks and "read" four times.
devname.py tools [DRAWER] - DiskRepair and DiskDefrag out of DRAWER (out) on DF0: with the lengths 17, 16, 9, 0 and 200: both must know the drive every time. Pictures of DiskRepair's window, which
must list DF0: with the length 200 too: out/boot/devname-win*.png"""
import concurrent.futures as cf
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
import fstest as f


def one(rom):
    adf = os.path.join(b.OUT, "fs", "DOS1.adf").replace("\\", "/")
    n = "devname-" + "-".join(os.path.abspath(rom).replace("\\", "/").split("/")[-2:]).replace(".rom", "")
    t = b.boot(rom, n, "FailAt 30\nStack 8000\nTest:devname >Test:out.txt\n", [os.path.join(b.OUT, "devname")], 200, done=("out.txt", "ended"), limit=100,
               machine=[("[memory]", '[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = true\n\n[memory]' % adf)])
    q = os.path.join(t, "out.txt")
    return open(q, encoding="latin1").read() if os.path.exists(q) else "(no output)\n"


def tools(drawer, window):
    adf = os.path.join(b.OUT, "tmp", "devname%d.adf" % window)
    os.makedirs(os.path.dirname(adf), exist_ok=True)
    shutil.copy(os.path.join(b.OUT, "fs", "DOS1.adf"), adf)
    run = "FailAt 30\n"
    if window:
        run += "Test:devname 200\nRun >NIL: Test:DiskRepair\n"
    else:
        for n in (17, 16, 9, 0, 200):
            run += 'Test:devname %d\necho >>Test:out.txt "length %d"\nTest:DiskRepair >>Test:out.txt DF0:\necho >>Test:out.txt "rc $RC"\nTest:DiskDefrag >>Test:out.txt DF0:\necho >>Test:out.txt "rc $RC"\n' % (n, n)
        run += 'echo >>Test:out.txt "ended"\n'
    t = b.boot(os.path.join(b.OUT, "..", "roms", "A4000.40.68.rom"), "devname-win" if window else "devname-tools", run, [os.path.join(b.OUT, "devname")] + [os.path.join(drawer, x) for x in ("DiskRepair", "DiskDefrag")],
               40 if window else 900, prepare=f.plain, done=None if window else ("out.txt", "ended"), limit=110,
               machine=[("[memory]", '[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = false\n\n[memory]' % adf.replace("\\", "/"))])
    q = os.path.join(t, "out.txt")
    return open(q, encoding="latin1").read() if os.path.exists(q) else ""


if __name__ == "__main__":
    bad = 0
    if sys.argv[1:2] == ["tools"]:
        d = sys.argv[2] if sys.argv[2:] else b.OUT
        with cf.ThreadPoolExecutor(2) as ex:
            a = list(ex.map(lambda w: tools(d, w), (0, 1)))[0]
        ok = a.count("The disk is in order") == a.count("START begins; nothing was changed") == 5
        print(a + ("ok" if ok else "WRONG"))
        sys.exit(not ok)
    with cf.ThreadPoolExecutor(3) as ex:
        for rom, a in zip(sys.argv[1:], ex.map(one, sys.argv[1:])):
            ok = a.count("blocks a track 11,") == a.count("disk read") == 4
            bad += not ok
            print("### %s: %s\n%s" % (rom, "ok" if ok else "WRONG", a))
    sys.exit(bad > 0)
