#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""fsblk.py make|tools 31|32|ours [N...] - OFS and FFS with blocks of 1 KB to 32 KB, in Copperline.
make: 3.1's, 3.2.3's or our own file system formats and fills six volumes, one of each size -> out/blk/FS-N-KB-KIND.vol (N: 0 or 1). Together the six runs have every size with every type DOS\\0 to DOS\\5.
OF=32 or ours: the volumes that file system made.
tools: these volumes as drives with their file system running: DiskDefrag and DiskRepair on four of them, two are damaged and repaired; then the file system reads everything and writes one file more, and
fscheck.py looks at what is on the disk, with every byte of the files."""
import concurrent.futures as cf
import os
import random
import re
import sys

import boottest as b
import fscheck
import fstest as f
from fsvol import wrong
from defragtest import look, same

D = os.path.join(b.OUT, "blk")
SEC = 1024                      # sectors of a cylinder: a whole number of the largest blocks
CB, CYL = SEC * 512, 48
SIZES = [1, 2, 4, 8, 16, 32]
FS = {"31": 0, "32": 1, "ours": 2}
MOUNT = """V%d:
  Device = scsi.device
  Unit = 0
  Flags = 0
%s  Surfaces = 16
  BlocksPerTrack = 64
  Reserved = 2
  Interleave = 0
  LowCyl = %d ; HighCyl = %d
  Buffers = 40
  BufMemType = 1
  MaxTransfer = 0x1fe00
  Mask = 0x7ffffffe
  StackSize = 16384
  Priority = 5
  GlobVec = -1
  DosType = 0x444F530%d
  Mount = 0
