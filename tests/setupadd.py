#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""setupadd.py [NAME ...] - DiskSetup's own windows for one partition, on an empty drive of 3 GB and a screen of 640x512.
pfs: Add with PFS3 must get blocks of 512 bytes and be formatted. end: an End typed without Return counts, and the block size follows it.
edit: after pfs, Bootable off; then another name. The table is compared; in the pictures, out/shots/add-NAME-N.png, only the last (the name) asks for a restart.
Needs the PC's build, out/pc/a/host/amipart. DISKSETUP=file tests another build."""
import os
import subprocess
import sys

import bigtest
import setupmbr as m
import setuptest as s

START = 40.0            # the window has to be open by then, also on a busy PC
OPEN = [(200, 207, 2), (200, 339, 6), (200, 250, 2), (130, 295, 7)]
ADD, OK, OK2, EDIT = (189, 373, 5), (187, 357, 3), (187, 333, 3), [(200, 285, 2), (248, 373, 5)]
WRITE = [(548, 373, 4), "shot", (58, 88, 12), "shot"]
PFS = [ADD, *[(450, 252, 1.5)] * 5, "shot", OK, *WRITE]
CASES = {
    "pfs": (PFS, (b"DH0", 1, 6240, 1, b"PFS\3", 1), b"PFS\1"),
    "end": ([ADD, (600, 207, 2), "clear", "=1000", "shot", OK, *WRITE], (b"DH0", 1, 1000, 1, b"DOS\1", 1), b"DOS\1"),
    "edit": ([*PFS, (311, 78, 4), *EDIT, (394, 303, 2), OK2, *WRITE, *EDIT, (450, 213, 2), "clear", "=WORK", OK2, *WRITE],
             (b"WORK", 1, 6240, 1, b"PFS\3", 0), b"PFS\1"),
}


def run(name):
    steps, want, first = CASES[name]
    img = os.path.join(s.D, "add-%s.img" % name)
    bigtest.sparse(img, 3 << 30)
    # PREPARE puts the PFS3 that is in the program into the table; ADDFS without FILE= enters only its name
    pc = "for a in 'PREPARE TYPE=PFS3 WORKSIZE=0 FORCE' 'DELPART NAME=DH0 FORCE'; do out/pc/a/host/amipart IMAGE=out/setup/add-%s.img $a || exit 1; done" % name
    subprocess.run(["wsl", "-e", "bash", "-c", pc], check=True, cwd=os.path.join(m.b.OUT, ".."), stdout=subprocess.DEVNULL, env=dict(os.environ, MSYS_NO_PATHCONV="1"))
    a, t, n = [], START, 0
    for c in OPEN + steps:
        if c == "shot":
            a += ["--screenshot-after", str(t), os.path.join(m.O, "add-%s-%d.png" % (name, n))]
            n, t = n + 1, t + 1
        elif c == "clear":
            a += ["--key-after", str(t), "rami", "500", "--press-after", str(t + .2), "x"]
            t += 1
        elif c[0] == "=":
            a += ["--type-after", str(t), c[1:]]
            t += 2
        else:
            a += ["--mouse-to-after", str(t), str(c[0]), str(c[1]), "--click-after", str(t + 1), "left", "80"]
            t += c[2]
    m.boot("add-" + name, img, "Run >NIL: Test:pubscr 640 512\nC:Wait 2\nTest:DiskSetup >Test:o\n", t + 2, a)
    with open(img, "rb") as x:
        d = x.read(1009 * 512)
    os.remove(img)

    def l(o):
        return int.from_bytes(d[o:o + 4], "big")
    got = [(d[o + 37:o + 37 + d[o + 36]], l(o + 164), l(o + 168), l(o + 144), d[o + 192:o + 196], l(o + 20)) for o in range(0, 1008 * 512, 512) if d[o:o + 4] == b"PART"]
    return got == [want] and d[1008 * 512:1008 * 512 + 4] == first, got


if __name__ == "__main__":
    os.makedirs(m.O, exist_ok=True)
    os.makedirs(s.D, exist_ok=True)
    good = True
    for n in sys.argv[1:] or CASES:
        ok, what = run(n)
        good &= ok
        print(n, what, "ok" if ok else "FAIL")
    sys.exit(not good)
