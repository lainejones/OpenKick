#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""setupquick.py [NAME ...] - Quick Setup of DiskSetup's window for one drive: an empty drive of 3 GB, a screen of 640 x 512 (tests/pubscr.c).
quick, ours-quick: one click (3.1's ROM and OpenKick's) gives one bootable FFS partition below 2 GB, formatted and mounted: Info shows it, a file is written to it.
limit: ADDPART and CHECK on a drive of 10 GB warn of a boot partition that ends beyond 4 GB (PFS3: 7.87 GB), and only then.
mac-cancel, mac-erase, ours-mac-erase: a drive that starts like a Macintosh's is asked about first; Cancel leaves it as it was, Erase goes on as with an empty one.
have: a drive with partitions has no such button; a click where it would be changes nothing. Pictures, to be looked at: out/shots/quick-NAME-N.png"""
import hashlib
import os
import shutil
import sys

import bigtest
import boottest as b
import fstest as f
import setupcase
import setupmbr as m
import setuptest as s

START = 40.0
OPEN = [(200, 207, 2), (200, 339, 6), (200, 250, 2), (130, 295, 8)]     # scsi.device, Select, unit 0, Select: as in setupadd.py
QUICK, OK = (80, 351, 25), (312, 78, 4)
ERASE, CANCEL = (57, 95, 25), (447, 95, 4)     # of the question


def front(img):
    with open(img, "rb") as x:
        return hashlib.md5(x.read(8 << 20)).digest()


def parts(img):
    with open(img, "rb") as x:
        d = x.read(1009 * 512)

    def l(o):
        return int.from_bytes(d[o:o + 4], "big")
    return [(d[o + 37:o + 37 + d[o + 36]], l(o + 164), l(o + 168), d[o + 192:o + 196], l(o + 20)) for o in range(0, 1008 * 512, 512) if d[o:o + 4] == b"PART"]


LIMIT = [("DOS3", 8322, " BOOTABLE", True), ("DOS3", 8321, " BOOTABLE", False), ("DOS3", 9000, "", False), ("PFS3", 16382, " BOOTABLE", False), ("PFS3", 16383, " BOOTABLE", True)]


def limit():
    """by 3.1's ROM; the drive has 1008 blocks to a cylinder"""
    img = os.path.join(s.D, "quick-limit.img")
    bigtest.sparse(img, 10 << 30)
    x = "FailAt 30\nStack 8000\n"
    for i, (typ, hi, boot, _) in enumerate(LIMIT):
        for k, c in enumerate(("INIT=NEW FORCE", "ADDPART NAME=DH0 LOW=2 HIGH=%d TYPE=%s%s FORCE" % (hi, typ, boot), "CHECK")):
            x += "Test:DiskSetup >Test:l%d%d DEV=scsi.device:0 %s\n" % (i, k, c)
    mach = dict(s.A4000)
    mach["machine"] = mach["machine"] + [("[memory]", '[ide]\nmaster = "%s"\n\n[memory]' % img.replace("\\", "/"))]
    d = b.boot(s.R31, "quick-limit", x + 'echo >Test:end "ended"\n', [m.EXE], 100, prepare=f.plain, args=("--jit", "--cpu-clock", "100"), done=("end", "ended"), **mach)
    os.remove(img)

    def got(i, k):
        p = os.path.join(d, "l%d%d" % (i, k))
        return open(p, "rb").read().decode("latin-1") if os.path.exists(p) else ""
    r = [("is bootable, but" in got(i, 1), "WARN: bootable past" in got(i, 2)) for i in range(len(LIMIT))]
    return r == [(w, w) for *_, w in LIMIT] and all(got(i, 2) for i in range(len(LIMIT))), r


def run(name):
    if name == "limit":
        return limit()
    img = os.path.join(s.D, "quick-%s.img" % name)
    if name == "have":
        shutil.copy(setupcase.make_five(), img)
    else:
        bigtest.sparse(img, 3 << 30)
    if "mac" in name:
        with open(img, "r+b") as x:
            x.write(b"ER\2\0".ljust(512, b"\0") + 2 * b"PM\0\0\0\0\0\2".ljust(512, b"\0"))
    was, head, a, t, n = parts(img), front(img), [], START, 0
    ask = [CANCEL if "cancel" in name else ERASE, "shot"] if "mac" in name else []
    for c in OPEN + ["shot", QUICK, "shot", *ask, OK, "shot", OK, "shot"]:
        if c == "shot":
            a += ["--screenshot-after", str(t), os.path.join(m.O, "quick-%s-%d.png" % (name, n))]
            n, t = n + 1, t + 1
        else:
            a += ["--mouse-to-after", str(t), str(c[0]), str(c[1]), "--click-after", str(t + 1), "left", "80"]
            t += c[2]
    script = "FailAt 30\nStack 8000\nRun >NIL: Test:pubscr 640 512\nC:Wait 2\nRun >NIL: Test:DiskSetup >Test:o\nC:Wait %d\n%s" % (t, "" if name == "have" or "cancel" in name else "C:Info >Test:info\nCopy C:Copy DH0:\nCopy DH0:Copy Test:back\n")
    mach = dict(s.A4000)
    mach["machine"] = mach["machine"] + [("[memory]", '[ide]\nmaster = "%s"\n\n[memory]' % img.replace("\\", "/"))]
    d = b.boot(s.OURS if name.startswith("ours") else s.R31, "quick-" + name, script, [m.EXE, os.path.join(b.OUT, "pubscr")], t + 30, prepare=f.plain, args=("--jit", "--cpu-clock", "100", *a), **mach)
    got, same = parts(img), front(img) == head
    os.remove(img)
    if name == "have" or "cancel" in name:
        return got == was and same, (got, "unchanged" if same else "written")
    x = [open(p, "rb").read() if os.path.exists(p) else b"" for p in (os.path.join(d, "back"), os.path.join(d, "..", "sys", "C", "Copy"), os.path.join(d, "info"))]
    line = [i for i in x[2].decode("latin-1").splitlines() if i.startswith("DH0:")]
    return len(got) == 1 and got[0][1:] == ((2, 8192) if name.startswith("ours") else (1, 4161)) + (b"DOS\1", 1) and x[0] == x[1] != b"" and bool(line) and "Read/Write" in line[0], (got, line)


if __name__ == "__main__":
    os.makedirs(m.O, exist_ok=True)
    os.makedirs(s.D, exist_ok=True)
    for n in sys.argv[1:] or ("quick", "ours-quick", "mac-cancel", "mac-erase", "ours-mac-erase", "have", "limit"):
        ok, what = run(n)
        print(n, what, "ok" if ok else "FAIL")
