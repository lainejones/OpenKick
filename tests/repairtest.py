#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""repairtest.py FIRST LAST [KIND...] - out/DiskRepair on damaged disks, in vamos (run it in WSL). Each number is another random damage to out/fs/DOSn.adf (fstest.py make).
Right means: tests/fscheck.py finds the repaired disk whole; every file of which no block was hit is there with its contents, wherever; the check alone changes nothing; the undo file gives
the damaged disk back, bit for bit.
VOL=file: another disk instead, with blocks of any size (fsblk.py make).
repairtest.py IMAGE... - the same with these images as they are, and again with DELETED, and COPY: what is copied off must be what the repaired disk has."""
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


def blocks(d, k, bs=512):
    """header, lists and data of the file with header k"""
    W = bs // 4
    r, b = [k], struct.unpack(">%dI" % (bs // 4), d[k * bs:k * bs + bs])
    while True:
        r += [x for x in b[6:W - 50] if x]
        if not b[W - 2]:
            return r
        r.append(b[W - 2])
        b = struct.unpack(">%dI" % (bs // 4), d[b[W - 2] * bs:b[W - 2] * bs + bs])


def fix(d, k, bs=512, at=20):
    d[k * bs + at:k * bs + at + 4] = b"\0" * 4
    d[k * bs + at:k * bs + at + 4] = struct.pack(">I", -sum(struct.unpack(">%dI" % (bs // 4), d[k * bs:k * bs + bs])) & 0xffffffff)


def damage(d, r, heads, used, bs=512):
    """one fault; which blocks were changed, and what it was"""
    n, W = len(d) // bs, bs // 4
    root = (n + 1) // 2
    what = r.choice(["zero", "noise", "long", "long", "long", "longsum", "longsum", "longsum", "pointer", "pointer", "pointer", "copy", "root", "map", "boot", "flag", "far"])
    k = r.choice(heads if r.random() < .7 else used)
    if what in ("root", "flag"):
        k = root
    if what == "zero":
        d[k * bs:k * bs + bs] = bytes(bs)
    elif what == "noise":
        d[k * bs:k * bs + bs] = r.randbytes(bs)
    elif what in ("long", "longsum", "far"):
        d[k * bs + (a := r.randrange(W) * 4):k * bs + a + 4] = struct.pack(">I", r.choice([0, 1, r.randrange(1 << 32), r.randrange(n), n, n + 5, 0xffffffff]))
        if what == "longsum":
            fix(d, k, bs)
    elif what == "pointer":             # to another block that is in use, with a right checksum: two owners
        k = r.choice(heads)
        a = r.choice(list(range(6, W - 50)) + [W - 4, W - 2] * (8 * W // 128))
        d[k * bs + a * 4:k * bs + a * 4 + 4] = struct.pack(">I", r.choice(used))
        fix(d, k, bs)
    elif what == "copy":
        x = r.choice(used)
        d[k * bs:k * bs + bs] = d[x * bs:x * bs + bs]
    elif what == "root":
        d[k * bs:k * bs + bs] = r.choice([bytes(bs), r.randbytes(bs)])
    elif what == "map":
        k = struct.unpack(">I", d[root * bs + bs - 196:root * bs + bs - 192])[0]
        if 2 <= k < n:
            d[k * bs:k * bs + bs] = r.choice([bytes(bs), r.randbytes(bs), b"\xff" * bs])
    elif what == "boot":
        k = 0
        d[:4] = r.choice([bytes(4), b"NDOS"])
    elif what == "flag":
        d[k * bs + bs - 200:k * bs + bs - 196] = bytes(4)
        fix(d, k, bs)
    return k, "%s %d" % (what, k)


def go(kind, seed):
    src = open(os.environ.get("VOL") or os.path.join(OUT, "fs", "DOS%d.adf" % kind), "rb").read()
    bs = fscheck.size(src)
    faults, before = fscheck.check(src)
    r = random.Random(seed * 10 + kind)
    objs = {o["key"]: (p, o) for p, o in before.items() if p}
    heads = [(len(src) // bs + 1) // 2] + list(objs)
    used = sorted({x for k, (p, o) in objs.items() if o["type"] == -3 for x in blocks(src, k, bs)} | set(heads))
    d, hit, story = bytearray(src), set(), []
    for _ in range(r.choice([1, 1, 1, 2, 3, 6])):
        k, s = damage(d, r, heads, used, bs)
        hit.add(k)
        story.append(s)
    d = bytes(d)
    with tempfile.TemporaryDirectory() as t:
        img = os.path.join(t, "d.adf")
        shutil.copy(os.path.join(OUT, "DiskRepair"), t)

        def run(*a):
            shutil.rmtree(os.path.join(t, ".vamos"), ignore_errors=True)
            try:
                p = subprocess.run(VAMOS + ["DiskRepair", "d.adf", *a], cwd=t, capture_output=True, timeout=40, env=dict(os.environ, HOME=t))
            except subprocess.TimeoutExpired as e:
                return 99, "DOES NOT END\n" + (e.stdout or b"").decode("latin1")[-1500:]
            return p.returncode, (p.stdout + p.stderr).decode("latin1")
        size = ["BLOCKSIZE=%d" % bs] if bs > 512 else []       # the root may be gone
        open(img, "wb").write(d)
        bad = []
        rc0, o0 = run(*size)
        if open(img, "rb").read() != d:
            bad.append("the check changed the disk")
        rc, o = run("REPAIR", "UNDO=undo", *size)
        after = open(img, "rb").read()
        f, tree = fscheck.check(after, bs=bs)
        if rc:
            bad.append("rc %d" % rc)
        if f:
            bad.append("not whole: %s" % f[:4])
        if rc0 == 0 and fscheck.check(d, bs=bs)[0]:
            bad.append("the check missed: %s" % fscheck.check(d, bs=bs)[0][:3])
        have = {(x["name"].lower(), x["data"]) for x in tree.values() if x.get("data") is not None}
        names = {x["name"].lower().split(b"~")[0] for x in tree.values()}
        gone = [p for k, (p, x) in objs.items() if x["type"] == -3 and not hit & set(blocks(src, k, bs)) and (x["name"].lower(), x["data"]) not in have
                and not any(v == x["data"] and n.split(b"~")[0] == x["name"].lower()[:19] for n, v in have)]
        if gone:
            bad.append("files gone: %d %s" % (len(gone), gone[:4]))
        if os.path.exists(os.path.join(t, "undo")):
            run("RESTORE=undo", *size)
            if open(img, "rb").read() != d:
                bad.append("undo gives another disk")
        elif after != d:
            bad.append("changed without an undo file")
    return kind, seed, story, bad, o0 if not bad else o


def tool(t, *a):
    shutil.rmtree(os.path.join(t, ".vamos"), ignore_errors=True)
    try:
        p = subprocess.run(VAMOS + ["DiskRepair", *a], cwd=t, capture_output=True, timeout=30, env=dict(os.environ, HOME=t))
        return p.returncode, (p.stdout + p.stderr).decode("latin1")
    except subprocess.TimeoutExpired:
        return 99, "DOES NOT END"


def given(path):
    src = open(path, "rb").read()
    faults, before = fscheck.check(src)
    bad, note = [], "%d faults" % len(faults)
    with tempfile.TemporaryDirectory() as t:
        shutil.copy(os.path.join(OUT, "DiskRepair"), t)
        for extra in ([], ["DELETED"]):
            img = os.path.join(t, "d.adf")
            open(img, "wb").write(src)
            for x in ("undo", "copy"):
                if os.path.isdir(os.path.join(t, x)):
                    shutil.rmtree(os.path.join(t, x))
                elif os.path.exists(os.path.join(t, x)):
                    os.remove(os.path.join(t, x))
            rc, o = tool(t, "d.adf", "REPAIR", "UNDO=undo", "COPY=copy", *extra)
            f, tree = fscheck.check(open(img, "rb").read())
            w = " with DELETED" if extra else ""
            if f or rc:
                bad.append("rc %d%s: %s %s" % (rc, w, f[:3], o[-300:]))
            lost = [p for p, x in before.items() if x.get("data") is not None and not any(y.get("data") == x["data"] for y in tree.values())]
            if lost and not faults:
                bad.append("gone%s: %s" % (w, lost[:4]))
            here = {}
            subprocess.run(["chmod", "-R", "u+rwX", os.path.join(t, "copy")], capture_output=True)      # the protection bits came along
            for r, _, fs in os.walk(os.path.join(t, "copy")):
                for x in fs:
                    here[open(os.path.join(r, x), "rb").read()] = 1
            missing = [p for p, x in tree.items() if x.get("data") is not None and x["data"] not in here]
            if missing:
                bad.append("not copied%s: %s" % (w, missing[:4]))
            note += ", %d entries%s" % (len(tree) - 1, w)
            if os.path.exists(os.path.join(t, "undo")):
                tool(t, "d.adf", "RESTORE=undo")
                if open(img, "rb").read() != src:
                    bad.append("undo gives another disk" + w)
    return path, note, bad


if __name__ == "__main__":
    if not sys.argv[1].isdigit():
        with cf.ThreadPoolExecutor(10) as ex:
            r = list(ex.map(given, sys.argv[1:]))
        for path, note, bad in r:
            if bad:
                print("%s: %s\n   %s" % (path, note, "\n   ".join(bad)))
        print("%d images, %d wrong" % (len(r), sum(1 for x in r if x[2])))
        sys.exit(any(x[2] for x in r))
    a = [int(x) for x in sys.argv[1:]]
    kinds = [0] if os.environ.get("VOL") else a[2:] or range(6)
    wrong = done = 0
    with cf.ThreadPoolExecutor(10) as ex:
        for kind, seed, story, bad, o in ex.map(lambda x: go(*x), [(k, s) for s in range(a[0], a[1] + 1) for k in kinds]):
            done += 1
            if bad:
                wrong += 1
                if wrong <= int(os.environ.get("SHOW", "8")):
                    print("DOS%d %d: %s\n   %s\n      %s" % (kind, seed, story, "\n   ".join(bad), "\n      ".join(o.split("\n")[:int(os.environ.get("LINES_", "14"))])))
    print("%d disks, %d wrong" % (done, wrong))
    sys.exit(bool(wrong))