#
"""


def names(fs, n):
    fs = os.environ.get("OF", fs)
    return [("%s-%d-%d-%d" % (fs, n, kb, (i + FS[fs] * 2 + n) % 6), kb, (i + FS[fs] * 2 + n) % 6) for i, kb in enumerate(SIZES)]


def boot(what, fs, n, script, files, data=None, limit=110):
    lane = os.path.join(D, "%s-%s%s-%d" % (what, fs, os.environ.get("OF", ""), n))
    os.makedirs(lane, exist_ok=True)
    img, ml, vols = os.path.join(lane, "hd.img"), "", names(fs, n)
    with open(img, "wb") as g:
        for i, (v, kb, kind) in enumerate(vols):
            ml += MOUNT % (i, "  FileSystem = Test:ffs.mod\n" if fs == "ours" else "", 2 + i * CYL, 1 + (i + 1) * CYL, kind)
            if data:
                g.seek((2 + i * CYL) * CB)
                g.write(data[v])
        g.truncate((2 + 6 * CYL) * CB)
    open(os.path.join(lane, "mountlist"), "w", newline="\n").write(ml)
    run = "FailAt 30\nStack 20000\n" + "".join("Mount >>Test:m V%d: FROM Test:mountlist\nTest:setspb V%d %d\n" % (i, i, kb * 2) for i, (_, kb, _) in enumerate(vols)) + script + "Echo >>Test:o \"*Nended\"\n"
    mach = [('motherboard = "8M"', 'motherboard = "64M"'), ("[memory]", '[ide]\nmaster = "%s"\n\n[memory]' % img.replace("\\", "/"))]
    rom = b.rig.get("ROM32") if fs == "32" else f.ROM
    t = b.boot(rom, "blk%s-%s%s-%d" % (what, fs, os.environ.get("OF", ""), n), run, [os.path.join(lane, "mountlist"), *[os.path.join(b.OUT, x) for x in ["setspb", "ffs.mod", *files]]], 3600, prepare=f.plain,
               args=("--jit", "--cpu-clock", "50"), done=("o", "\nended"), limit=limit, machine=mach)
    after = {}
    with open(img, "rb") as g:
        for i, (v, _, _) in enumerate(vols):
            g.seek((2 + i * CYL) * CB)
            after[v] = g.read(CYL * CB)
    os.remove(img)

    def get(x):
        x = os.path.join(t, x)
        return open(x, encoding="latin1").read() if os.path.exists(x) else "(none)"
    return get("m").strip() + get("o"), after


def report(vols, d, before=None):
    for v, kb, kind in vols:
        flt, tree = fscheck.check(d[v], bs=kb * 1024)
        print("%s: %s DOS\\%d, %d entries, faults %s, wrong contents %s%s" % (v, d[v][:3].decode("latin1"), d[v][3], len(tree), flt[:4], wrong(tree)[:5], "" if not before else ", against before: %s" % (same(before[v], look(d[v])[1]) or "the same")))


def make(fs, n):
    s = ""
    for i, (v, kb, kind) in enumerate(names(fs, n)):
        s += 'SYS:System/Format >>Test:o <NIL: DRIVE V%d: NAME "%s" QUICK NOICONS%s\nTest:fsfrag >>Test:o V%d: %d %d\n' % (i, v, ["", " FFS", " INTL", " FFS INTL", " DIRCACHE", " FFS DIRCACHE"][kind], i, i + 1 + n * 7, 300 if kb < 16 else 200)
    o, d = boot("make", fs, n, s + "Wait 6\nInfo >>Test:o\nWait 3\n", ["fsfrag"])
    for v, x in d.items():
        open(os.path.join(D, v + ".vol"), "wb").write(x)
    return o, d, None


def tools(fs, n):
    r, vols, hit = random.Random(FS[fs] * 2 + n + 40), names(fs, n), []
    d = {v: open(os.path.join(D, v + ".vol"), "rb").read() for v, _, _ in vols}
    before = {v: look(x)[1] for v, x in d.items()}
    s = ""
    for i, (v, kb, _) in enumerate(vols):
        if i % 3 == n and (kb < 8 or fs != "31"):       # 3.1 looks for itself from 8 KB on, and asks before the program has begun; damaged: a directory block, and the map's flag is right, so that only the program can find it
            import repairtest
            x, bs = bytearray(d[v]), kb * 1024
            k = r.choice([o["key"] for p, o in before_keys(d[v]).items() if p and o["type"] == 2])
            x[k * bs:k * bs + bs] = r.randbytes(bs)
            hit.append("%s: block %d" % (v, k))
            d[v] = bytes(x)
            s += "Test:DiskRepair >>Test:o V%d: REPAIR UNDO=RAM:undo%d\nTest:DiskRepair >>Test:o V%d:\n" % (i, i, i)
        else:
            s += "Test:DiskRepair >>Test:o V%d:\nTest:DiskDefrag >>Test:o V%d:\nTest:DiskDefrag >>Test:o V%d: START\n" % (i, i, i)
    s += "Wait 3\n" + "".join('Test:fsread >>Test:o V%d:\nEcho >V%d:new "written afterwards"\nType >>Test:o V%d:new\nDelete >NIL: V%d:new\n' % (i, i, i, i) for i in range(6)) + "Wait 6\nInfo >>Test:o\n"
    o, after = boot("tools", fs, n, s, ["DiskDefrag", "DiskRepair", "fsread"], d, 900)
    return "damaged: %s\n" % hit + o, after, before


def before_keys(d):
    return fscheck.check(d)[1]


if __name__ == "__main__":
    os.makedirs(D, exist_ok=True)
    if sys.argv[2] == "32":
        b.DISK = b.rig.get("SYS32")
    ns = [int(x) for x in sys.argv[3:]] or [0, 1]
    with cf.ThreadPoolExecutor(2) as ex:
        for n, (o, d, before) in zip(ns, ex.map(lambda n: {"make": make, "tools": tools}[sys.argv[1]](sys.argv[2], n), ns)):
            print(re.sub("\x9b[^A-Za-z]*[A-Za-z]|[^\n -~\xa0-\xff]", "", re.sub(r"( *\d+ %)+", " ...", o.replace("\r", "\n"))))
            report(names(sys.argv[2], n), d, before)
