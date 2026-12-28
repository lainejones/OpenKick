#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""othertest.py FIRST LAST [VOLUME...] - out/DiskRepair on damaged volumes of PFS3 and SFS, in vamos (run it in WSL). The volumes were made by their own handlers (fsvol.py make -> out/vol).
Each number is another random damage. Right means: tests/pfscheck.py or sfscheck.py finds the repaired volume whole; every file of which no block was hit is there with its contents, wherever;
the check alone changes nothing; the undo file gives the damaged volume back, bit for bit. othertest.py clean: the volumes as they are must be in order, and COPY gives every file.
FAULTS=n: so many at once (else 1 to 4). KEEP=1: what went wrong goes to out/bad."""
import concurrent.futures as cf
import os
import random
import re
import shutil
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pfscheck
import sfscheck

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "out")
VAMOS = [os.path.expanduser("~/amitools-venv/bin/vamos"), "-q", "-s", "64", "-m", "8192"]
VOLS = ["pfs-a", "pfs-b", "pfs-c", "sfs-a", "sfs-b", "sfs-c"]


def run(t, *a, prog="DiskRepair", limit=170):
    shutil.rmtree(os.path.join(t, ".vamos"), ignore_errors=True)
    try:
        p = subprocess.run(VAMOS + [prog, *a], cwd=t, capture_output=True, timeout=limit, env=dict(os.environ, HOME=t))
        return p.returncode, (p.stdout + p.stderr).decode("latin1")
    except subprocess.TimeoutExpired as e:
        return 99, "DOES NOT END\n" + (e.stdout or b"").decode("latin1")[-600:]


def judge(v):
    return pfscheck if v[0] == "p" else sfscheck


def places(v, d):
    """the blocks that are no data: [(first sector, sectors, what)], and for each file its sectors"""
    x = judge(v).Vol(d)
    x.run()
    if v[0] == "p":
        meta = [(k, x.rc, w) for k, w in x.res.items() if w != "root"] + [(2, 1, "root"), (3, 1, "reserved map"), (0, 1, "boot")]
        own = {}
        for k, w in x.main.items():
            own[k] = w
        return meta, own
    s = x.bs // 512
    meta = [(k * s, s, w) for k, w in x.adm.items()] + [(0, s, "root"), ((x.total - 1) * s, s, "root"), (x.bm * s, s, "map")]
    return meta, {k * s + j: w for k, w in x.used.items() if w not in ("start", "end", "map", "admin space") for j in range(s)}


def fix(d, at, n):
    d[at + 4:at + 8] = bytes(4)
    d[at + 4:at + 8] = struct.pack(">I", ~sum(struct.unpack(">%dI" % (n // 4), d[at:at + n])) & 0xffffffff)


def damage(v, d, r, meta, total):
    k, n, w = r.choice(meta)
    if r.random() < .5:                     # a kind first: there are far more anode blocks than others
        kinds = sorted({re.split(r" of | dir| soft|directory", x[2])[0] for x in meta})
        kind = r.choice(kinds)
        k, n, w = r.choice([x for x in meta if x[2].startswith(kind)])
    at, n = k * 512, n * 512
    what = r.choice(["zero", "noise", "sector", "long", "long", "long", "longsum", "longsum", "longsum", "bit", "bit", "copy"])
    if what == "zero":
        d[at:at + n] = bytes(n)
    elif what == "noise":
        d[at:at + n] = r.randbytes(n)
    elif what == "sector":
        a = r.randrange(n // 512) * 512
        d[at + a:at + a + 512] = r.choice([bytes(512), r.randbytes(512)])
    elif what in ("long", "longsum", "bit"):
        for _ in range(100):                # where something is
            a = r.randrange(n // 4) * 4
            if any(d[at + a:at + a + 4]):
                break
        if what == "bit":
            d[at + a] ^= 1 << r.randrange(8)
        else:
            d[at + a:at + a + 4] = struct.pack(">I", r.choice([0, 1, r.randrange(1 << 32), r.randrange(total), r.randrange(total), total, 0xffffffff]))
        if what == "longsum" and v[0] == "s":
            fix(d, at, n)
    elif what == "copy":
        x = r.choice([m for m in meta if m[1] * 512 >= n])
        d[at:at + n] = d[x[0] * 512:x[0] * 512 + n]
    return k, n // 512, "%s %s %d" % (what, w, k)


def key(o):
    return o["type"], o.get("data")


def go(v, seed):
    src = open(os.path.join(OUT, "vol", v + ".vol"), "rb").read()
    faults, before = judge(v).check(src)
    r = random.Random("%s %d" % (v, seed))
    meta, own = places(v, src)
    d, hit, bad = bytearray(src), [], []
    n = int(os.environ.get("FAULTS", 0)) or r.choice([1, 1, 2, 4])
    for _ in range(n):
        hit.append(damage(v, d, r, meta, len(src) // 512))
    with tempfile.TemporaryDirectory() as t:
        shutil.copy(os.path.join(OUT, "DiskRepair"), t)
        f = os.path.join(t, "d")
        open(f, "wb").write(d)
        rc, o = run(t, "d")
        if open(f, "rb").read() != d:
            bad.append("the check changed the disk")
        rc, o = run(t, "d", "REPAIR", "UNDO=u")
        new = open(f, "rb").read()
        lost = 0
        if rc == 10 and v[0] == "s" and new == d and sum(" root " in h[2] for h in hit) > 1:
            pass
        elif rc or "in order" not in o:
            bad.append("rc %d" % rc)
        else:
            f2, after = judge(v).check(new)
            if f2:
                bad.append("not whole: %s" % f2[:4])
            have = {}
            for p, x in after.items():
                if "data" in x:
                    have.setdefault(x["data"], []).append(p)
            touched = set()
            if v[0] == "p":                 # the anodes in a block that was hit
                x = pfscheck.Vol(src)
                x.run()
                for k, m, _ in hit:
                    if str(x.res.get(k, "")).startswith("anode"):
                        q = [s for s in x.ab if x.ab[s] == src[k * 512:k * 512 + x.rbs]]
                        touched |= {x.anodes.get(i << 16 | j if x.opt & 2 else i * x.nper + j) for i in (q if q else x.ab) for j in range(x.nper)}
            else:                           # the pieces in a leaf that was hit
                x = sfscheck.Vol(src)
                x.run()
                for k, m, w in hit:
                    b = src[k * 512:(k + m) * 512]
                    if b[:4] == b"BNDC" and b[14]:
                        touched |= {x.used.get(struct.unpack(">I", b[16 + i * 14:20 + i * 14])[0]) for i in range(struct.unpack(">H", b[12:14])[0])}
            for p, x in before.items():
                if "data" in x and x["data"] and x["data"] not in have:
                    if p in touched:
                        lost += 1
                    else:
                        whole = any("directory" in w or "hash" in w or "bits" in w for _, _, w in hit)
                        if whole and any(q[:len(x["data"])] == x["data"][:len(q)] and -(-len(q) // 1024) >= len(x["data"]) // 1024 for q in have if q):
                            continue        # without its entry, by the length of its blocks
                        bad.append("%s is gone" % p)
            rc, o2 = run(t, "d")
            if rc:
                bad.append("the second check: rc %d %s" % (rc, o2[-200:]))
            if os.path.exists(os.path.join(t, "u")):
                rc, o2 = run(t, "d", "RESTORE=u")
                if open(f, "rb").read() != d:
                    bad.append("RESTORE: %s" % o2[-200:])
                bad += undo(t, v, d, new, random.Random(seed))
            elif new != d:
                bad.append("changed without an undo file")
        if bad and os.environ.get("KEEP"):
            os.makedirs(os.path.join(OUT, "bad"), exist_ok=True)
            open(os.path.join(OUT, "bad", "%s-%d" % (v, seed)), "wb").write(d)
    return "%s %d [%s]" % (v, seed, "; ".join(h[2] for h in hit)), bad, o, lost


def undo(t, v, d, new, r):
    """RESTORE after a power failure in the repair, after PFS3 has got its disk back (what it writes then), and after a real change"""
    f, bad = os.path.join(t, "d"), []

    def put(x):
        open(f, "wb").write(x)
        rc, o = run(t, "d", "RESTORE=u")
        return rc, o, open(f, "rb").read()
    half = bytearray(new)
    for k in range(0, len(d), 512):
        if d[k:k + 512] != new[k:k + 512] and r.random() < .5:
            half[k:k + 512] = d[k:k + 512]
    rc, o, x = put(bytes(half))
    if x != d:
        bad.append("RESTORE after a power failure: %s" % o[-200:])
    if v[0] != "p":
        return bad
    root = list(struct.unpack(">128I", new[1024:1536]))
    first, last, rbs, old = root[14], root[13], root[16] >> 16, root[22]
    m = bytearray(new)
    free = []
    for i, k in enumerate(range(first, last + 2 - rbs // 512, rbs // 512)):
        at = (3 + (96 + i >> 12)) * 512 + ((96 + i & 4095) >> 5) * 4
        if struct.unpack(">I", new[at:at + 4])[0] >> 31 - (96 + i & 31) & 1:
            free.append(k)
    if free:
        at = r.choice(free[:20])
        e = bytearray(new[old * 512:old * 512 + rbs])
        e[8:12] = struct.pack(">I", root[2] + 1)
        e[22:28] = bytes(r.randrange(256) for _ in range(6))
        m[at * 512:at * 512 + rbs] = e
        root[2], root[22] = root[2] + 1, at
        m[1024:1536] = struct.pack(">128I", *root)
        rc, o, x = put(bytes(m))
        diff = {k // 512 for k in range(0, len(d), 512) if x[k:k + 512] != d[k:k + 512]}
        if rc or diff - set(range(at, at + rbs // 512)):
            bad.append("RESTORE after a mount: rc %d %s %s" % (rc, sorted(diff)[:5], o[-200:]))
    root[17] -= 1
    m[1024:1536] = struct.pack(">128I", *root)
    rc, o, x = put(bytes(m))
    if rc != 10 or x != m:
        bad.append("RESTORE after a change: rc %d %s" % (rc, o[-200:]))
    return bad


def clean(v):
    src = open(os.path.join(OUT, "vol", v + ".vol"), "rb").read()
    _, tree = judge(v).check(src)
    bad = []
    with tempfile.TemporaryDirectory() as t:
        shutil.copy(os.path.join(OUT, "DiskRepair"), t)
        open(os.path.join(t, "d"), "wb").write(src)
        rc, o = run(t, "d", "COPY=c")
        if rc or "The disk is in order" not in o:
            bad.append("rc %d" % rc)
        if open(os.path.join(t, "d"), "rb").read() != src:
            bad.append("changed")
        for p, x in tree.items():
            if x["type"] == -3:
                try:
                    os.chmod(os.path.dirname(os.path.join(t, "c", p)), 0o700)
                    os.chmod(os.path.join(t, "c", p), 0o600)
                    if open(os.path.join(t, "c", p), "rb").read() != x["data"]:
                        bad.append("%s: copy differs" % p)
                except OSError as e:
                    bad.append("%s: %s" % (p, e))
    return v, bad, o, 0


if __name__ == "__main__":
    ex = cf.ThreadPoolExecutor(int(os.environ.get("JOBS", "14")))
    if sys.argv[1] == "clean":
        res = list(ex.map(clean, sys.argv[2:] or VOLS))
    else:
        res = list(ex.map(lambda x: go(*x), [(v, s) for s in range(int(sys.argv[1]), int(sys.argv[2])) for v in sys.argv[3:] or VOLS]))
    for name, bad, o, _ in res:
        if bad or os.environ.get("SHOW"):
            print("%s: %s\n      %s" % (name, bad[:4], o[-int(os.environ.get("TAIL", 700)):].replace("\n", "\n      ")))
    print("%d volumes, %d wrong, %d files lost with their blocks" % (len(res), sum(1 for x in res if x[1]), sum(x[3] for x in res)))
    sys.exit(any(x[1] for x in res))
