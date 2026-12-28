#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""hdtest.py ROM [PAIR...] - the file system in the ROM on an emulated A4000's IDE hard disk of 512 MB with three partitions (DOS\\1, DOS\\3, DOS\\5).
PAIR is AB: A formats the disk and puts the system on it, B starts from it, with no other drive to start from, and works there; o = ROM, r = 3.1. Default: oo ro or rr.
hdtest.py ROM cut COUNT [SEED]: the power fails COUNT times during the work (after a run of oo), JOBS= at a time.
Then fscheck.py goes through all partitions and the system's files are compared with the originals. LIMIT= seconds for a start; BIG=1: a disk of 5 GB, partitions over and beyond 4 GB; RAW=1: without MaxTransfer in the partition table (3.1's scsi.device then damages files over 128 KB). Needs amitools in WSL (rdbtool)."""
import concurrent.futures as cf
import os
import random
import shutil
import subprocess
import sys

import boottest as b
import fstest as f
from defragtest import look

D = os.path.join(b.OUT, "hd")
CYL = 1008
BIG = bool(os.environ.get("BIG"))                 # 4 GB end in cylinder 8322: DH1 goes over it, right behind its root block, DH2 lies beyond
CYLS, PARTS = (9900, {"DH0": (2, 200, 1), "DH1": (8000, 8640, 3), "DH2": (8641, 9800, 5)}) if BIG else (993, {"DH0": (2, 200, 1), "DH1": (201, 600, 3), "DH2": (601, 991, 5)})
FLAGS = {1: "FFS", 3: "FFS INTL", 5: "FFS DIRCACHE"}
SYS = '[[filesys]]\npath = "@SYS@"\nvolume = "OpenBench"\nbootpri = 6\n'
INSTALL = "FailAt 30\nStack 8000\n" + "".join("Echo >>Test:o \"format %s\"\nSYS:System/Format <NIL: >>Test:o DRIVE %s: NAME HD%s %s QUICK NOICONS\n" % (p, p, p[2], FLAGS[PARTS[p][2]]) for p in PARTS) + """Wait 2
Copy SYS: DH0: ALL CLONE QUIET
Copy SYS: DH1: ALL CLONE QUIET
Copy SYS: DH2: ALL CLONE QUIET
Wait 8
Info >Test:info.txt
Echo >>Test:o "*Nended"
"""
WORK = """FailAt 30
Stack 8000
Version filesystem >Test:o
Assign SYS: EXISTS >>Test:o
MakeDir DH1:w DH2:w DH0:w
Copy DH0:C DH1:w/c1 ALL CLONE QUIET
Copy DH0:Libs DH2:w/l1 ALL CLONE QUIET
Copy DH1:w/c1 DH0:w/c2 ALL CLONE QUIET
Rename DH1:w/c1 DH1:w/c3
Delete >NIL: DH0:w/c2/#?a#? ALL QUIET
Copy DH2:w/l1 DH0:w/l2 ALL CLONE QUIET
Join DH0:Libs/#? AS DH1:w/big
Join DH1:w/big DH1:w/big DH1:w/big DH1:w/big AS DH2:w/big4
Copy DH2:w/big4 DH0:w/big4
MakeLink DH0:w/link DH0:w/big4
Filenote DH0:w/link "a note"
Protect DH1:w/big rwd
Copy DH0:S DH0:w/s ALL CLONE QUIET
Delete >NIL: DH1:Tools DH2:Utilities ALL QUIET
List >Test:l0 DH0: ALL
List >Test:l1 DH1: ALL
List >Test:l2 DH2: ALL
Wait 8
Info >Test:info.txt
Echo >>Test:o "*Nended"
"""


def image(img):
    if os.path.exists(img):
        os.remove(img)
    blank = os.path.join(D, "blank%s%d.rdb" % (os.environ.get("RAW", ""), CYLS))
    if not os.path.exists(blank):
        add = " ".join("+ add start=%d end=%d name=%s dostype=DOS%d %s" % (s, e, p, k, ("bootable=True pri=5 " if p == "DH0" else "") + ("" if os.environ.get("RAW") else "max_transfer=0x1fe00")) for p, (s, e, k) in PARTS.items())
        subprocess.run(["wsl", "-e", "bash", "-c", "rm -f ~/hdtest.img; ~/amitools-venv/bin/rdbtool ~/hdtest.img create chs=%d,16,63 + init %s && head -c %d ~/hdtest.img >%s; rm ~/hdtest.img" % (CYLS, add, 2 * CYL * 512, os.path.basename(blank))],
                       check=True, cwd=D, stdout=subprocess.DEVNULL, env=dict(os.environ, MSYS_NO_PATHCONV="1"))
    shutil.copy(blank, img)
    if os.name == "nt":
        subprocess.run(["fsutil", "sparse", "setflag", img], stdout=subprocess.DEVNULL)
    with open(img, "r+b") as g:
        g.truncate(CYLS * CYL * 512)


def spilled(img):
    """BIG: has anything been written where the blocks beyond 4 GB would land without their upper half?"""
    with open(img, "rb") as g:
        g.seek(201 * CYL * 512)
        return BIG and any(g.read(1 << 20).strip(b"\0") for _ in range(800))


def machine(img, host):
    m = [('motherboard = "8M"', 'motherboard = "64M"'), ("[memory]", '[ide]\nmaster = "%s"\n\n[memory]' % os.path.abspath(img).replace("\\", "/"))]
    return m if host else m + [(SYS, "")]


def start(rom, name, img, run, host, limit=None, args=("--jit", "--cpu-clock", "50"), more=("o", "\nended"), wait=0):
    # @SYS@ is replaced before the machine's own changes are made
    m = machine(img, host)
    if not host:
        m[-1] = (SYS.replace("@SYS@", os.path.join(b.OUT, "boot", name, "sys").replace("\\", "/")), "")
    t = b.boot(rom, name, run, [], 3600, prepare=prep, machine=m, args=args, done=(*more, wait), limit=limit or int(os.environ.get("LIMIT", "110")))
    p = os.path.join(t, "o")
    return t, open(p, encoding="latin1").read() if os.path.exists(p) else "(nothing)"


def prep(s):
    f.plain(s)


def parts(img):
    out = {}
    with open(img, "rb") as g:
        for p, (s, e, k) in PARTS.items():
            g.seek(s * CYL * 512)
            out[p] = look(g.read((e - s + 1) * CYL * 512))
    return out


def pair(rom, w):
    roms = {"o": rom, "r": f.ROM}
    img = os.path.join(D, w + ("big" if BIG else "") + ".img")
    image(img)
    t, o = start(roms[w[0]], "hd-%s-1" % (w + "big" * BIG), img, INSTALL, True)
    out = ["%s install: %s" % (w, "ended" if "\nended" in o else "NOT ENDED\n" + o)]
    one = parts(img)
    if w == "oo" and not BIG:
        shutil.copy(img, os.path.join(D, "first.img"))
    t, o = start(roms[w[1]], "hd-%s-2" % (w + "big" * BIG), img, WORK, False)
    out.append("%s start from it: %s" % (w, " | ".join(o.split("\n")[:3]) if "\nended" in o else "NOT ENDED\n" + o))
    two = parts(img)
    if spilled(img):
        out.append("NOT ENDED WELL: blocks from beyond 4 GB were written at the front of the disk")
    return out, one, two


AFTER = """FailAt 30
Stack 8000
Assign SYS: EXISTS >Test:o
Echo >DH0:new "after the power failure"
Echo >DH1:new "after the power failure"
Echo >DH2:new "after the power failure"
List >NIL: DH0: ALL
Wait 8
Info >Test:info.txt
Echo >>Test:o "*Nended"
"""


def cut(rom, src, n, seed, host):
    """the machine is stopped dead somewhere in the work, and started again from the same disk"""
    r = random.Random("%s %d" % (seed, n))
    img = os.path.join(D, "cut%d.img" % n)
    shutil.copy(src, img)
    lines = WORK.rstrip("\n").split("\n")
    k = r.randrange(5, len(lines) - 6)
    run = "\n".join(x + ('\nEcho >>Test:o "*Nstep%d."' % i if 4 <= i else "") for i, x in enumerate(lines)) + "\n"
    t, o = start(rom, "hd-cut%d-1" % n, img, run, False, more=("o", "\nstep%d." % k), wait=r.random() * 4)
    a = parts(img)
    began = [p for p in PARTS if a[p][0]]
    t, o = start(rom, "hd-cut%d-2" % n, img, AFTER, False)
    c = parts(img)
    out = [] if "\nended" in o else ["NOT ENDED: " + o]
    for p in PARTS:
        t = {x.lower(): v for x, v in c[p][1].items()}
        miss = [x for x in host if x != "/s/startup-sequence" and not (p == "DH1" and x.startswith("/tools/") or p == "DH2" and x.startswith("/utilities/")) and (x not in t or t[x].get("data") not in (None, host[x]) or t[x].get("size") != len(host[x]))]
        if c[p][0] or miss or "/new" not in t:
            out.append("%s: %s missing %s new %s" % (p, c[p][0][:3], miss[:4], "/new" in t))
    if not out:
        os.remove(img)
    return "cut %d after '%s': not whole then: %s; %s" % (n, lines[k][:40], " ".join(began) or "none", out or "right"), bool(out)


def files():
    host = {}
    for r, _, fs in os.walk(b.DISK):
        for x in fs:
            host["/" + os.path.relpath(os.path.join(r, x), b.DISK).replace("\\", "/").lower()] = open(os.path.join(r, x), "rb").read()
    return host


def cuts(rom, count, seed="1"):
    """hdtest.py ROM cut COUNT [SEED]: needs out/hd/first.img from a run of the pair oo"""
    host = files()
    with cf.ThreadPoolExecutor(int(os.environ.get("JOBS", "6"))) as ex:
        res = list(ex.map(lambda n: cut(rom, os.path.join(D, "first.img"), n, seed, host), range(int(count))))
    print("\n".join(x[0] for x in res))
    print("%d cuts, %d wrong" % (len(res), sum(x[1] for x in res)))
    return any(x[1] for x in res)


def main():
    if sys.argv[2:3] == ["cut"]:
        return cuts(sys.argv[1], *sys.argv[3:])
    rom = sys.argv[1]
    os.makedirs(D, exist_ok=True)
    image(os.path.join(D, "x%d.img" % os.getpid()))
    os.remove(os.path.join(D, "x%d.img" % os.getpid()))
    pairs = sys.argv[2:] or ["oo", "ro", "or", "rr"]
    host = files()
    with cf.ThreadPoolExecutor(4) as ex:
        res = list(ex.map(lambda w: pair(rom, w), pairs))
    bad = 0
    for w, (out, one, two) in zip(pairs, res):
        print("\n".join(out))
        bad += "NOT ENDED" in str(out)
        for p in PARTS:
            t = {k.lower(): v for k, v in one[p][1].items()}
            miss = [k for k in host if k != "/s/startup-sequence" and (k not in t or t[k].get("data") not in (None, host[k]) or t[k].get("size") != len(host[k]))]
            print("  %s installed: %s, %d entries, %s; after the work: %s, %d entries" % (p, one[p][0][:3] or "whole", len(t), "MISSING OR WRONG %d %s" % (len(miss), miss[:4]) if miss else "all files right", two[p][0][:3] or "whole", len(two[p][1])))
            bad += bool(miss or one[p][0] or two[p][0])
    ref = dict(zip(pairs, res)).get("rr")
    if ref:
        cut = lambda t: {k.lower(): (v.get("size"), v.get("data")) for k, v in t.items() if k}
        for w, r in zip(pairs, res):
            for p in PARTS:
                x, y = cut(ref[2][p][1]), cut(r[2][p][1])
                d = [k for k in set(x) | set(y) if x.get(k) != y.get(k)]
                if d:
                    bad += 1
                    print("  %s %s: %d entries not as with 3.1: %s" % (w, p, len(d), sorted(d)[:6]))
    print("all right" if not bad else "%d WRONG" % bad)
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
