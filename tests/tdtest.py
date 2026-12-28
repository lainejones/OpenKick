#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""tdtest.py GROUPS ROM [OURS.rom] - tests/tdcmp.c on one or two ROMs in Copperline, every group in a machine of its own, at the same time; prints the lines that differ.
GROUPS: all, or some with commas (see tdcmp.c). DF1: has a pattern disk, DF2: a write protected one, DF3: is empty. In group change the disk in DF1: is taken out after OUT seconds and
put back 10 s later. MODEL, CPU: another machine. Logs: out/td/a-GROUP.txt, b-..."""
import concurrent.futures as cf
import difflib
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

ALL = "node open cmd read write raw rawout label bad prot empty multi stop change dirty away asked0 asked1 asked2 asked4 asked11 time".split()
OUT = float(os.environ.get("OUT_AT", "26"))


def pattern():
    return b"".join(struct.pack(">I", (k * 0x10204081 ^ k >> 3) & 0xffffffff) for k in range(901120 // 4))


def raw(faults=()):
    """the pattern disk as an extended ADF of raw MFM: keeps sector labels, and can have faults"""
    data, tracks = pattern(), []
    def enc(b):                                 # odd bits first, then the even ones
        n = int.from_bytes(b, "big")
        m = int("55" * len(b), 16)
        return ((n >> 1) & m).to_bytes(len(b), "big") + (n & m).to_bytes(len(b), "big")
    def summed(b):
        s = 0
        for v in struct.unpack(">%dI" % (len(b) // 4), b):
            s ^= v
        return enc(struct.pack(">I", s & 0x55555555))
    for t in range(160):
        f = dict(faults).get(t, "")
        out = [b"\0" * 700]
        for s in range(11):
            head = [0xff, t, s, 11 - s]
            if f == "track" or (f == "track3" and s == 3): head[1] = t + 1
            if f == "number3" and s == 3: head[2] = 15
            if f == "format3" and s == 3: head[0] = 0xfe
            if f == "twice3" and s == 3: head[2] = 4
            h = enc(bytes(head)) + enc(bytes((t * 3 + s * 16 + i) & 255 for i in range(16)))
            hs, d = summed(h), enc(data[(t * 11 + s) * 512:][:512])
            ds = summed(d)
            if f == "header3" and s == 3: hs = summed(b"\0\0\0\1")
            if f == "data3" and s == 3: ds = summed(b"\0\0\0\1")
            if (f == "no3" and s == 3) or (f == "two" and s > 1): out.append(b"\0" * 1088)
            else: out.append(b"\0\0\0\0SYNC" + h + hs + ds + d)
        out = b"".join(out)
        words, prev, res = struct.unpack(">%dH" % (len(out) // 2), out), 0, []
        i = 0
        while i < len(words):
            if words[i] == 0x5359 and words[i + 1] == 0x4e43:
                res += [0x4489, 0x4489]; prev = 1; i += 2; continue
            d = words[i]; both = d | d >> 1 | (d << 1) | (0x8000 if prev else 0)
            res.append(d | (~both & 0xaaaa)); prev = d & 1; i += 1
        if f == "empty": res = [0xaaaa] * len(res)
        tracks.append(struct.pack(">%dH" % len(res), *res))
    return b"UAE-1ADF" + struct.pack(">HH", 0, 160) + b"".join(struct.pack(">HHII", 0, 1, len(x), len(x) * 8) for x in tracks) + b"".join(tracks)


FAULTS = {20: "empty", 21: "data3", 22: "header3", 23: "track", 24: "track3", 25: "number3", 26: "format3", 27: "no3", 28: "two", 29: "twice3"}


def run(k, rom, g):
    n = "td-%s%s-%s" % (os.environ.get("NAME", ""), k, g)
    d = os.path.join(b.OUT, "td")
    os.makedirs(d, exist_ok=True)
    adf = [os.path.join(d, "%s-%d.adf" % (n, i)).replace("\\", "/") for i in (1, 2)]
    for a in adf:
        open(a, "wb").write(raw(FAULTS if g == "bad" else ()) if g in ("label", "bad") else pattern())
    fl = "[floppy]\ndrives = %s\n\n[floppy.df1]\npath = \"%s\"\nwrite_protected = false\n\n[floppy.df2]\npath = \"%s\"\nwrite_protected = true\n\n[memory]" % ((os.environ.get("DRIVES", "4"),) + tuple(adf))
    if os.environ.get("DRIVES") == "1":
        fl = "[floppy]\ndrives = 1\n\n[memory]"
    machine, how = [("[memory]", fl)], {}
    if os.environ.get("MODEL"):
        how = dict(cpu=os.environ.get("CPU"), fpu=False)
        machine += [('profile = "A4000"', 'profile = "%s"' % os.environ["MODEL"]), ('motherboard = "8M"\n', "")]
    args = ["--eject-disk-after", str(OUT), "df1", "--insert-disk-after", str(OUT + 10), "df1", adf[0]] if g in ("change", "dirty", "away") or g[:5] == "asked" else []
    t = b.boot(rom, n, "Stack 40000\nFailAt 30\nTest:tdcmp >Test:out.txt %s\n" % g, [os.path.join(b.OUT, "tdcmp")], 900, done=("out.txt", "\nended"), limit=int(os.environ.get("LIMIT", "100")), machine=machine, args=args, **how)
    p = os.path.join(t, "out.txt")
    x = open(p, encoding="latin1").read() if os.path.exists(p) else "(no output)\n"
    open(os.path.join(d, "%s%s-%s.txt" % (os.environ.get("NAME", ""), k, g)), "w", encoding="utf-8").write(x)
    return x


if __name__ == "__main__":
    groups = ALL if sys.argv[1] == "all" else sys.argv[1].split(",")
    roms = sys.argv[2:]
    with cf.ThreadPoolExecutor(12) as ex:
        res = {(g, i): ex.submit(run, "ab"[i], r, g) for g in groups for i, r in enumerate(roms)}
    bad = 0
    for g in groups:
        x = [res[g, i].result() for i in range(len(roms))]
        lines = [l for l in difflib.unified_diff(x[0].splitlines(), x[-1].splitlines(), lineterm="", n=0) if l[0] in "+-" and l[:3] not in ("+++", "---")]
        print("%s: %s%s" % (g, " / ".join("%d lines%s" % (len(y.splitlines()), "" if "\nended" in y else " NOT FINISHED") for y in x), ", %d differ" % len(lines) if len(roms) > 1 else ""))
        bad += len(lines)
        for l in lines[:int(os.environ.get("SHOW", "40"))]:
            print("  " + l[:230])
    sys.exit(1 if bad else 0)
