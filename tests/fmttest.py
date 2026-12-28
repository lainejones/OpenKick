#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""fmttest.py ROM... - Format in Copperline (A4000 images): a DD disk full of rubbish formatted completely, then quickly over it, files copied and compared after each. Prints for each ROM
what went wrong."""
import concurrent.futures as cf
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

R = """FailAt 30
Echo >Test:log "full"
SYS:System/Format >>Test:log <Test:cr DRIVE DF0: NAME Full FFS NOICONS
Copy >>Test:log Test:big DF0:big
Wait 4
Copy >>Test:log DF0:big Test:big1
Info >>Test:log DF0:
Echo >>Test:log "quick"
SYS:System/Format >>Test:log <Test:cr DRIVE DF0: NAME Quick FFS NOICONS QUICK
Copy >>Test:log Test:big DF0:big
Wait 4
Copy >>Test:log DF0:big Test:big2
Info >>Test:log DF0:
Echo >Test:done "ended"
"""


def run(r):
    n = "fmt-" + os.path.splitext(os.path.basename(r))[0]
    rnd = random.Random(3)
    adf = os.path.abspath(os.path.join(b.OUT, "exe", n + ".adf")).replace("\\", "/")
    open(adf, "wb").write(rnd.randbytes(901120))
    big = rnd.randbytes(300000)
    for f, d in (("big", big), ("cr", b"\n\n")):
        open(os.path.join(b.OUT, "exe", f), "wb").write(d)
    machine = [("[memory]", '[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = false\n\n[memory]' % adf)]
    t = b.boot(r, n, R, [os.path.join(b.OUT, "exe", f) for f in ("big", "cr")], 250, done=("done", "ended"), limit=110, cpu="68030", fpu=False, machine=machine)

    def right(f):
        f = os.path.join(t, f)
        return os.path.exists(f) and open(f, "rb").read() == big
    log = os.path.join(t, "log")
    return r, right("big1"), right("big2"), open(log, encoding="latin1").read() if os.path.exists(log) else "no log"


if __name__ == "__main__":
    with cf.ThreadPoolExecutor(3) as ex:
        found = list(ex.map(run, sys.argv[1:]))
    for r, one, two, log in found:
        print("%s: full %s, quick %s" % (r, "ok" if one else "WRONG", "ok" if two else "WRONG"))
        if not (one and two):
            print(log[-1500:])
    sys.exit(0 if all(x[1] and x[2] for x in found) else 1)
