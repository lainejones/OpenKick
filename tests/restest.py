#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""restest.py 3.1.rom [OURS.rom ...] - tests/rescmp.c (or PROG="ciacmp abdkmw") under each ROM in Copperline, the lines that differ from the first one's. MODEL, CPU: another machine (A500Plus 68000, A1200 68EC020)"""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b


PROG = os.environ.get("PROG", "rescmp")


def run(rom):
    how = dict(machine=[('profile = "A4000"', 'profile = "A4000"\nbattmem = ""')])         # not the battery memory in the user's file
    if os.environ.get("MODEL"):
        how = dict(cpu=os.environ["CPU"], fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % os.environ["MODEL"]), ('motherboard = "8M"\n', "")])
    if os.environ.get("DRIVES"):                # so many floppy drives
        how.setdefault("machine", []).append(("[memory]", "[floppy]\ndrives = %s\n\n[memory]" % os.environ["DRIVES"]))
    t = b.boot(rom, PROG.replace(" ", "") + "-" + os.environ.get("DRIVES", "") + os.environ.get("CPU", "") + os.path.basename(rom)[:-4], "Stack 20000\nTest:%s >Test:out %s\n" % tuple((PROG.split() + [""])[:2]), [os.path.join(b.OUT, PROG.split()[0])], 100, done=("out", "\nended"), limit=80, **how)
    p = os.path.join(t, "out")
    return open(p, encoding="latin1").read().splitlines() if os.path.exists(p) else []


with cf.ThreadPoolExecutor(6) as ex:
    got = list(ex.map(run, sys.argv[1:]))
if len(got) == 1:
    print("\n".join(got[0]))
bad = 0
for name, x in zip(sys.argv[2:], got[1:]):
    d = [(p, q) for p, q in zip(got[0], x) if p != q]
    ok = "ended" in x and len(x) == len(got[0])
    bad += not ok
    print("%s: %d lines, %s, %d differ" % (name, len(x), "all there" if ok else "NOT THE SAME NUMBER", len(d)))
    for p, q in d:
        print("  3.1  " + p + "\n  ours " + q)
sys.exit(bad)
