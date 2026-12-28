#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""otherdefrag.py [VOLUME...] - out/DiskDefrag on the volumes of PFS3 that their own handler made (fsvol.py make -> out/vol), in vamos (run it in WSL). SFS is defragmented by its own handler: fsvol.py defrag.
Right means: tests/pfscheck.py finds the volume whole, with the same files, contents, dates, comments and links; every file is in one piece. Then the power is cut CUTS times (default 24) as in
defragtest.py: the volume must be whole at once, or carry the mark in the root block and be whole when DiskDefrag has finished its step. FULL=1: the volume is first filled up to a few free blocks. KEEP=1: one that was cut off in the middle of a step -> out/vol/cut.vol."""
import concurrent.futures as cf
import os
import random
import shutil
import struct
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pfscheck
from defragtest import OUT, cut, log, run

CUTS = int(os.environ.get("CUTS", "24"))


def look(d):
    f, t = pfscheck.check(d)
    n = {v["anode"]: p for p, v in t.items()}
    return f, {p: {k: (n.get(v) if k == "link" and v and o["type"] in (-4, 4) else bool(v) if k == "link" else v) for k, v in o.items() if k != "pieces"} for p, o in t.items()}, sum(o.get("pieces", 0) > 1 for o in t.values())


def same(a, b):
    return [p for p in set(a) | set(b) if a.get(p) != b.get(p)][:4]


def fill(d, left):
    """a volume with only so many free blocks: one more file of single pieces is too much work here, so the free ones become part of the last anode of nothing: they are marked as in use by a file 'full'"""
    v = pfscheck.Vol(d)
    v.run()
    free = [k for k in range(v.last + 1, v.size) if k not in v.main]
    runs, d = [], bytearray(d)
    for k in free[:len(free) - left]:
        if runs and runs[-1][0] + runs[-1][1] == k:
            runs[-1][1] += 1
        else:
            runs.append([k, 1])
    at = {}
    for q, b in v.ab.items():
        at[q] = next(k for k, w in v.res.items() if w == "anode block" and d[k * 512:k * 512 + v.rbs] == b)
    spare = [(q, o) for q in sorted(at) for o in range(v.nper) if (q, o) > (0, 5) and v.anode(q << 16 | o) == (0, 0, 0) and (q << 16 | o) not in v.anodes]
    runs = runs[:len(spare)]
    for i, (k, n) in enumerate(runs):
        nx = spare[i + 1][0] << 16 | spare[i + 1][1] if i + 1 < len(runs) else 0
        a = at[spare[i][0]] * 512 + 16 + spare[i][1] * 12
        d[a:a + 12] = struct.pack(">3I", n, k, nx)
    size = sum(n for _, n in runs) * 512
    e = bytearray(struct.pack(">BbIIHHHBB", 0, -3, spare[0][0] << 16 | spare[0][1], size, 1, 1, 1, 0, 4) + b"full" + b"\0\0") + b"\0\0"
    e[0] = len(e)
    k = v.anode(5)
    while k:                                # into the root drawer
        b = d[k[1] * 512:k[1] * 512 + v.rbs]
        x = 20
        while b[x]:
            x += b[x]
        if x + len(e) + 2 < v.rbs:
            d[k[1] * 512 + x:k[1] * 512 + x + len(e)] = e
            break
        k = v.anode(k[2]) if k[2] else None
    with tempfile.TemporaryDirectory() as t:        # the maps
        shutil.copy(os.path.join(OUT, "DiskRepair"), t)
        open(os.path.join(t, "d"), "wb").write(d)
        rc, o = run(t, "d", "REPAIR", "NOUNDO", prog="DiskRepair")
        assert not rc, o[-500:]
        return open(os.path.join(t, "d"), "rb").read()


def one(v):
    src = open(os.path.join(OUT, "vol", v + ".vol"), "rb").read()
    if os.environ.get("FULL"):
        src = fill(src, int(os.environ["FULL"]))
    r, bad, m = random.Random(v + os.environ.get("SEED", "")), [], 0
    faults, want, broken = look(src)
    if faults:
        return v, "not whole", faults
    with tempfile.TemporaryDirectory() as t:
        for x in ("DiskDefragT", "DiskDefrag", "DiskRepair"):
            shutil.copy(os.path.join(OUT, x), t)
        f = os.path.join(t, "d")
        open(f, "wb").write(src)
        rc, o0 = run(t, "d")
        if open(f, "rb").read() != src or rc != 5:
            bad.append("without START: rc %d" % rc)
        rc, o = run(t, "d", "START", "LOG=log")
        new = open(f, "rb").read()
        faults, have, left = look(new)
        if rc not in (0, 5) or faults or same(want, have) or left and "too full" not in o:
            return v, o, bad + ["rc %d, %s, %s, %d in pieces" % (rc, faults[:3], same(want, have), left)]
        rc, o2 = run(t, "d", "START", prog="DiskDefrag")
        if "Nothing to do" not in o2 and "too full" not in o:
            bad.append("not finished: " + o2[-300:])
        w = log(os.path.join(t, "log"))

        def look2(c, what):
            faults, have, _ = look(c)
            if faults or same(want, have):
                bad.append("%s: %s %s" % (what, faults[:3], same(want, have)))
        for _ in range(CUTS):
            c, x = cut(src, w, r, 2)
            if c[1024:1028] == b"OKDF":
                m += 1
                if os.environ.get("KEEP"):
                    open(os.path.join(OUT, "vol", "cut.vol"), "wb").write(c)
                open(f, "wb").write(c)
                rc, o3 = run(t, "d", prog="DiskRepair")
                if rc != 10 or "defragmented" not in o3:
                    bad.append("DiskRepair takes it: " + o3[-200:])
                rc, o3 = run(t, "d", "START", "LOG=log2")
                e = open(f, "rb").read()
                look2(e, "cut before %d of %d, finished rc %d" % (x, len(w), rc))
                c, x = cut(c, log(os.path.join(t, "log2")), r, 2)
                if c[1024:1028] == b"OKDF":
                    open(f, "wb").write(c)
                    run(t, "d", "START")
                    c = open(f, "rb").read()
                look2(c, "cut while it was finished")
            else:
                look2(c, "cut before %d of %d" % (x, len(w)))
    return v, "%s\n%s | %d writes, %d cuts, %d in the middle of a step" % (o0, o[-330:], len(w), CUTS, m), bad


if __name__ == "__main__":
    with cf.ThreadPoolExecutor(3) as ex:
        n = 0
        for v, o, bad in ex.map(one, sys.argv[1:] or ["pfs-a", "pfs-b", "pfs-c"]):
            print("%s: %s\n   %s" % (v, bad[:5] or "right", o.replace("\r", "\n").replace("\n", "\n   ")))
            n += bool(bad)
    sys.exit(n)
