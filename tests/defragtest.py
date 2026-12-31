#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""defragtest.py IMAGE... - out/DiskDefrag on disk images, in vamos (run it in WSL). Each disk is first scattered at random by out/DiskDefragT, then put in order; both keep a log of all they write.
Right means: tests/fscheck.py finds the disk whole after both, with the same files, dates, comments and links; every file is in one piece.
Then the power is cut CUTS times at a random place in each log (default 12), and as often in the finishing itself. What was written since the last CMD_UPDATE may be on the disk or not, in
any mixture. BAD=1: one of the free blocks cannot be written. KEEP=1: the scattered disk and one from the middle of the work go to out/defrag. The disk must be whole at once, or carry the mark and be whole when DiskDefrag has finished its step; never anything else."""
import concurrent.futures as cf
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fscheck

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "out")
VAMOS = [os.path.expanduser("~/amitools-venv/bin/vamos"), "-q", "-s", "64", "-m", "8192"]
CUTS = int(os.environ.get("CUTS", "12"))


def look(d, half=False):
    """faults, and what is on the disk, without the block numbers. half: in the middle of it chains need not be in ascending order"""
    f, t = fscheck.check(d)
    if half:
        f = [x for x in f if "chain not in order" not in x]
    path = {x["key"]: p for p, x in t.items() if "key" in x}
    return f, {p: {k: (path.get(v) if k in ("links", "real") else v) for k, v in x.items() if k != "key"} for p, x in t.items() if p}


def same(a, b):
    r = [p for p in set(a) | set(b) if a.get(p) != b.get(p)]
    return ["%s: %s" % (p, [k for k in a[p] if a[p][k] != b[p].get(k)] if p in a and p in b else "gone or new") for p in r[:4]]


def run(t, img, *a, prog="DiskDefragT"):
    shutil.rmtree(os.path.join(t, ".vamos"), ignore_errors=True)
    try:
        p = subprocess.run(VAMOS + [prog, img, *a], cwd=t, capture_output=True, timeout=90, env=dict(os.environ, HOME=t))
        return p.returncode, (p.stdout + p.stderr).decode("latin1")
    except subprocess.TimeoutExpired as e:
        return 99, "DOES NOT END\n" + (e.stdout or b"").decode("latin1")[-600:]


def log(path, bs=512):
    """[(first block, data) or None for CMD_UPDATE]"""
    d, r, i = open(path, "rb").read(), [], 0
    while i < len(d):
        at, n = struct.unpack(">2I", d[i:i + 8])
        r.append((at, d[i + 8:i + 8 + n * bs]) if n else None)
        i += 8 + n * bs
    return r


def empty(d, bs=512):
    """the free blocks of a disk of up to 25 bitmap blocks"""
    r, n, W = [], len(d) // bs, bs // 4
    bits = (W - 1) * 32
    root = struct.unpack(">%dI" % W, d[(n + 1) // 2 * bs:(n + 1) // 2 * bs + bs])
    for i in range((n - 2 + bits - 1) // bits):
        m = struct.unpack(">%dI" % W, d[root[W - 49 + i] * bs:root[W - 49 + i] * bs + bs])
        r += [k for k in range(2 + i * bits, min(n, 2 + i * bits + bits)) if m[1 + (k - 2) % bits // 32] >> (k - 2) % 32 & 1]
    return r


def cut(before, w, r, mark=0, bs=512):
    """the disk when the power went before write number x: a mark in the boot block, so that half of the cuts are at the few places where it matters"""
    marks = [i for i, x in enumerate(w) if x and x[0] == mark]
    x = r.choice(marks) + r.randrange(-3, 12) if marks and r.random() < .6 else r.randrange(len(w) + 1)
    x = max(0, min(len(w), x))
    d, flush = bytearray(before), max([i for i in range(x) if w[i] is None], default=-1)
    how = r.choice([1, 1, .5, .1])
    for i in range(x):
        if w[i]:
            at, data = w[i]
            for k in range(0, len(data), 512):
                if i < flush or r.random() < how:
                    d[at * bs + k:at * bs + k + 512] = data[k:k + 512]
    return bytes(d), x


def one(path):
    src = open(path, "rb").read()
    bs = fscheck.size(src)
    src = src[:4] + random.Random(9).randbytes(2 * bs - 4) + src[2 * bs:]           # boot code
    bad, note = [], ""
    faults, want = look(src)
    if faults:
        return path, "not whole, left out", []
    r = random.Random(path + os.environ.get("SEED", ""))
    n = m = 0
    with tempfile.TemporaryDirectory() as t:
        for x in ("DiskDefragT", "DiskDefrag", "DiskRepair"):
            shutil.copy(os.path.join(OUT, x), t)
        d = src
        for what in ("scatter", "order"):
            f = os.path.join(t, "d.adf")
            open(f, "wb").write(d)
            holes = empty(d, bs) if what == "order" and os.environ.get("BAD") else 0
            rc, o = run(t, "d.adf", "START", "LOG=log", *(["BAD=%d" % r.choice(holes)] if holes else []), *(["SCATTER=%d" % r.randrange(1, 1 << 30)] if what == "scatter" else []))
            new = open(f, "rb").read()
            if os.environ.get("KEEP") and what == "scatter":
                open(os.path.join(OUT, "defrag", "scatter-" + os.path.basename(path)), "wb").write(new)
            if "left out" in o:
                note += "bad block left out; "
            if "too full" in o:
                note += "%s: too full; " % what
                rc = 0
            faults, have = look(new)
            if new[:2 * bs] != src[:2 * bs]:
                faults.append("the boot blocks are others")
            if rc or faults or same(want, have):
                bad.append("%s: rc %d, %s, %s\n      %s" % (what, rc, faults[:3], same(want, have), o[-900:].replace("\r", "\n")))
                return path, note, bad
            if what == "order":
                note += o.split("\n")[-3].strip()
                if ", 0 of them" not in o.split("\n")[-3] and "1 of them" not in o.split("\n")[-3] and "too full" not in o and not ("cannot be written" in o and "2 of them" in o.split("\n")[-3]):
                    bad.append("still in pieces: " + o[-300:])
                rc, o = run(t, "d.adf", prog="DiskDefrag")
                if rc and "too full" not in note and "bad block" not in note:
                    bad.append("not finished: rc %d %s" % (rc, o[-300:]))
            w = log(os.path.join(t, "log"), bs)
            for _ in range(CUTS if w else 0):
                c, x = cut(d, w, r, 0, bs)
                n += 1
                f = os.path.join(t, "c.adf")
                if c[:4] == b"OKDF":
                    m += 1
                    open(f, "wb").write(c)
                    rc, o = run(t, "c.adf", prog="DiskRepair")
                    if rc != 10 or "defragmented" not in o:
                        bad.append("DiskRepair takes it: %s" % o[-200:])
                    rc, o = run(t, "c.adf", "START", "LOG=log2")
                    e = open(f, "rb").read()
                    faults, have = look(e, rc == 5)
                    if rc not in (0, 5) or faults or same(want, have):
                        bad.append("%s, cut before write %d of %d, finished: rc %d, %s, %s\n      %s" % (what, x, len(w), rc, faults[:3], same(want, have), o[-400:]))
                    c, x = cut(c, log(os.path.join(t, "log2"), bs), r, 0, bs)          # and once more while it is finished
                    if c[:4] == b"OKDF":
                        open(f, "wb").write(c)
                        rc, o = run(t, "c.adf", "START")
                        c = open(f, "rb").read()
                        if c[:3] != b"DOS":
                            bad.append("finishing again: rc %d %s" % (rc, o[-500:]))
                faults, have = look(c, True)
                if c[:2 * bs] != src[:2 * bs]:
                    faults.append("the boot blocks are others")
                if os.environ.get("KEEP") and what == "order" and any("not in order" in y for y in fscheck.check(c)[0]):
                    open(os.path.join(OUT, "defrag", "half-" + os.path.basename(path)), "wb").write(c)
                if faults or same(want, have):
                    bad.append("%s, cut before write %d of %d: %s, %s" % (what, x, len(w), faults[:3], same(want, have)))
            d = new
    return path, note + " | %d cuts, %d in the middle of a step" % (n, m), bad


if __name__ == "__main__":
    with cf.ThreadPoolExecutor(int(os.environ.get("JOBS", "16"))) as ex:
        res = list(ex.map(one, sys.argv[1:]))
    for path, note, bad in res:
        if bad or os.environ.get("SHOW"):
            print("%s: %s\n   %s" % (os.path.basename(path), note, "\n   ".join(bad[:4])))
    print("%d images, %d wrong, %d not whole to begin with, %d too full" % (len(res), sum(1 for x in res if x[2]), sum("whole, left" in x[1] for x in res), sum("too full" in x[1] for x in res)))
    sys.exit(any(x[2] for x in res))
