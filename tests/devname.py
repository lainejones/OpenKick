#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""devname.py ROM... - tests/devname.c in Copperline with a floppy in DF0:, one machine for each ROM; prints the answers. Every ROM must say 11 blocks and "read" four times."""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b


def one(rom):
    adf = os.path.join(b.OUT, "fs", "DOS1.adf").replace("\\", "/")
    n = "devname-" + "-".join(os.path.abspath(rom).replace("\\", "/").split("/")[-2:]).replace(".rom", "")
    t = b.boot(rom, n, "FailAt 30\nStack 8000\nTest:devname >Test:out.txt\n", [os.path.join(b.OUT, "devname")], 200, done=("out.txt", "ended"), limit=100,
               machine=[("[memory]", '[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = true\n\n[memory]' % adf)])
    q = os.path.join(t, "out.txt")
    return open(q, encoding="latin1").read() if os.path.exists(q) else "(no output)\n"


if __name__ == "__main__":
    bad = 0
    with cf.ThreadPoolExecutor(3) as ex:
        for rom, a in zip(sys.argv[1:], ex.map(one, sys.argv[1:])):
            ok = a.count("blocks a track 11,") == a.count("disk read") == 4
            bad += not ok
            print("### %s: %s\n%s" % (rom, "ok" if ok else "WRONG", a))
    sys.exit(bad > 0)
