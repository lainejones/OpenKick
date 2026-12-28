#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""ftrtest.py [SEED] - our mathtrans.library in the emulator, every answer against mpmath's: out/mathtrans.library on a 68000, a 68030 without FPU, a 68040 without FPU and a
68030 with a 68882. Needs out/ftrcmp and out/mathtrans.library. ftrtest.py FILE ...: looks at answers from elsewhere.
An error is in units of the last of the 24 bits; 0.5 is what rounding costs anyway."""
import collections
import concurrent.futures as cf
import os
import struct
import subprocess
import sys

import mpmath as mp

mp.mp.prec = 200
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "out")
NAMES = "Atan Sin Cos Tan Sincos Sinh Cosh Tanh Exp Log Pow Sqrt Tieee Fieee Asin Acos Log10".split()
FN = dict(Atan=mp.atan, Sin=mp.sin, Cos=mp.cos, Tan=mp.tan, Sincos=mp.sin, Sinh=mp.sinh, Cosh=mp.cosh, Tanh=mp.tanh, Exp=mp.exp, Log=mp.log, Sqrt=mp.sqrt, Asin=mp.asin, Acos=mp.acos, Log10=lambda v: mp.log(v, 10))
MOST = 0.8
BIG = 0xFFFFFF7F


def val(x):
    return mp.mpf((-1 if x & 128 else 1) * (x >> 8)) * mp.mpf(2) ** ((x & 127) - 88) if x & 127 else mp.mpf(0)


def away(r, w):
    """how far r is from w, or None if r is what an answer too large or too small must be, or a text"""
    e = mp.frexp(w)[1] + 64 if w else 0
    if e > 127:
        return None if r == BIG | (128 if w < 0 else 0) else "should be the largest"
    if e < 1:
        return None if r == 0 or w and abs(val(r) / w - 1) < 1e-7 else "should be 0"
    if e == 127 and r >> 8 == 0xFFFFFF or e == 1 and not r:
        return None
    return abs(float((val(r) - w) * mp.mpf(2) ** (88 - e)))


def check(q):
    """(largest error, text) for one answer"""
    op, x, y, r, f, second = q
    n = NAMES[op]
    a, bad = val(x), bool(f & 2)
    if n == "Fieee":
        e, m = x >> 23 & 255, x & 0x7FFFFF
        w = 0 if e < 63 or e == 255 and m else (BIG | x >> 24 & 128) if e > 189 else (m | 0x800000) << 8 | x >> 24 & 128 | e - 62
        return 0, "" if w == r else "should be %08x" % w
    if op != 12 and x and (not x >> 31 or not x & 127) or n == "Pow" and y and (not y >> 31 or not y & 127) or x and (not x >> 31 or not x & 127):
        return 0, ""                    # no number
    if n == "Tieee":
        return 0, "" if struct.unpack(">f", struct.pack(">I", r))[0] == float(a) else "wrong"
    domain = False
    if n in ("Asin", "Acos") and abs(a) > 1:
        return 0, "" if r == 0xFFFFFFFF and bad else "not refused"
    if n in ("Log", "Log10") and not a:
        return 0, "" if r == 0xFFFFFFFF and bad else "not refused"
    if n in ("Log", "Log10", "Sqrt", "Pow") and a < 0:
        a, domain = -a, True
    if n == "Pow":
        b = val(y)
        if not a and b < 0:
            return 0, "" if r == BIG and bad else "not refused"
        w = mp.mpf(1) if not b else mp.mpf(0) if not a else mp.power(2, max(-1000, min(1000, b * mp.log(a, 2))))
    elif n in ("Exp", "Sinh", "Cosh", "Tanh"):
        w = FN[n](max(-700, min(700, a)))
    else:
        w = FN[n](a)
    u = away(r, w)
    if isinstance(u, str):
        return 0, u
    if n == "Sincos":
        u = max(u or 0, away(second, mp.cos(a)) or 0)
    if bad != (domain or r >> 8 == 0xFFFFFF and r & 127 == 127 and abs(w) > val(BIG)):
        return u or 0, "V flag"
    if (f >> 3 & 1, f >> 2 & 1) != (r >> 7 & 1, int(r == 0)):
        return u or 0, "N or Z flag"
    return u or 0, ""


def look(data):
    res, wrong = collections.defaultdict(lambda: [0, 0, 0, ""]), []
    for i in range(0, len(data) - 23, 24):
        q = struct.unpack(">6I", data[i:i + 24])
        u, text = check(q)
        t = res[q[0]]
        t[0] += 1
        t[1] += u
        if u > t[2]:
            t[2], t[3] = u, "%08x" % q[1]
        if text or u > MOST:
            wrong.append("%s %08x %08x: %08x flags %x, error %.2f %s" % (NAMES[q[0]], q[1], q[2], q[3], q[4], u, text))
    return dict(res), wrong


OLD = dict(ROM="roms/A2000.40.63.rom", FASTMEM="8M")
LANES = [("68000", dict(OLD, MODEL="A500Plus 68000"), 250), ("68030", dict(OLD, MODEL="A500Plus 68030"), 1000), ("68030b", dict(OLD, MODEL="A500Plus 68030"), 1000), ("68040", dict(MODEL="A4000 68040", FASTMEM="8M"), 1000),
         ("68030+68882", {}, 1000), ("68030+68882b", {}, 1000)]


def lane(j):
    i, (name, env, n), seed = j
    d = os.path.join(OUT, "boot", "blit-ftr%dftrcmp" % i, "test", "ftr.bin")
    if os.path.exists(d):
        os.remove(d)
    r = subprocess.run([sys.executable, os.path.join(HERE, "blittest.py"), "ftrcmp", "Test:mathtrans.library", "map", str(seed + i), str(n)], capture_output=True, text=True, cwd=os.path.join(HERE, ".."),
                       env={**os.environ, "LIMIT": "60", **env, "NAME": "ftr%d" % i, "FILES": "out/mathtrans.library"})
    if "ended" not in r.stdout or not os.path.exists(d):
        return name, r.stdout.split("\n")[0], None, ["NOT FINISHED " + (r.stdout + r.stderr)[-200:]]
    return (name, r.stdout.split("\n")[0], *look(open(d, "rb").read())[:1], look(open(d, "rb").read())[1] + [x for x in r.stdout.split("\n") if "changed" in x or "still in" in x])


def main():
    if len(sys.argv) > 1 and not sys.argv[1].isdigit():
        got = [(f, "", *look(open(f, "rb").read())) for f in sys.argv[1:]]
    else:
        seed = int((sys.argv[1:] or ["1"])[0]) * 100
        with cf.ProcessPoolExecutor(6) as ex:
            got = list(ex.map(lane, [(i, l, seed) for i, l in enumerate(LANES)]))
    for name, ident, res, wrong in got:
        print("%-13s %s: %d answers, %d wrong" % (name, ident.strip(), sum(t[0] for t in res.values()) if res else 0, len(wrong)))
        if res:
            print("    largest errors: " + ", ".join("%s %.2f" % (NAMES[o], t[2]) for o, t in sorted(res.items()) if o not in (12, 13)))
        print(*("    " + x for x in wrong[:8]), sep="\n", end="\n" if wrong else "")
    return any(w for *_, w in got)


if __name__ == "__main__":
    sys.exit(main())
