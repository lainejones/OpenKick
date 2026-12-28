#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""defraghd.py make KIND FREE [SEED] | run [NAME] | check [NAME] - out/DiskDefrag on a hard disk image of 512,483,328 bytes (a 512 MB CF card: 993 cylinders, 16 heads, 63 sectors) on the emulated A4000's IDE:
one partition CF0: from cylinder 2, filled by defragmake.py, 3.1's own scsi.device and file system. make -> out/defrag/NAME.img (NAME = cfKIND). Needs the amitools in WSL (rdbtool)."""
import os
import re
import shutil
import subprocess
import sys

import boottest as b
import defragmake
import fstest as f
from defragtest import look, same

D = os.path.join(b.OUT, "defrag")
C, CYL = 993, 1008
START, TOTAL = 2 * CYL, (C - 3) * CYL          # the last cylinder stays empty: drives round their size to a geometry of their own
RUN = """FailAt 30
Stack 8000
Copy Test:DiskDefrag RAM:
Copy Test:DiskRepair RAM:
Copy Test:fsreal RAM:
RAM:fsreal >>Test:o STAMP list
List >Test:l1 CF0: ALL
RAM:fsreal >>Test:o STAMP check
RAM:DiskRepair >Test:repair.txt CF0:
RAM:fsreal >>Test:o STAMP defrag
RAM:DiskDefrag >Test:run.txt CF0: START
echo >>Test:run.txt "rc $RC"
RAM:fsreal >>Test:o STAMP list2
List >Test:l2 CF0: ALL
RAM:fsreal >>Test:o STAMP end
echo >CF0:new "written afterwards"
Info >Test:info.txt
Wait 5
echo >>Test:o "*Nended"
"""


def part(img):
    with open(img, "rb") as g:
        g.seek(START * 512)
        return g.read(TOTAL * 512)


def make(kind, free, seed=5):
    name = "cf%d" % kind
    img, p = os.path.join(D, name + ".img"), os.path.join(D, name + ".part")
    defragmake.make(p, kind, TOTAL, free, seed)
    if os.path.exists(img):
        os.remove(img)
    subprocess.run(["wsl", "-e", "bash", "-c", "~/amitools-venv/bin/rdbtool %s.img create chs=%d,16,63 + init + add start=2 end=%d name=CF0 dostype=DOS%d" % (name, C, C - 2, kind)],
                   check=True, cwd=D, env=dict(os.environ, MSYS_NO_PATHCONV="1"))
    with open(img, "r+b") as g:
        g.seek(START * 512)
        g.write(open(p, "rb").read())
    os.remove(p)
    print(name, os.path.getsize(img), "bytes")


def run(name):
    img = os.path.join(D, name + ".img")
    work = os.path.join(D, name + "-run.img")
    shutil.copy(img, work)
    mach = [('motherboard = "8M"', 'motherboard = "64M"'), ("[memory]", '[ide]\nmaster = "%s"\n\n[memory]' % work.replace("\\", "/"))]
    t = b.boot(f.ROM, "defraghd-" + name, RUN, [os.path.join(b.OUT, x) for x in ("DiskDefrag", "DiskRepair", "fsreal")], 7200, prepare=f.plain, args=("--jit", "--cpu-clock", os.environ.get("MHZ", "100")), done=("o", "\nended"), limit=int(os.environ.get("LIMIT", "110")), machine=mach)
    show(name, t)


def show(name, t=None):
    t = t or os.path.join(b.OUT, "boot", "defraghd-" + name, "test")
    for x in ("repair.txt", "run.txt", "info.txt", "o"):
        x = os.path.join(t, x)
        if os.path.exists(x):
            print(re.sub(r"( *\d+ %)+", " ...", open(x, encoding="latin1").read().replace("\r", " ").replace("\x08", "")))
    x = re.findall(r"@(\S+) (\d+)", open(os.path.join(t, "o")).read())
    print("seconds:", *["%s %.1f" % (p[0], (int(q[1]) - int(p[1])) / 50) for p, q in zip(x, x[1:])])
    was, now = look(part(os.path.join(D, name + ".img"))), look(part(os.path.join(D, name + "-run.img")))
    new = now[1].pop("/new", None)
    print("before:", was[0][:3], len(was[1]), "entries; after:", now[0][:3], same(was[1], now[1]) or "the same", "new file" if new else "NO NEW FILE")


if __name__ == "__main__":
    {"make": lambda *a: make(*map(int, a)), "run": lambda n="cf1": run(n), "check": lambda n="cf1": show(n)}[sys.argv[1]](*sys.argv[2:])
