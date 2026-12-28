#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""bigtest.py [defrag|repair|cut|none|large] [nsd|td64|both|native] ... - out/DiskRepair and out/DiskDefrag on partitions over the 4 GB border (AX:) and wholly beyond it (BX:), on the emulated A4000's IDE.
The drive is tests/bigdrive.c in front of scsi.device, which knows only NSD, only TD64, both or neither. The ROM is ROM= (default out/a4000-fs.rom: our file system and scsi.device).
OS=32: 3.2.3's ROM, system and file system, with native its own scsi.device. The front of the disk, where the blocks would land without the upper half of their offset, and the neighbours of the
partitions hold random bytes; everything outside of the partitions must be the same afterwards, bit for bit.
  defrag  check, defragment, check again, copy all files to the PC, write one more
  repair  the partitions damaged: check, repair, check; then RESTORE must give the damaged ones back
  cut     COUNT=6 power failures while it defragments, then START again
  none    neither NSD nor TD64: both must refuse, nothing may change; also with 3.1's own ROM and scsi.device
  large   a partition of 30 GB and one of 300 MB behind it: with 32 MB of memory the large one must be refused before anything is changed; with 1 GB both are filled (hdfill), checked, damaged,
          repaired and defragmented. fscheck.py goes through all of it. Alone only: the emulator takes over 1 GB, Python 3 GB. Needs out/hdfill
JOBS=2 at a time (600 MB on the disk each), KEEP=1 leaves the images, TOOLS= another drawer with the two programs. Needs the files of `make out/DiskRepair out/DiskDefrag out/bigdrive.device out/bigcount out/ffs.mod`."""
import concurrent.futures as cf
import mmap
import os
import random
import re
import shutil
import struct
import subprocess
import sys
import time
import zlib

import boottest as b
import defragmake
import fscheck
import fstest as f
from defragtest import look, same

D = os.path.join(b.OUT, "big")
CB = 1008 * 512                 # bytes of a cylinder; 4 GB end in cylinder 8322
CYLS = 9900
PARTS = {"AX": (8002, 600), "BX": (8700, 600)}          # first cylinder, how many. AX: the border comes 11 MB behind the root, where the files go
SEED = {"AX": 5, "BX": 6}      # also the name and date of the disk: two with the same ones count as one disk in two drives
NOISE = [(0, 1000), (7990, 8002), (8602, 8610), (8690, 8700), (9300, 9310)]
UNIT = {"none": 0, "nsd": 1, "td64": 2, "both": 3}
KINDS = {"nsd": (3, 1), "td64": (0, 3), "both": (1, 2), "native": (3, 1), "none": (1, 3), "own": (3, 1)}
OS32 = os.environ.get("OS") == "32"
MOUNT = """%s:
%s  Device = %s
  Unit = %d
  Flags = 0
  Surfaces = 16
  BlocksPerTrack = 63
  Reserved = 2
  Interleave = 0
  LowCyl = %d ; HighCyl = %d
  Buffers = 60
  BufMemType = 1
  MaxTransfer = 0x1fe00
  Mask = 0x7ffffffe
  StackSize = 4000
  Priority = 5
  GlobVec = -1
  DosType = 0x444F530%d
  Mount = 1
