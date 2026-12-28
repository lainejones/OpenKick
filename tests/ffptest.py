#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""ffptest.py - our mathffp.library: every answer against exact arithmetic (fractions), and against 3.1's, on a 68030 and a plain 68000. Needs out/ffpcmp.
ffptest.py [SEED]        the library linked into the test program
ffptest.py SEED OURS.rom [MODEL]    the one in a ROM, against exact arithmetic (MODEL as for blittest.py, "A500Plus 68000")"""
import collections
import concurrent.futures as cf
import math
import os
import struct
import subprocess
import sys
from fractions import Fraction as F

os.environ.setdefault("LIMIT", "50")
import boottest as b

NAMES = "Fix Flt Cmp Tst Abs Neg Add Sub Mul Div Floor Ceil".split()
OLD = dict(MODEL="A500Plus 68000", ROM="roms/A2000.40.63.rom", FASTMEM="8M")


def val(x):
    v = F(x >> 8) * F(2) ** ((x & 127) - 88) if x & 255 else F(0)
    return -v if x & 128 else v


def pack(v, plus=False):
    """half away from zero; what is too large: the largest and V, too small: 0"""
    if not v:
        return 0, 0
    s = 128 if v < 0 else 0
    v = abs(v)
    e = v.numerator.bit_length() - v.denominator.bit_length()
    e += v >= F(2) ** e
    m = v * F(2) ** (24 - e)
    i = int(m)
    if m - i >= F(1, 2):
        i += 1
        if i == 1 << 24:
            i >>= 1
            e += 1
    e += 64
    return (0xFFFFFF7F | s, 2) if e > 127 else (0, 0) if e < 1 else (i << 8 | s | e, 0)


def add(x, y):
    """3.1 rounds the smaller number to the places of the larger one, not the sum"""
    if not x & 255 or not y & 255:
        return (x or y), 0
    if (x & 127, x >> 8) < (y & 127, y >> 8):
        x, y = y, x
    n, e, s = (x & 127) - (y & 127), x & 127, x & 128
    big, small = x & ~255, y & ~255
    if n >= 24:
        return x, 0
    if (x ^ y) & 128:
        m = big - (small >> n) + 128 & ~255
        if not m:
            return 0, 0
        while not m >> 31:
            m, e = m << 1, e - 1
        return (m | s | e, 0) if e > 0 else (0, 0)
    m = big + ((small >> n) + 128 & ~255)
    if m >> 32:
        m, e = m >> 1 & ~255, e + 1
    return (m | s | e, 0) if e < 128 else (0xFFFFFF7F | s, 2)


def want(op, x, y):
    if op == 0:
        i = int(val(x))
        return (0x7FFFFFFF, 2) if i > 0x7FFFFFFF else (0x80000000, 10) if i < -1 << 31 else (i & 0xFFFFFFFF, None)
    if op == 1:
        return pack(F(x - (x >> 31 << 32)))
    if op == 2:
        a, c = val(x), val(y)
        return ((c > a) - (c < a)) & 0xFFFFFFFF, "less" if a < c else "more" if a > c else "same"
    if op == 3:
        a = val(y)
        return ((a > 0) - (a < 0)) & 0xFFFFFFFF, 0
    if op in (4, 5):
        return (x & ~128 if op == 4 else x ^ 128 if x & 255 else x), 0
    if op == 6:
        return add(x, y)
    if op == 7:
        return add(x, y ^ 128 if y & 255 else 0)
    if op == 8:
        return pack(val(x) * val(y))
    if op == 9:
        return pack(val(x) / val(y)) if y & 255 else (0xFFFFFF7F | (x & 128), 2)
    return pack(F((math.floor if op == 10 else math.ceil)(val(x))))


def flags(op, r, f, more):
    """are the condition codes those of the result?"""
    n, z, v = f >> 3 & 1, f >> 2 & 1, f >> 1 & 1
    if op == 2:
        return more == ("same" if z else "less" if n != v else "more")
    neg = r >> 31 if op in (0, 3) else r >> 7 & 1
    return n == neg and z == (r == 0) and (more is None and not v or more is not None and v == (more & 2) >> 1)


def job(j):
    kind, name, env, args = j
    r = subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "blittest.py"), "ffpcmp"] + args.split(), env={**os.environ, **env}, capture_output=True, text=True)
    return kind, name, r.stdout + r.stderr


def main():
    seeds = sys.argv[1] if len(sys.argv) > 1 else "1"
    jobs = [("exact", "030", dict(NAME="fx%d" % i), "map %s%d 3000 ours" % (seeds, i)) for i in range(3)] + [("exact", "68000", dict(OLD, NAME="fx3"), "map %s3 1000 ours" % seeds)]
    jobs += [("3.1", "030", dict(NAME="fx4"), "rnd %s00000 900000" % seeds), ("3.1", "68000", dict(OLD, NAME="fx5"), "rnd %s50000 900000" % seeds)]
    if len(sys.argv) > 2:
        rom = dict(ROM=sys.argv[2], **(dict(MODEL=sys.argv[3], FASTMEM="8M") if len(sys.argv) > 3 else {}))
        jobs = [("exact", "in " + os.path.basename(sys.argv[2]), dict(rom, NAME="fr%d%s" % (i, os.path.basename(sys.argv[2])[:4])), "map %s%d 1000" % (seeds, i)) for i in range(2)]
    for j in jobs:                      # no old answers
        p = os.path.join(b.OUT, "boot", "blit-" + j[2]["NAME"] + "ffpcmp", "test", "ffp.bin")
        if os.path.exists(p):
            os.remove(p)
    wrong = 0
    with cf.ThreadPoolExecutor(6) as ex:
        got = list(ex.map(job, jobs))
    for (kind, name, out), j in zip(got, jobs):
        if kind == "3.1":
            line = [x for x in out.split("\n") if "looks" in x] or ["NOT FINISHED"]
            wrong += not line[0].startswith("0 differences")
            print("against 3.1, %s: %s" % (name, line[0]), *[x for x in out.split("\n") if "rom" in x or "registers" in x][:10], sep="\n    ")
            continue
        p = os.path.join(b.OUT, "boot", "blit-" + j[2]["NAME"] + "ffpcmp", "test", "ffp.bin")
        if "ended" not in out or not os.path.exists(p):
            wrong += 1
            print("exact, %s: NOT FINISHED: %s" % (name, out.strip()[-200:]))
            continue
        d = open(p, "rb").read()
        n, bad = 0, collections.Counter()
        for i in range(0, len(d), 20):
            op, x, y, r, f = struct.unpack(">5I", d[i:i + 20])
            if op != 1 and (x and not x & 127 or y and not y & 127 or x and not x >> 31 or y and not y >> 31):
                continue                # no numbers
            n += 1
            w, more = want(op, x, y)
            if r != w or not flags(op, r, f, more):
                bad[NAMES[op]] += 1
                if bad[NAMES[op]] < 5:
                    print("    %s %08x %08x: %08x flags %x, right is %08x" % (NAMES[op], x, y, r, f, w))
        wrong += bool(bad) or n < 1000
        print(out.split("\n")[0].strip() if len(sys.argv) > 2 else "", end=" ")
        print("exact, %s: %d answers, %s" % (name, n, dict(bad) or "all right"))
    return wrong != 0


if __name__ == "__main__":
    sys.exit(main())
