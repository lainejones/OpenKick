#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""fsspeed.py [KIND...] - the work of tests/fsreal.py on the emulated floppy drive, whose times are like a real one's: 3.1's file system and out/ffs.mod side by side, in seconds.
BUFFERS=30. SPY=1: every request to the drive goes to out/boot/speed-*/test/spy. ONLY=ours leaves 3.1 out (its times are kept in out/fs/speed-N.txt). Then both disks go through fscheck.py. MODEL="A500Plus 68000": the small machine."""
import concurrent.futures as cf
import os
import re
import shutil
import sys

import boottest as b
import fscheck
import fsmount as m
import fstest as f

RUN = """FailAt 30
Stack 8000
%s
Copy Test:big RAM:big
MakeDir RAM:s
Copy Test:s/#? RAM:s QUIET
Copy C:Copy RAM:Copy
Copy C:List RAM:List
Copy Test:fsreal RAM:fsreal
{spy}RAM:fsreal >>RAM:o STAMP big
RAM:Copy RAM:big {0}:big
RAM:fsreal >>RAM:o STAMP flush
Wait 2
RAM:fsreal >>RAM:o STAMP small
RAM:Copy RAM:s {0}:small ALL QUIET
RAM:fsreal >>RAM:o STAMP twice
RAM:Copy {0}:big {0}:twice
RAM:fsreal >>RAM:o STAMP read
RAM:Copy {0}:big RAM:x
RAM:fsreal >>RAM:o STAMP list
RAM:List >RAM:l {0}: ALL
RAM:fsreal >>RAM:o STAMP tidy
Wait 12
RAM:fsreal >>RAM:o STAMP end
{kill}Copy RAM:x Test:x
echo >>RAM:o "ended"
Copy RAM:o Test:out.txt
"""


def one(side, n):
    ml = os.path.join(b.OUT, "fs", "s%s%s" % (side, n))
    shutil.rmtree(ml, ignore_errors=True)
    os.makedirs(os.path.join(ml))
    adf = os.path.join(ml, "disk.adf")
    shutil.copy(os.path.join(b.OUT, "fs", "empty%d.adf" % n), adf)
    data = expect()
    open(os.path.join(ml, "big"), "wb").write(data["big"])
    files = [os.path.join(ml, "big"), os.path.join(b.OUT, "fsreal"), os.path.join(b.OUT, "ffs.mod")]
    how, rom, mach = {}, f.ROM, [("[memory]", '[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = false\n\n[memory]' % adf.replace("\\", "/"))]
    if os.environ.get("MODEL"):
        prof, cpu = os.environ["MODEL"].split()
        mach += [('profile = "A4000"', 'profile = "%s"' % prof), ('motherboard = "8M"\n', "")]
        how, rom = dict(cpu=cpu, fpu=False), os.path.join(b.OUT, "..", "roms", "A2000.40.63.rom")
    buf = int(os.environ.get("BUFFERS", "30"))
    open(os.path.join(ml, "mountlist"), "w", newline="\n").write((m.MOUNT % ("FileSystem = Test:ffs.mod\n", -1, n)).replace("Buffers = 10", "Buffers = %d" % buf))
    for k, v in data.items():
        if k != "big":
            open(os.path.join(ml, k), "wb").write(v)
    small = [os.path.join(ml, k) for k in data if k != "big"]
    run = RUN.replace("Copy Test:s/#? RAM:s QUIET", "Copy Test:s0#? RAM:s QUIET\nCopy Test:s1#? RAM:s QUIET\nCopy Test:s2#? RAM:s QUIET")
    run = (run % ("Mount XX: FROM Test:mountlist" if side == "ours" else "AddBuffers DF0: %d" % (buf - 5))).replace("{spy}", "Run >NIL: <NIL: RAM:fsreal SPY RAM:spy\nWait 1\n" if os.environ.get("SPY") else "").replace("{kill}", "Break `Status COMMAND RAM:fsreal`\nWait 4\nCopy RAM:spy Test:spy\n" if os.environ.get("SPY") else "").replace("{0}", "XX" if side == "ours" else "DF0")
    t = b.boot(rom, "speed-%s%d" % (side, n), "Execute Test:work\n", files + [os.path.join(ml, "mountlist")] + small + [script(ml, run)], 900, prepare=f.plain, done=("out.txt", "\nended"),
               limit=int(os.environ.get("LIMIT", "110")), machine=mach, **how)
    o = open(os.path.join(t, "out.txt"), encoding="latin1").read() if os.path.exists(os.path.join(t, "out.txt")) else ""
    at = [(x[1], int(x[2])) for x in re.finditer(r"@(\w+) (\d+)", o)]
    d = open(adf, "rb").read()
    bad, tree = fscheck.check(d)
    x = os.path.join(t, "x")
    if "\nended" not in o:
        bad.append("did not finish: " + o[-200:])
    elif not (tree.get("/big", {}).get("data") == tree.get("/twice", {}).get("data") == data["big"] == open(x, "rb").read()) or len([p for p in tree if p.startswith("/small/")]) != len(data) - 1:
        bad.append("contents wrong")
    return {p[0]: (q[1] - p[1]) / 50 for p, q in zip(at, at[1:])}, bad


def script(ml, run):
    p = os.path.join(ml, "work")
    open(p, "w", newline="\n").write(run)
    return p


def expect():
    import random
    r = random.Random(7)
    g = {"big": r.randbytes(200000)}
    for i in range(30):
        g["s%02d" % i] = r.randbytes(r.randrange(100, 4000))
    return g


def empties():
    """disks that 3.1 has formatted, with nothing on them"""
    need = [n for n in range(6) if not os.path.exists(os.path.join(b.OUT, "fs", "empty%d.adf" % n))]
    import struct
    for n in need:
        d = bytearray(open(os.path.join(f.OUT, "DOS%d.adf" % n), "rb").read())
        d[1024:] = bytes(len(d) - 1024)

        def put(k, w, at):
            w[at] = 0
            w[at] = -sum(w) & 0xffffffff
            d[k * 512:k * 512 + 512] = struct.pack(">128I", *w)
        root = [0] * 128
        root[0], root[3], root[78], root[79], root[127] = 2, 72, 0xffffffff, 881, 1
        root[105:108] = root[121:124] = root[118:121] = [17000, 1, 1]
        root[108:110] = struct.unpack(">2I", b"\5Empty\0\0")
        used = {880, 881} | ({882} if n > 3 else set())
        if n > 3:
            root[126] = 882
            put(882, [33, 882, 880] + [0] * 125, 5)
        w = [0] * 128
        for k in range(2, 1760):
            if k not in used:
                w[1 + (k - 2) // 32] |= 1 << (k - 2) % 32
        put(880, root, 5)
        put(881, w, 0)
        assert not fscheck.check(bytes(d))[0], fscheck.check(bytes(d))[0]
        open(os.path.join(b.OUT, "fs", "empty%d.adf" % n), "wb").write(d)


if __name__ == "__main__":
    empties()
    kinds = [int(x) for x in sys.argv[1:]] or [0, 1, 5]
    tag = "%s%s" % (os.environ.get("MODEL", "").replace(" ", ""), os.environ.get("BUFFERS", "30"))
    keep = lambda n: os.path.join(b.OUT, "fs", "speed-%s-%d.txt" % (tag, n))
    jobs = [("ours", n) for n in kinds] + [("ref", n) for n in kinds if not (os.environ.get("ONLY") and os.path.exists(keep(n)))]
    with cf.ThreadPoolExecutor(6) as ex:
        r = dict(zip(jobs, ex.map(lambda j: one(*j), jobs)))
    wrong = 0
    print("%-14s" % "seconds" + "".join("%8s" % x for x in ("big", "flush", "small", "twice", "read", "list", "tidy")))
    for n in kinds:
        if ("ref", n) in r and not r["ref", n][1]:
            open(keep(n), "w").write(repr(r["ref", n][0]))
        for s in ("ref", "ours"):
            t, bad = r[s, n] if (s, n) in r else (eval(open(keep(n)).read()), [])
            print("DOS%d %-9s" % (n, "3.1" if s == "ref" else "ours") + "".join("%8.1f" % t.get(x, -1) for x in ("big", "flush", "small", "twice", "read", "list", "tidy")), bad[:3] or "")
            wrong |= bool(bad)
    sys.exit(wrong)