#
"""
START = """FailAt 30
Stack 8000
Copy Test:bigdrive.device DEVS:
Copy Test:DiskDefrag RAM:
Copy Test:DiskRepair RAM:
"""
END = "echo >>Test:o \"*Nended\"\n"
# program, name of the output, arguments
RUN = "RAM:%s >Test:%s.%s %s: %s\necho >>Test:%s.%s \"*Nrc $RC\"\n"


def run(prog, p, out, args=""):
    return RUN % (prog, p, out, p, args, p, out)


def part(p, kind, seed):
    """a partition with files in pieces all over it, 40 MB of them, headers and map too"""
    path = os.path.join(D, "%s-%d-%d.part" % (p, kind, seed))
    if not os.path.exists(path):
        total = PARTS[p][1] * 1008
        defragmake.make(path + str(os.getpid()), kind, total, total - 80000, seed, pieces=(1, 1, 2, 3, 9, 30), larger=(4000,))
        os.replace(path + str(os.getpid()), path)
    return open(path, "rb").read()


def sparse(img, size):
    if os.path.exists(img):
        os.remove(img)
    open(img, "wb").close()
    for a in (["sparse", "setflag", img], ["file", "seteof", img, str(size)]):
        subprocess.run(["fsutil", *a], check=True, stdout=subprocess.DEVNULL)


def build(img, data):
    sparse(img, CYLS * CB)
    r = random.Random(4)
    with open(img, "r+b") as g:
        for s, e in NOISE:
            for c in range(s, e):
                g.seek(c * CB)
                g.write(r.randbytes(CB))
        for p, d in data.items():
            g.seek(PARTS[p][0] * CB)
            g.write(d)


def outside(img):
    """a checksum of every cylinder that belongs to no partition"""
    r = {}
    with open(img, "rb") as g:
        for c in range(CYLS):
            if not any(s <= c < s + n for s, n in PARTS.values()):
                g.seek(c * CB)
                r[c] = zlib.crc32(g.read(CB))
    return r


def inside(img, p):
    with open(img, "rb") as g:
        g.seek(PARTS[p][0] * CB)
        return g.read(PARTS[p][1] * CB)


def boot(name, img, how, kinds, script, rom=None, mem="", ram="64M", done=("o", "\nended"), limit=None, extra=()):
    lane = os.path.join(D, name)
    os.makedirs(lane, exist_ok=True)
    dev, unit = ("scsi.device", 0) if how in ("native", "own") else ("bigdrive.device", UNIT[how])
    ml = os.path.join(lane, "mountlist")
    open(ml, "w", newline="\n").write("".join(MOUNT % (p, "" if OS32 else "  FileSystem = Test:ffs.mod\n", dev, unit, s, s + n - 1, k) for (p, (s, n)), k in zip(PARTS.items(), kinds)))
    work = os.path.join(lane, "work")
    count = "" if how in ("native", "own") else "Test:bigcount >Test:count %d\n" % unit
    open(work, "w", newline="\n").write(START + "".join("Mount %s: FROM Test:mountlist\n" % p for p in PARTS) + script + count + END)
    mach = [('motherboard = "8M"', 'motherboard = "%s"' % ram + mem), ("[memory]", '[ide]\nmaster = "%s"\n\n[memory]' % img.replace("\\", "/"))]
    rom = rom or (b.rig.get("ROM32") if OS32 else os.environ.get("ROM", os.path.join(b.OUT, "a4000-fs.rom")))
    files = [os.path.join(os.environ.get("TOOLS", b.OUT), x) for x in ("DiskDefrag", "DiskRepair")] + [os.path.join(b.OUT, x) for x in ("bigdrive.device", "bigcount", "ffs.mod")] + [x for x in [os.path.join(b.OUT, "hdfill")] if os.path.exists(x)] + [ml, work, *extra]
    t = b.boot(rom, "big-" + name, "Execute Test:work\n", files, 7200, prepare=f.plain, args=("--jit", "--cpu-clock", "100"), done=done, limit=limit or int(os.environ.get("LIMIT", "900")), machine=mach)

    def get(x):
        x = os.path.join(t, x)
        return re.sub(r"(\r *\d+ %)+", " ...", open(x, encoding="latin1", newline="").read()).replace("\r", "\n") if os.path.exists(x) else "(none)"
    return t, get


def files(t, p, tree, bad):
    """what the Amiga's file system has read"""
    here = {}
    top = os.path.join(t, p)
    for r, _, fs in os.walk(top):
        for x in fs:
            here["/" + os.path.relpath(os.path.join(r, x), top).replace("\\", "/")] = open(os.path.join(r, x), "rb").read()
    want = {q: x["data"] for q, x in tree.items() if x.get("data") is not None}
    d = [q for q in set(here) | set(want) if here.get(q) != want.get(q)]
    if d or not want:
        bad.append("%s: read by the Amiga: %d of %d files are not right: %s" % (p, len(d), len(want), d[:4]))
    return len(want), sum(map(len, want.values()))


