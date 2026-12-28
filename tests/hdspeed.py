#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""hdspeed.py REFERENCE.rom OURS.rom - tests/hdfill.c on the emulated IDE disk under two ROMs: seconds, and how many requests of which kind the disk gets for each part of the work (the emulated disk is
faster than a real one, the number of requests is the same). the two differ in the file system only. DRIVE=DH1 (DOS\\3), BUFFERS=0 more. Needs out/hd/first.img (hdtest.py). Requests: out/boot/hdspeed-*/test/spy."""
import collections
import concurrent.futures as cf
import os
import re
import shutil
import sys

import boottest as b
import hdtest as h

DRIVE = os.environ.get("DRIVE", "DH1")
RUN = """FailAt 30
Stack 20000
AddBuffers %s: %s
AddBuffers %s: >Test:buffers
IF EXISTS Test:morec
Test:morec >Test:morec.txt %s:
EndIF
Copy Test:fsreal RAM:fsreal
Copy Test:hdfill RAM:hdfill
List >NIL: %s:
Run >NIL: <NIL: RAM:fsreal SPY RAM:spy scsi.device
Wait 2
RAM:hdfill >RAM:o %s: 8
Wait 3
Break `Status COMMAND RAM:fsreal` C
Wait 2
Copy RAM:spy Test:spy
Copy RAM:o Test:o
""" % (DRIVE, os.environ.get("BUFFERS", "0"), DRIVE, DRIVE, DRIVE, DRIVE)


def one(rom):
    name = os.path.basename(rom)[:-4]
    img = os.path.join(h.D, "speed-%s.img" % name)
    shutil.copy(os.path.join(h.D, "first.img"), img)
    t = b.boot(rom, "hdspeed-" + name, RUN, [os.path.join(b.OUT, x) for x in ("fsreal", "hdfill")] + os.environ.get("MORE", "").split(), 3600, prepare=h.prep, machine=h.machine(img, True), args=("--cpu-clock", "50"), done=("o", "\nended", 1), limit=110)
    read = lambda x: open(os.path.join(t, x), encoding="latin1").read() if os.path.exists(os.path.join(t, x)) else ""
    o, spy = read("o"), [list(map(int, l.split())) for l in read("spy").split("\n") if l.count(" ") == 3]
    faults = h.look(open(img, "rb").read()[h.PARTS[DRIVE][0] * h.CYL * 512:(h.PARTS[DRIVE][1] + 1) * h.CYL * 512])[0]
    os.remove(img)
    return name, read("buffers").strip(), o, spy, faults


def main():
    with cf.ThreadPoolExecutor(2) as ex:
        res = list(ex.map(one, sys.argv[1:3]))
    bad = 0
    for name, bufs, o, spy, faults in res:
        print("== %s, %s; %s; disk %s" % (name, bufs, (o.strip().split("\n") or ["nothing"])[-1], faults[:3] or "whole"))
        bad += bool(faults) or "ended, 0 wrong" not in o
        at = 0
        for text, ticks in re.findall(r"^(\S.*?) +(\d+)$", o, re.M):
            end = at + int(ticks) * 20
            now = [s for s in spy if at <= s[0] < end and s[1] in (2, 3)]
            c = collections.Counter(s[1] for s in now)
            n = collections.Counter({k: sum(s[3] for s in now if s[1] == k) for k in (2, 3)})
            size = collections.Counter(s[3] for s in now if s[1] == 3)
            print("  %-34s %6.1f s  read %5d (%6d blocks)  write %5d (%6d)  %s" % (text, int(ticks) / 50, c[2], n[2], c[3], n[3], " ".join("%dx%d" % (k, x) for x, k in size.most_common(5))))
            at = end
    return bad


if __name__ == "__main__":
    sys.exit(main())
