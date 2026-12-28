#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""dtrtest.py [SEED] - the library file on five emulated machines, dtrcmp's answers against exact ones (mpmath), a minute.
dtrtest.py [-l] FILE... - only the comparison, of files dtrcmp wrote. -l also lists the answers that are more than MOST units off or special and different.
Units are of the last digit of the right answer. Special arguments have to give the answer of the IEEE rules."""
import concurrent.futures as cf
import math
import os
import struct
import subprocess
import sys

import mpmath as mp

mp.mp.prec = 140
NAMES = "Atan Sin Cos Tan Sincos Sinh Cosh Tanh Exp Log Pow Sqrt Tieee Fieee Asin Acos Log10".split()
MOST = {"Sqrt": .5, "Tieee": .5, "Fieee": 0}
INF = float("inf")
big = mp.mpf(2) ** 1024
F = {"Atan": mp.atan, "Sin": mp.sin, "Cos": mp.cos, "Tan": mp.tan, "Sinh": mp.sinh, "Cosh": mp.cosh, "Tanh": mp.tanh, "Exp": mp.exp, "Log": mp.log, "Sqrt": mp.sqrt, "Asin": mp.asin, "Acos": mp.acos, "Log10": mp.log10}


def dbl(h, l):
    return struct.unpack(">d", struct.pack(">II", h, l))[0]


def sgl(h):
    return struct.unpack(">f", struct.pack(">I", h))[0]


def power(x, y):
    try:
        return math.pow(x, y) if not (math.isfinite(x) and math.isfinite(y)) or not x or not y or x == 1 else None
    except (ValueError, OverflowError):
        return INF if x == 0 and (math.copysign(1, x) > 0 or abs(math.fmod(y, 2)) != 1) else -INF if x == 0 else math.nan


def right(name, x, y):
    """the exact answer, or a float for a special one"""
    if name == "Pow":
        s = power(x, y)
        if s is not None:
            return s
        if x < 0 and y != math.floor(y):
            return math.nan
        l = mp.mpf(y) * mp.log(abs(mp.mpf(x)))
        odd = x < 0 and y % 2 == 1
        r = mp.mpf(0) if l < -800 else big if l > 800 else None
        if r is None:
            with mp.workprec(240):
                r = mp.exp(mp.mpf(y) * mp.log(abs(mp.mpf(x))))
        return -r if odd else r
    if math.isnan(x):
        return math.nan
    if math.isinf(x):
        neg = x < 0
        return {"Atan": mp.pi / 2 * (-1 if neg else 1), "Sinh": x, "Cosh": INF, "Tanh": -1. if neg else 1., "Exp": 0. if neg else INF, "Log": math.nan if neg else INF, "Log10": math.nan if neg else INF, "Sqrt": math.nan if neg else INF,
                "Tieee": x, "Fieee": x}.get(name, math.nan)
    if x == 0 and name in ("Log", "Log10"):
        return -INF
    if name in ("Log", "Log10", "Sqrt") and x < 0 or name in ("Asin", "Acos") and abs(x) > 1:
        return math.nan
    if x == 0 and name not in ("Cos", "Cosh", "Exp", "Acos"):
        return x
    if name in ("Exp", "Sinh", "Cosh") and abs(x) > 800:
        return mp.mpf(0) if name == "Exp" and x < 0 else -big if name == "Sinh" and x < 0 else big
    if name == "Tanh" and abs(x) > 40:
        return math.copysign(1., x)
    v = mp.mpf(x)
    if abs(v) < mp.mpf(2) ** -60 and name in ("Sin", "Tan", "Atan", "Asin", "Sinh", "Tanh"):
        return v
    if name in ("Sin", "Cos", "Tan") and abs(v) > 2 ** 20:
        with mp.workprec(1300):
            return +F[name](v)
    if name in ("Log", "Log10"):
        with mp.workprec(220):
            return +F[name](v)
    return F[name](v)


def off(r, got, bits=53, low=-1074, top=1024):
    """units between the exact r and got; None: a special one, and right; inf: wrong"""
    if isinstance(r, float) and (math.isnan(r) or math.isinf(r) or r == 0):
        return None if math.isnan(r) and math.isnan(got) or r == got and math.copysign(1, r) == math.copysign(1, got) else INF
    if math.isnan(got):
        return INF
    r = mp.mpf(r)
    if r == 0:
        return 0 if got == 0 else INF
    e = max(mp.frexp(abs(r))[1] - bits, low)
    if math.isinf(got):
        return .5 if abs(r) >= mp.mpf(2) ** top * (1 - mp.mpf(2) ** (-bits - 1)) and (r > 0) == (got > 0) else INF
    return float(abs(mp.mpf(got) - r) * mp.mpf(2) ** -e)


HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
FAST = dict(FASTMEM="8M")
LANES = [("68000", dict(FAST, MODEL="A500Plus 68000", ROM="roms/A2000.40.63.rom"), 100, ""), ("68030", dict(FAST, MODEL="A4000 68030"), 1000, ""), ("68040", dict(FAST, MODEL="A4000 68040"), 1000, ""), ("68030+68882", {}, 1000, ""), ("code for a 68040/68060 FPU", {}, 1000, "fpx")]


def lane(a):
    i, (name, env, n, lib), seed = a
    out = os.path.join(ROOT, "out", "boot", "blit-dtr%ddtrcmp" % i, "test", "dtr.bin")
    if os.path.exists(out):
        os.remove(out)
    r = subprocess.run([sys.executable, os.path.join(HERE, "blittest.py"), "dtrcmp", lib or "Test:mathieeedoubtrans.library", "map", str(seed + i), str(n)], capture_output=True, text=True, cwd=ROOT,
                       env={**os.environ, "LIMIT": "50", **env, "NAME": "dtr%d" % i, "FILES": "out/mathieeedoubtrans.library"})
    if "ended" not in r.stdout or not os.path.exists(out) or not lib and "out of memory again" not in r.stdout:
        return name, None, r.stdout[-300:]
    p = subprocess.run([sys.executable, os.path.abspath(__file__), "-l", out], capture_output=True, text=True)
    return name, p.returncode, p.stdout


def main():
    args = sys.argv[1:]
    if not args or args[0].isdigit():
        with cf.ThreadPoolExecutor(5) as ex:
            got = list(ex.map(lane, [(i, l, int((args or ["1"])[0]) * 100) for i, l in enumerate(LANES)]))
        for name, bad, text in got:
            print("==", name, "did not finish" if bad is None else "")
            print(text)
        return any(bad != 0 for _, bad, _ in got)
    tell = "-l" in args
    bad = 0
    for path in [a for a in args if a != "-l"]:
        d = open(path, "rb").read()
        worst, wrong, hist, n = {}, {}, {}, len(d) // 40
        for k in range(n):
            q = struct.unpack_from(">10I", d, 40 * k)
            name = NAMES[q[0]]
            x, y, got = dbl(q[1], q[2]), dbl(q[3], q[4]), dbl(q[5], q[6])
            if name == "Sincos":
                u = [off(right("Sin", x, y), got), off(right("Cos", x, y), dbl(q[7], q[8]))]
            elif name == "Tieee":
                u = [off(mp.mpf(x) if math.isfinite(x) and x else x, sgl(q[5]), 24, -149, 128)]
            elif name == "Fieee":
                x = sgl(q[1])
                u = [off(mp.mpf(x) if math.isfinite(x) and x else x, got)]
            else:
                u = [off(right(name, x, y), got)]
            t = max((v for v in u if v is not None), default=None)
            no = t is not None and t > MOST.get(name, .6) or q[9] & ~15 & (~0x100 if name == "Tieee" and 0 else ~0)
            if t is not None and t < INF:
                worst[name] = max(worst.get(name, 0), t)
                hist[name] = hist.get(name, 0) + 1
            if no:
                wrong[name] = wrong.get(name, 0) + 1
                if tell and wrong[name] <= 12:
                    print("  %s %08x%08x %08x%08x (%.17g, %.17g): %08x%08x %08x%08x flags %x, off %s" % (name, *q[1:9], q[9], u) if 0 else "  %s %08x%08x %08x%08x (%.17g, %.17g): %08x%08x %08x%08x flags %x, off %s" % (name, q[1], q[2], q[3], q[4], x, y, *q[5:9], q[9], u))
        bad += sum(wrong.values())
        print(path, ":", n, "answers,", sum(wrong.values()), "wrong", wrong or "")
        print("    largest errors: " + ", ".join("%s %.3f" % (a, worst[a]) for a in NAMES if a in worst))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