def expect(bad, get, name, *text):
    o = get(name)
    if any(x not in o for x in text):
        bad.append("%s: not %s: %s" % (name, text, o[-700:]))


def defrag(how):
    bad, note = [], []
    kinds, img = KINDS[how], os.path.join(D, "defrag-%s.img" % how)
    was = {p: part(p, k, SEED[p]) for p, k in zip(PARTS, kinds)}
    build(img, was)
    front = outside(img)
    s = "".join(run("DiskRepair", p, "check", "DATA") + run("DiskDefrag", p, "look") + run("DiskDefrag", p, "run", "START") + run("DiskRepair", p, "again", "DATA")
                + "MakeDir Test:%s\nCopy %s: Test:%s ALL QUIET\necho >%s:new \"written afterwards\"\n" % (p, p, p, p) for p in PARTS) + "Info >Test:info\nWait 8\n"
    t, get = boot("defrag-" + how, img, how, kinds, s)
    expect(bad, get, "o", "ended")
    for p in PARTS:
        expect(bad, get, p + ".check", "The disk is in order", "\nrc 0")
        expect(bad, get, p + ".look", "nothing was changed", "\nrc 5")
        expect(bad, get, p + ".run", "Done.", "\nrc 0")
        expect(bad, get, p + ".again", "The disk is in order", "\nrc 0")
        a, (faults, now) = look(was[p])[1], look(inside(img, p))
        new = now.pop("/new", None)
        if not new or new.get("data") != b"written afterwards\n":
            bad.append("%s: writing afterwards: %s" % (p, new))
        if faults or same(a, now):
            bad.append("%s: %s %s" % (p, faults[:3], same(a, now)))
        n = files(t, p, a, bad)
        m = re.findall(r"(\d+) pieces in all", get(p + ".run"))
        note.append("%s DOS%d %d files %d KB, pieces %s" % (p, kinds[list(PARTS).index(p)], n[0], n[1] >> 10, " to ".join(m)))
        shutil.rmtree(os.path.join(t, p), ignore_errors=True)
    return finish(img, front, bad, note + [get("count").strip()])


def finish(img, front, bad, note):
    now = outside(img)
    d = [c for c in front if front[c] != now[c]]
    if d:
        bad.append("CHANGED OUTSIDE of the partitions: %d cylinders, %s" % (len(d), d[:8]))
    if not os.environ.get("KEEP"):
        os.remove(img)
    return note, bad


def fix(d, k, at=5):
    d[k * 512 + at * 4:k * 512 + at * 4 + 4] = bytes(4)
    d[k * 512 + at * 4:k * 512 + at * 4 + 4] = struct.pack(">I", -sum(struct.unpack(">128I", d[k * 512:k * 512 + 512])) & 0xffffffff)


