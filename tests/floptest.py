#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""floptest.py ADF BIG ROM... - a floppy with the file big.bin (the same as BIG on the PC) in Copperline (A1200): copied to disk, through RAM: to a second file on the floppy, and
read again. Prints for each ROM whether both copies are right. The ADF itself is not changed."""
import concurrent.futures as cf
import hashlib
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

ADF, BIG = sys.argv[1:3]
R="""FailAt 30
Info >Test:info DF0:
Copy >NIL: DF0:big.bin Test:big.out
Copy >Test:c2 DF0:big.bin RAM:big
Copy >>Test:c2 RAM:big DF0:big2
Delete >NIL: RAM:big
Wait 4
Copy >NIL: DF0:big2 Test:big2.out
Echo "Y" >RAM:y
Echo >Test:done "ended"
"""
def run(r):
    n = "flop-" + os.path.splitext(os.path.basename(r))[0]
    os.makedirs(os.path.join(b.OUT, "exe"), exist_ok=True)
    adf = os.path.abspath(os.path.join(b.OUT, "exe", n + ".adf")).replace("\\", "/")
    shutil.copy(ADF, adf)
    a4 = os.environ.get("MODEL") == "A4000"               # else an A1200: a ROM only starts on its own machine
    machine = [("[memory]", '[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = false\n\n[memory]' % adf)] if a4 else [('profile = "A4000"', 'profile = "A1200"'), ('motherboard = "8M"\n', ""), ("[memory]", '[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = false\n\n[memory]' % adf)]
    t = b.boot(r, n, R, [], 250, done=("done", "ended"), limit=100, cpu="68030" if a4 else "68EC020", fpu=False, machine=machine)

    def get(f):
        f = os.path.join(t, f)
        return hashlib.md5(open(f, "rb").read()).hexdigest() if os.path.exists(f) else ""
    want = hashlib.md5(open(BIG, "rb").read()).hexdigest()
    return r, get("big.out") == want, get("big2.out") == want


if __name__ == "__main__":
    with cf.ThreadPoolExecutor(3) as ex:
        found = list(ex.map(run, sys.argv[3:]))
    for r, one, two in found:
        print("%s: read %s, written and read %s" % (r, "ok" if one else "WRONG", "ok" if two else "WRONG"))
    sys.exit(0 if all(one and two for _, one, two in found) else 1)
