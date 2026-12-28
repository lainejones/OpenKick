#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""setuptest.py [NAME ...] - out/DiskSetup PREPARE on empty hard disk images on the emulated IDE port (Copperline).

Each machine is started three times with the same image:
  1  from the PC's drawer: PREPARE, then the system is copied to the first partition and test files to the second, without a restart
  2  from the first partition: what is mounted, both partitions copied back to the PC, a file written to each
  3  from the PC's drawer again: both copied back once more
The files must come back the same, the PC's own check of the file system must find no fault, and nothing may have changed in the drive's free
part and in the table. NAME: see CASES. SFS=FILE is the SmartFilesystem to use; it is not part of this project. KEEP=1 leaves the images."""
import concurrent.futures as cf
import os
import random
import re
import shutil
import sys
import zlib

import boottest as b
import bigtest
import fstest as f

D = os.path.join(b.OUT, "setup")
R31, OURS = f.ROM, os.path.join(b.OUT, "a4000-fs.rom")
MB = 1 << 20
SFS = os.environ.get("SFS", "")
A1200 = dict(cpu="68EC020", fpu=False, machine=[('profile = "A4000"', 'profile = "A1200"'), ('motherboard = "8M"', 'fast = "8M"')])
A600 = dict(cpu="68000", fpu=False, machine=[('profile = "A4000"', 'profile = "A600"'), ('motherboard = "8M"', 'fast = "8M"')])
A4000 = dict(machine=[('motherboard = "8M"', 'motherboard = "64M"')])
ROM600 = os.path.join(b.OUT, "..", "roms", "A2000.40.63.rom")
ROM12 = os.path.join(b.OUT, "..", "roms", "A1200.40.68.rom")
# ROM, machine, size of the drive, what is asked for, can it be used without a restart
CASES = {
    "ofs":     (R31, A4000, 400 * MB, "TYPE=OFS", True),
    "ffs":     (R31, A4000, 400 * MB, "TYPE=FFS SYSSIZE=60 WORKSIZE=150", True),
    "dircache": (R31, A4000, 400 * MB, "TYPE=DOS5", True),
    "pfs3":    (R31, A4000, 400 * MB, "TYPE=PFS3 SYSSIZE=60 WORKSIZE=150", True),
    "sfs":     (R31, A4000, 400 * MB, "TYPE=SFS FILE=Test:SmartFilesystem SYSSIZE=60 WORKSIZE=150", True),
    "ours-ofs":  (OURS, A4000, 400 * MB, "TYPE=OFS", True),
    "ours-ffs":  (OURS, A4000, 400 * MB, "TYPE=FFS", True),
    "ours-pfs3": (OURS, A4000, 400 * MB, "TYPE=PFS3", True),
    "ours-sfs":  (OURS, A4000, 400 * MB, "TYPE=SFS FILE=Test:SmartFilesystem", True),
    "a1200-ffs":  (ROM12, A1200, 400 * MB, "TYPE=FFS", True),
    "a1200-pfs3": (ROM12, A1200, 400 * MB, "TYPE=PFS3", True),
    "a600-ffs":  (ROM600, A600, 400 * MB, "TYPE=FFS", True),
    "a600-pfs3": (ROM600, A600, 400 * MB, "TYPE=PFS3", True),
    "big-ffs":  (OURS, A4000, 20000 * MB, "TYPE=FFS SYSSIZE=60", True),
    "big-pfs3": (OURS, A4000, 20000 * MB, "TYPE=PFS3 SYSSIZE=60", True),
    "big-31":   (R31, A4000, 20000 * MB, "TYPE=FFS SYSSIZE=60", True),
}
FIRST = """FailAt 30
Stack 8000
Test:DiskSetup >Test:plan.txt DEV=scsi.device:0 PREPARE %s
echo >>Test:plan.txt "*Nrc $RC"
Test:DiskSetup >Test:run.txt DEV=scsi.device:0 PREPARE %s FORCE
echo >>Test:run.txt "*Nrc $RC"
Copy SYS: DH0: ALL CLONE QUIET
echo >>Test:run.txt "system copied $RC"
Copy Set: DH1: ALL CLONE QUIET BUF=200
echo >>Test:run.txt "files copied $RC"
Info >Test:info.txt
Test:DiskSetup >Test:again.txt DEV=scsi.device:0 INFO
Wait 6
echo >>Test:o "*Nended"
"""
LATER = """FailAt 30
Info >Test:info.txt
Assign >Test:assign.txt
Version >Test:version.txt FULL
MakeDir Test:b0 Test:b1
Copy DH0: Test:b0 ALL QUIET
echo >Test:rc.txt "$RC"
Copy DH1: Test:b1 ALL QUIET
echo >>Test:rc.txt "$RC"
echo >DH0:new%d "written %d"
echo >DH1:new%d "written %d"
Wait 6
echo >>Test:o "*Nended"
"""


def tree(d):
    r = {}
    for p, _, fs in os.walk(d):
        for x in fs:
            if not x.lower().endswith((".uaem", ".copperline")):
                r[os.path.relpath(os.path.join(p, x), d).replace("\\", "/").lower()] = open(os.path.join(p, x), "rb").read()
    return r


def testset():
    top = os.path.join(D, "set")
    if os.path.exists(top):
        return top
    r = random.Random(3)
    for i in range(12):
        os.makedirs(os.path.join(top + "x", "drawer%d" % i, "deep"))
        for k in range(30):
            open(os.path.join(top + "x", "drawer%d" % i, ("deep/" if k % 3 == 0 else "") + "file%d" % k), "wb").write(r.randbytes(r.choice([0, 1, 100, 488, 512, 513, 5000, 40000, 150000])))
    open(os.path.join(top + "x", "large"), "wb").write(r.randbytes(9 * MB + 77))
    os.rename(top + "x", top)
    return top


def text(t, name):
    p = os.path.join(t, name)
    return open(p, encoding="latin1").read() if os.path.exists(p) else "(no %s)" % name


def crc(img, first, last):
    c = 0
    with open(img, "rb") as g:
        g.seek(first)
        while first < last:
            d = g.read(min(MB, last - first))
            c = zlib.crc32(d, c)
            first += len(d)
    return c


def table(img):
    """the partitions: name -> (first byte, bytes, type, sectors of a block)"""
    r = {}
    with open(img, "rb") as g:
        def long(blk, off):
            g.seek(blk * 512 + off)
            return int.from_bytes(g.read(4), "big")
        for k in range(16):
            g.seek(k * 512)
            if g.read(4) == b"RDSK":
                break
        else:
            return r
        p = long(k, 28)
        while p != 0xffffffff:
            g.seek(p * 512 + 36)
            n = g.read(32)
            cyl = long(p, 128 + 12) * long(p, 128 + 20) * 512
            lo, hi = long(p, 128 + 36), long(p, 128 + 40)
            r[n[1:1 + n[0]].decode()] = (lo * cyl, (hi - lo + 1) * cyl, long(p, 128 + 64), long(p, 128 + 16))
            p = long(p, 16)
    return r


def one(name):
    rom, mach, size, args, live = CASES[name]
    bad, note = [], []
    img = os.path.join(D, name + ".img")
    bigtest.sparse(img, size)
    with open(img, "r+b") as g:             # the drive is not empty: the free part must stay as it is
        g.seek(size - 3 * MB)
        g.write(random.Random(1).randbytes(3 * MB))
        g.seek(0)
        g.write(random.Random(2).randbytes(8192))
    ide = [("[memory]", '[ide]\nmaster = "%s"\n\n[memory]' % img.replace("\\", "/"))]
    files = [os.path.join(b.OUT, "DiskSetup")] + ([SFS] if "TYPE=SFS" in args else [])
    top = testset()

    def boot(n, script, more=()):
        how = dict(mach, machine=mach["machine"] + ide + list(more))
        fast = () if how.get("cpu") == "68000" else ("--jit", "--cpu-clock", "100")
        t = b.boot(rom, "setup-%s-%d" % (name, n), script, files, 7200, prepare=f.plain, args=fast, done=("o", "\nended"), limit=int(os.environ.get("LIMIT", "280")), **how)
        if "ended" not in text(t, "o"):
            bad.append("start %d did not come to its end" % n)
        return t

    def compare(t, n, want):
        for d, w in zip(("b0", "b1"), want):
            h = tree(os.path.join(t, d))
            miss = [x for x in w if h.get(x) != w[x]]
            extra = [x for x in h if x not in w and not x.startswith("new")]
            if miss or extra or not w:
                bad.append("start %d: %s: %d of %d files are not right %s, %d too many %s" % (n, d, len(miss), len(w), miss[:4], len(extra), extra[:4]))
            for k in range(2, n):
                if h.get("new%d" % k) != b"written %d\n" % k:
                    bad.append("start %d: %s: the file of start %d" % (n, d, k))
        shutil.rmtree(os.path.join(t, "b0"), ignore_errors=True)
        shutil.rmtree(os.path.join(t, "b1"), ignore_errors=True)

    t = boot(1, FIRST % (args, args), more=[('volume = "Test"\nbootpri = -128\n', 'volume = "Test"\nbootpri = -128\n\n[[filesys]]\npath = "%s"\nvolume = "Set"\nbootpri = -128\n' % top.replace("\\", "/"))])
    for x, s in (("plan.txt", "Nothing was written"), ("plan.txt", "\nrc 5"), ("run.txt", "Done."), ("run.txt", "\nrc 0"), ("run.txt", "system copied 0"), ("run.txt", "files copied 0")):
        if s not in text(t, x):
            bad.append("start 1: %s has no %r: %s" % (x, s, text(t, x)[-900:]))
    want = tree(os.path.join(t, "..", "sys")), tree(top)
    p = table(img)
    note.append(" ".join("%s %d MB %08X/%d" % (n, x[1] // MB, x[2], x[3] * 512) for n, x in p.items()))
    if len(p) != 2:
        bad.append("the table has %s" % p)
        return name, bad, note
    front, end = crc(img, 0, p["DH0"][0]), sum(p["DH1"][:2])
    free = crc(img, end, size)
    if end < size:                          # what was there before
        k = max(end, size - 3 * MB) - (size - 3 * MB)
        with open(img, "rb") as g:
            g.seek(size - 3 * MB + k)
            if g.read() != random.Random(1).randbytes(3 * MB)[k:]:
                bad.append("the free part was written to")
    t = boot(2, LATER % (2, 2, 2, 2), more=[("bootpri = 6", "bootpri = -127")])
    a = text(t, "assign.txt")
    if not re.search(r"^SYS +System:", a, re.M):
        bad.append("start 2 did not come from the new partition: " + a[-500:])
    compare(t, 2, want)
    note.append(re.sub(r"\s+", " ", " ".join(x for x in text(t, "info.txt").split("\n") if x.startswith("DH"))))
    t = boot(3, LATER % (3, 3, 3, 3))
    compare(t, 3, want)
    if crc(img, 0, p["DH0"][0]) != front or crc(img, end, size) != free:
        bad.append("the table or the free part has changed since start 1")
    for n, (at, size_, kind, spb) in p.items():
        judge = {0x444F53: "fscheck", 0x504653: "pfscheck", 0x534653: "sfscheck"}.get(kind >> 8)
        if judge and spb == 1 and size_ < 2000 * MB:
            with open(img, "rb") as g:
                g.seek(at)
                faults, tr = __import__(judge).check(g.read(size_))
            if faults:
                bad.append("%s: %s" % (n, faults[:4]))
            note.append("%s: checked by %s.py, %d entries" % (n, judge, len(tr)))
    if not os.environ.get("KEEP"):
        os.remove(img)
    return name, bad, note


def main():
    os.makedirs(D, exist_ok=True)
    todo = sys.argv[1:] or [n for n, c in CASES.items() if c[0]]
    todo = [n for n in todo if "sfs" not in n or SFS or print(n, "left out: SFS= is not set")]
    testset()
    fails = 0
    with cf.ThreadPoolExecutor(int(os.environ.get("JOBS", "2"))) as ex:
        for name, bad, note in ex.map(one, todo):
            fails += bool(bad)
            print("%-10s %s  %s" % (name, "FAIL" if bad else "ok  ", "; ".join(note)) + "".join("\n    " + x for x in bad), flush=True)
    print("%d of %d passed" % (len(todo) - fails, len(todo)))
    return fails > 0


if __name__ == "__main__":
    sys.exit(main())