def damage(src, p):
    """a header gone, wrong checksums, a block of the map gone, a block in two files, a list block gone; each time one before and one behind 4 GB, if the partition has both. Which files may be different then"""
    from repairtest import blocks
    d, r, hit = bytearray(src), random.Random(7), set()
    tree = {q: x for q, x in fscheck.check(src)[1].items() if q}
    border = 8322 * 1008 + 32 - PARTS[p][0] * 1008      # block 1 << 23 of the drive
    assert PARTS[p][0] * 1008 + border == 1 << 23
    fl = [(q, x) for q, x in tree.items() if x["type"] == -3 and len(x["data"]) > 100000]
    r.shuffle(fl)
    for side in (lambda k: k < border, lambda k: k >= border):
        have = [(q, x) for q, x in fl if side(x["key"]) and q not in hit]
        if border < 0 and not side(0):
            continue            # BX has nothing before 4 GB
        assert len(have) >= 5, (p, len(have))
        (q0, x0), (q1, x1), (q2, x2), (q3, x3), (q4, x4) = have[:5]
        d[x0["key"] * 512:x0["key"] * 512 + 512] = r.randbytes(512)
        d[x1["key"] * 512 + 20] ^= 0x55
        d[x2["key"] * 512 + 77 * 4:x2["key"] * 512 + 78 * 4] = struct.pack(">I", blocks(src, x3["key"])[1])      # its first data block: that of another one
        fix(d, x2["key"])
        ext = struct.unpack(">I", src[x4["key"] * 512 + 504:x4["key"] * 512 + 508])[0]
        d[ext * 512:ext * 512 + 512] = bytes(512)
        hit |= {q0, q2, q3, q4}
        fl = [z for z in fl if z[1]["key"] not in (x1["key"],)]
    root = (2 + len(src) // 512 - 1) // 2
    for i in () if OS32 else (0, 20, 100):          # 3.2.3 reads the map when it mounts the disk, and asks the user; DiskRepair then waits for the answer
        k = struct.unpack(">I", src[(root + 0) * 512 + (79 + i) * 4:][:4])[0] if i < 25 else struct.unpack(">I", src[struct.unpack(">I", src[root * 512 + 416:root * 512 + 420])[0] * 512 + (i - 25) * 4:][:4])[0]
        d[k * 512:k * 512 + 512] = r.randbytes(512)
    return bytes(d), {q: x["data"] for q, x in tree.items() if x["type"] == -3 and q not in hit}, hit


def repair(how):
    bad, note = [], []
    kinds, img = KINDS[how], os.path.join(D, "repair-%s.img" % how)
    d = {p: damage(part(p, k, SEED[p]), p) for p, k in zip(PARTS, kinds)}
    build(img, {p: x[0] for p, x in d.items()})
    front = outside(img)
    t, get = boot("repair-" + how, img, how, kinds, "".join(run("DiskRepair", p, "check") + run("DiskRepair", p, "repair", "REPAIR UNDO=Test:%s.undo" % p) + run("DiskRepair", p, "again", "DATA")
                  + "MakeDir Test:%s\nCopy %s: Test:%s ALL QUIET\n" % (p, p, p) for p in PARTS))
    expect(bad, get, "o", "ended")
    undo = {}
    for p in PARTS:
        expect(bad, get, p + ".check", "they can be repaired", "\nrc 5")
        expect(bad, get, p + ".repair", "The disk is repaired and in order", "\nrc 0")
        expect(bad, get, p + ".again", "The disk is in order", "\nrc 0")
        faults, tree = fscheck.check(inside(img, p))
        gone = [q for q, x in d[p][1].items() if tree.get(q, {}).get("data") != x]
        if faults or gone:
            bad.append("%s: %s, gone or wrong: %s" % (p, faults[:3], gone[:4]))
        files(t, p, {q: x for q, x in tree.items()}, bad)
        shutil.rmtree(os.path.join(t, p), ignore_errors=True)
        undo[p] = open(os.path.join(t, p + ".undo"), "rb").read() if os.path.exists(os.path.join(t, p + ".undo")) else b""
        m = re.search(r"(\d+) faults", get(p + ".check"))
        note.append("%s DOS%d %s faults, %d of %d files untouched by the damage and right" % (p, kinds[list(PARTS).index(p)], m and m[1], len(d[p][1]) - len(gone), len(d[p][1])))
    note.append(get("count").strip())
    mid = outside(img)
    lane = os.path.join(D, "undo-" + how)
    os.makedirs(lane, exist_ok=True)
    for p in PARTS:
        open(os.path.join(lane, p + ".undo"), "wb").write(undo[p])
    t, get = boot("restore-" + how, img, how, kinds, "".join(run("DiskRepair", p, "restore", "RESTORE=Test:%s.undo" % p) for p in PARTS), extra=[os.path.join(lane, p + ".undo") for p in PARTS])
    for p in PARTS:
        expect(bad, get, p + ".restore", "blocks put back", "\nrc 0")
        if inside(img, p) != d[p][0]:
            bad.append("%s: RESTORE gives another disk" % p)
    if mid != front:
        bad.append("CHANGED OUTSIDE by the repair")
    return finish(img, front, bad, note)


def hunt(cmd, path, text, logfile, limit=300, wait=0.5):
    """in the place of boottest's watched(): every other cut comes while the boot block of the partition has the mark, that is, while a step is carried out"""
    m = re.search(r"cut-\w+", path)
    if not m or not path.endswith(".run") or text != " % " or not HUNT.get(m[0]):
        return WATCHED(cmd, path, text, logfile, limit, wait)
    img, at = HUNT[m[0]]
    with open(logfile, "w") as g:
        p, end = subprocess.Popen(cmd, stdout=g, stderr=subprocess.STDOUT), time.time() + limit
        begin = None
        while p.poll() is None and time.time() < end:
            if begin is None:
                time.sleep(0.2)
                if os.path.exists(path) and text in open(path, encoding="latin1").read():
                    begin = time.time() + wait
            elif time.time() > begin:
                with open(img, "rb") as i:
                    i.seek(at)
                    if i.read(4) == b"OKDF":
                        break
        if p.poll() is None:
            p.kill()
            p.wait()
    return open(logfile).read()


HUNT, WATCHED = {}, b.watched
b.watched = hunt


def cut(how):
    bad, note = [], []
    kinds, img = KINDS[how], os.path.join(D, "cut-%s.img" % how)
    was = {p: part(p, k, SEED[p]) for p, k in zip(PARTS, kinds)}
    build(img, was)
    front, r, marks = outside(img), random.Random(how), 0
    for i in range(int(os.environ.get("COUNT", "6"))):
        p = list(PARTS)[i % 2]
        HUNT["cut-" + how] = (img, PARTS[p][0] * CB) if i // 2 % 2 == 0 else None
        # the first "%" comes with the first step; the machine is stopped a random time after that
        t, get = boot("cut-" + how, img, how, kinds, run("DiskDefrag", p, "run", "START"), done=(p + ".run", " % ", r.uniform(0, float(os.environ.get("LATEST", "12")))))
        d = inside(img, p)
        half = d[:4] == b"OKDF"
        marks += half
        if not half:
            faults, now = look(d, True)
            if faults or same(look(was[p])[1], now):
                bad.append("cut %d %s: %s %s" % (i, p, faults[:3], same(look(was[p])[1], now)))
        note.append("%s %s%s" % (p, "in the middle of a step" if half else "whole", ", had ended" if "rc" in get(p + ".run") else ""))
    t, get = boot("cut-" + how, img, how, kinds, "".join(run("DiskRepair", p, "check") + run("DiskDefrag", p, "run", "START") + run("DiskRepair", p, "again") for p in PARTS))
    for p in PARTS:
        expect(bad, get, p + ".run", "Done.", "\nrc 0")
        expect(bad, get, p + ".again", "The disk is in order", "\nrc 0")
        faults, now = look(inside(img, p))
        if faults or same(look(was[p])[1], now):
            bad.append("%s at the end: %s %s" % (p, faults[:3], same(look(was[p])[1], now)))
    return finish(img, front, bad, note)


def none(how):
    """how: none, or own = 3.1's ROM with its scsi.device"""
    bad, note = [], []
    kinds, img = KINDS[how], os.path.join(D, "none-%s.img" % how)
    was = {p: damage(part(p, k, SEED[p]), p)[0] for p, k in zip(PARTS, kinds)}
    build(img, was)
    front = outside(img)
    s = "".join(run("DiskRepair", p, "check") + run("DiskRepair", p, "repair", "REPAIR NOUNDO") + run("DiskRepair", p, "undo", "REPAIR UNDO=Test:%s.u" % p) + run("DiskDefrag", p, "look") + run("DiskDefrag", p, "run", "START") for p in PARTS)
    t, get = boot("none-" + how, img, how, kinds, s, rom=f.ROM if how == "own" else None)
    expect(bad, get, "o", "ended")
    for p in PARTS:
        for x in ("check", "repair", "undo", "look", "run"):
            expect(bad, get, "%s.%s" % (p, x), "%s: ends beyond 4 GB" % p, "NSD or TD64", "Nothing was changed", "\nrc 20")
        if os.path.exists(os.path.join(t, p + ".u")):
            bad.append("an empty undo file is left")
        if inside(img, p) != was[p]:
            bad.append("%s was changed" % p)
    return finish(img, front, bad, [get("AX.run").strip().replace("\n", " "), get("count").strip()])


def large(how):
    """the root of LX lies at 15 GB and so do all files: nothing but the boot block may be in its part below 4 GB, where offsets without their upper half would land"""
    global CYLS, PARTS
    CYLS, PARTS = 61000, {"LX": (100, 58000), "FX": (59000, 600)}
    bad, note, kinds, img = [], [], (3, 1), os.path.join(D, "large-%s.img" % how)
    sparse(img, CYLS * CB)
    noise = [*range(0, 100), *range(58100, 58110), *range(58990, 59000), *range(59600, 59610)]
    with open(img, "r+b") as g:
        for c in noise:
            g.seek(c * CB)
            g.write(random.Random(c).randbytes(CB))

    def untouched(when):
        with open(img, "rb") as g:
            for c in [*noise, *range(101, 8330)]:
                g.seek(c * CB)
                x = g.read(CB)
                if x != (random.Random(c).randbytes(CB) if c in noise else bytes(CB)):
                    bad.append("%s: cylinder %d CHANGED" % (when, c))
                    break

    def tree(p, when):
        with open(img, "rb") as g, mmap.mmap(g.fileno(), 0, access=mmap.ACCESS_READ) as m:
            faults, t = fscheck.check(View(m, PARTS[p][0] * CB, PARTS[p][1] * CB))
        if faults:
            bad.append("%s %s: %s" % (when, p, faults[:4]))
        return {q: x for q, x in t.items() if q}
    big = '\nz3 = "1G"'
    fill = "".join('SYS:System/Format <NIL: >Test:%s.format DRIVE %s: NAME Big%s FFS %s QUICK NOICONS\nTest:hdfill >Test:%s.fill %s: 8\nCopy SYS:C %s:C ALL QUIET\n' % (p, p, p, "INTL" if k == 3 else "", p, p, p) for p, k in zip(PARTS, kinds))
    t, get = boot("large-fill", img, how, kinds, fill + "Wait 8\n" + "".join(run("DiskRepair", p, "check", "DATA") for p in PARTS), mem=big, limit=2400)
    for p in PARTS:
        expect(bad, get, p + ".fill", "ended, 0 wrong")
        expect(bad, get, p + ".check", "The disk is in order", "\nrc 0")
    untouched("filled")
    before = {p: tree(p, "filled") for p in PARTS}
    # damage that costs nothing: checksums of headers, blocks of the map
    with open(img, "r+b") as g:
        for p in PARTS:
            at = PARTS[p][0] * CB
            root = (2 + PARTS[p][1] * 1008 - 1) // 2
            for q in list(before[p].values())[5:200:40]:
                g.seek(at + q["key"] * 512 + 20)
                g.write(b"\x12\x34")
            g.seek(at + root * 512)
            x = struct.unpack(">128I", g.read(512))
            for k in x[79:81] + (x[103],):
                g.seek(at + k * 512)
                g.write(random.Random(k).randbytes(512))
    hashed = lambda: [zlib.crc32(g.read(CB)) for g in [open(img, "rb")] for c in [100, *range(29000, 29400), *range(59000, 59600)] if g.seek(c * CB) or True]
    h = hashed()
    t, get = boot("large-small", img, how, kinds, "Avail >Test:avail\n" + run("DiskRepair", "LX", "repair", "REPAIR NOUNDO") + run("DiskDefrag", "LX", "run", "START") + run("DiskRepair", "FX", "check"), ram="32M")
    for x in ("repair", "run"):
        expect(bad, get, "LX." + x, "Not enough memory for 58464000 blocks", "Nothing was changed", "\nrc 20")
        note.append(get("LX." + x).strip().replace("\n", " "))
    expect(bad, get, "FX.check", "they can be repaired", "\nrc 5")
    if hashed() != h:
        bad.append("changed although there was not enough memory")
    untouched("not enough memory")
    s = "".join("C:Date >Test:%s.t0\n" % p + run("DiskRepair", p, "repair", "REPAIR UNDO=Test:%s.undo" % p) + "C:Date >Test:%s.t1\n" % p + run("DiskDefrag", p, "run", "START") + "C:Date >Test:%s.t2\n" % p + run("DiskRepair", p, "again", "DATA")
                + "Test:hdfill >Test:%s.verify %s: VERIFY 8\n" % (p, p) for p in PARTS)
    t, get = boot("large-work", img, how, kinds, s, mem=big, limit=5400)
    for p in PARTS:
        expect(bad, get, p + ".repair", "The disk is repaired and in order", "\nrc 0")
        expect(bad, get, p + ".run", "Done.", "\nrc 0")
        expect(bad, get, p + ".again", "The disk is in order", "\nrc 0")
        expect(bad, get, p + ".verify", "ended, 0 wrong")
        a, z = [{q: {k: v for k, v in x.items() if k not in ("key", "links", "real")} for q, x in y.items()} for y in (before[p], tree(p, "at the end"))]
        if same(a, z):
            bad.append("%s: %s" % (p, same(a, z)))
        note.append("%s: %d entries; %s; from %s repaired %s defragmented %s" % (p, len(z), " to ".join(re.findall(r"(\d+) pieces in all", get(p + ".run"))), *[get(p + ".t%d" % i).strip()[-8:] for i in range(3)]))
    untouched("at the end")
    note.append(get("count").strip())
    if not os.environ.get("KEEP"):
        os.remove(img)
    return note, bad


class View:
    """a partition in a mapped image, as fscheck.py wants it"""
    def __init__(self, m, at, size):
        self.m, self.at, self.size = m, at, size

    def __len__(self):
        return self.size

    def __getitem__(self, i):
        return self.m[self.at + (i.start or 0):self.at + min(i.stop, self.size)] if isinstance(i, slice) else self.m[self.at + i]


def one(job):
    what, how = job
    return (job, *{"defrag": defrag, "repair": repair, "cut": cut, "none": none, "large": large}[what](how))


if __name__ == "__main__":
    os.makedirs(D, exist_ok=True)
    D = os.path.abspath(D)
    what = [x for x in sys.argv[1:] if x in ("defrag", "repair", "cut", "none", "large")] or ["defrag", "repair", "cut", "none"]
    hows = [x for x in sys.argv[1:] if x in ("nsd", "td64", "both", "native")] or ["nsd", "td64"]
    jobs = [(w, h) for w in what for h in (hows if w != "none" else ["none"] if OS32 else ["none", "own"])]
    wrong = 0
    with cf.ThreadPoolExecutor(int(os.environ.get("JOBS", "2"))) as ex:
        for job, note, bad in ex.map(one, jobs):
            wrong += bool(bad)
            print("%-6s %-6s %s%s%s" % (*job, "WRONG" if bad else "right", "".join("\n     " + x for x in note), "".join("\n   ! " + x for x in bad)), flush=True)
    sys.exit(bool(wrong))
