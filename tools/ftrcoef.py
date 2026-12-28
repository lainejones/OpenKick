#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""ftrcoef.py - writes src/mathtrans/const.S: the polynomials (Chebyshev fits by mpmath) and tables of mathtrans.library.

A polynomial c0 +- z (c1 +- z (c2 ...)), z from 0 to 1 in d4 (its upper half in d5.w), result in d0, d2 and d3 destroyed. Every c is stored times 2 ^ s, as large
as fits in 32 bits; the difference of two s is the shift between them. The last terms are small enough for 16 bit multiplications."""
import os

import mpmath as mp

mp.mp.prec = 200
out = ["| SPDX-License-Identifier: MPL-2.0", "| made by tools/ftrcoef.py: do not edit"]


def h32(v):
    return "0x%08x" % (int(mp.nint(v * 2 ** 32)) & 0xFFFFFFFF)


def poly(name, f, n, wide, sign, lo=0, hi=1, first=None):
    """f(z) = c0 + c1 z + ...; sign -1: the odd ones are negative. wide: how many steps multiply 32 by 32 bits. first: c0 is this, only the rest is fitted"""
    g = (lambda z: (f(z) - first) / z) if first is not None else f
    eps = mp.mpf(2) ** -40
    c, err = mp.chebyfit(lambda z: g(z if abs(z) > eps else eps), [lo, hi], n - (first is not None), error=True)
    c = c[::-1]
    if first is not None:
        c = [mp.mpf(first)] + c
    c = [x * sign ** i for i, x in enumerate(c)]
    assert all(x > 0 for x in c), (name, c)
    s = []
    for i, x in enumerate(c):
        k = 0
        if first == 1 and i == 0 and sign < 0:
            s.append(0)                 # 1 - something: 2 ^ 32 is 0 here
            continue
        while x * mp.mpf(2) ** k > 0.92:
            k -= 1
        while x * mp.mpf(2) ** (k + 1) <= 0.92:
            k += 1
        s.append(k)
    m = lambda i: 0 if first == 1 and i == 0 and sign < 0 else c[i] * mp.mpf(2) ** s[i]
    out.append("\n| %s: largest error 2 ^ %.1f; the result is 2 ^ %d too large" % (name, mp.log(err, 2), s[0]))
    out.append("\t.macro\t%s" % name)
    out.append("\tmove.w\t#0x%04x,%%d0" % int(mp.nint(m(n - 1) * 65536)))
    for i in range(n - 2, -1, -1):
        sh = s[i + 1] - s[i]
        assert 1 <= sh <= 8, (name, i, s)
        if i >= wide:
            out.append("\tmulu.w\t%%d5,%%d0\n\tlsr.l\t#%d,%%d0" % sh)
            out.append(("\tneg.l\t%d0\n" if sign < 0 else "") + "\tadd.l\t#%s,%%d0" % h32(m(i)))
            if i > wide:
                out.append("\tswap\t%d0")
        else:
            out.append("\tMULH\t%%d0,%%d4,%%d2,%%d3\n\tlsr.l\t#%d,%%d2" % sh)
            if m(i) == 0:
                out.append("\tmoveq\t#0,%d0")
            else:
                out.append("\tmove.l\t#%s,%%d0" % h32(m(i)))
            out.append("\tsub.l\t%d2,%d0" if sign < 0 else "\tadd.l\t%d2,%d0")
    out.append("\t.endm")


rt = lambda z, k: mp.sqrt(z) / k
q = mp.pi / 2
poly("P_SIN", lambda z: mp.sin(q * rt(z, 2)) / rt(z, 2) if z else q, 5, 2, -1)
poly("P_COS", lambda z: mp.cos(q * rt(z, 2)), 6, 2, -1, first=1)
poly("P_ATAN", lambda z: mp.atan(rt(z, 8)) / rt(z, 8), 4, 1, -1, first=1)
poly("P_SINH", lambda z: mp.sinh(rt(z, 2)) / rt(z, 2), 5, 2, 1)
poly("P_EXP", lambda z: (mp.power(2, z / 32) - 1) * 32 / z, 4, 1, 1)
lg = lambda z: mp.log(1 + z / 8, 2) * 8 / z
poly("P_LOGP", lg, 7, 2, -1, mp.mpf(-1) / 2, mp.mpf(1) / 2)
plus = out[-1]
poly("P_LOGM", lambda z: lg(-z), 7, 2, 1, mp.mpf(-1) / 2, mp.mpf(1) / 2)

K = 1 / mp.log(2)
pw = lambda z: (K * z / 8 - mp.log(1 + z / 8, 2)) * 64 / z ** 2                # for x ^ y in single precision: log2(1 + r) = r / ln 2 - r ^ 2 * this, r = z / 8
mp.mp.prec = 400
poly("P_POWP", pw, 6, 2, -1, -mp.mpf(1) / 4, mp.mpf(1) / 4)
poly("P_POWM", lambda z: pw(-z), 6, 2, 1, -mp.mpf(1) / 4, mp.mpf(1) / 4)
mp.mp.prec = 200

out.append("\n\t.macro\tTABLES")
out.append("t_exp:\t\t\t\t\t| 2 ^ (i / 32 - 1)")
out += ["\t.long\t" + ", ".join(h32(mp.power(2, mp.mpf(i + k) / 32 - 1)) for k in range(4)) for i in range(0, 32, 4)]
out.append("t_atan:\t\t\t\t\t| atan(i / 8)")
out.append("\t.long\t" + ", ".join(h32(mp.atan(mp.mpf(i) / 8)) for i in range(9)))
out.append("t_log:\t\t\t\t\t| for a mantissa from (32 + i) / 64: 1 - log2(c / 128) in 48 bits, c near 128 / mantissa")
for i in range(32):
    c = 256 if i < 2 else 128 if i >= 28 else int(mp.nint(128 * 64 / (32 + i + mp.mpf(1) / 2)))
    t = int(mp.nint((1 - mp.log(mp.mpf(c) / 128, 2)) * 2 ** 48)) % 2 ** 48
    out.append("\t.long\t0x%08x, 0x%04x%04x" % (t >> 16, t & 0xFFFF, c))
out.append("t_root:\t\t\t\t\t| 256 sqrt((64 + i) / 256)")
v = [min(255, int(mp.nint(256 * mp.sqrt((64 + i + mp.mpf(1) / 2) / 256)))) for i in range(192)]
out += ["\t.byte\t" + ", ".join(map(str, v[i:i + 16])) for i in range(0, 192, 16)]
p = int(mp.floor(2 / mp.pi * mp.mpf(2) ** 160))
out.append("t_2pi:\t.long\t0, 0\t\t\t| 2 / pi, after 64 zeros")
out.append("\t.long\t" + ", ".join("0x%08x" % (p >> 128 - 32 * i & 0xFFFFFFFF) for i in range(5)))
out.append("\t.endm\n\t.macro\tMOREPI\t\t\t\t| for exponents up to 128\n\t.long\t0x%08x\n\t.endm" % (int(mp.floor(2 / mp.pi * mp.mpf(2) ** 192)) & 0xFFFFFFFF))
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "mathtrans", "const.S"), "w", newline="\n").write("\n".join(out) + "\n")
print("\n".join(x for x in out if "error" in x))
