#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""dtrcoef.py - writes src/doubtrans/const.S: the polynomials (Chebyshev fits by mpmath) and tables of mathieeedoubtrans.library.

A polynomial c0 +- z (c1 +- z (c2 ...)): z, from 0 to 1, in d2:d3, the result in d0:d1, both fractions of 64 bits. As z is scaled so that the c get small quickly, the last
terms need only 32 bits (units of 2 ^ -64) or 48. The FPU's polynomials use the plain argument and extended precision."""
import os
import struct

import mpmath as mp

mp.mp.prec = 400
out = ["| SPDX-License-Identifier: MPL-2.0", "| made by tools/dtrcoef.py: do not edit"]


def fix(v, bits=64):
    x = int(mp.nint(v * mp.mpf(2) ** bits)) % 2 ** bits
    return ", ".join("0x%08x" % (x >> s & 0xFFFFFFFF) for s in range(bits - 32, -1, -32))


def fit(f, n, lo, hi):
    eps = mp.mpf(2) ** -90
    c, err = mp.chebyfit(lambda z: f(z if abs(z) > eps else eps), [lo, hi], n, error=True)
    return c[::-1], err


def poly(name, f, n, sign, lo=0, hi=1):
    c, err = fit(f, n, lo, hi)
    c = [x * sign ** i for i, x in enumerate(c)]
    assert all(x > 0 for x in c), (name, c)
    out.append("\n| %s: largest error 2 ^ %.1f" % (name, mp.log(err, 2)))
    out.append("\t.macro\t%s" % name)
    acc = c[-1]
    narrow = acc < mp.mpf(2) ** -32
    v = lambda x: int(mp.nint(x * 2 ** 64))
    if narrow:
        out.append("\tmove.l\t#%d,d0" % v(acc))
    else:
        out.append("\tmove.l\t#0x%08x,d0\n\tmove.l\t#0x%08x,d1" % (v(acc) >> 32, v(acc) & 0xFFFFFFFF))
    for i in range(n - 2, -1, -1):
        k = v(c[i])
        if narrow:
            out.append("\tbsr\tmul32")
            if c[i] < mp.mpf(2) ** -32:
                out.append(("\tneg.l\td0\n" if sign < 0 else "") + "\tadd.l\t#0x%08x,d0" % k)
                acc = c[i]
                continue
            out.append("\tmove.l\td0,d1\n\tmoveq\t#0,d0")
            narrow = False
        else:
            out.append("\tbsr\t%s" % ("mul48" if acc < mp.mpf(2) ** -16 else "mul64"))
        if sign > 0:
            out.append("\tadd.l\t#0x%08x,d1\n\tmove.l\t#0x%08x,d4\n\taddx.l\td4,d0" % (k & 0xFFFFFFFF, k >> 32))
        else:
            out.append("\tmove.l\t#0x%08x,d4\n\tsub.l\td1,d4\n\tmove.l\t#0x%08x,d5\n\tsubx.l\td0,d5\n\tmove.l\td4,d1\n\tmove.l\td5,d0" % (k & 0xFFFFFFFF, k >> 32))
        acc = c[i]
    out.append("\t.endm")


def ext(v):
    """an extended precision number, three longs"""
    v = mp.mpf(v)
    if not v:
        return "0, 0, 0"
    m, e = mp.frexp(abs(v))
    k = int(mp.nint(m * 2 ** 64))
    if k == 2 ** 64:
        k, e = k // 2, e + 1
    return "0x%08x, 0x%08x, 0x%08x" % ((e + 16382 | (32768 if v < 0 else 0)) << 16, k >> 32, k & 0xFFFFFFFF)


def fpoly(name, f, n, lo, hi):
    c, err = fit(f, n, lo, hi)
    out.append("\n| %s: largest error 2 ^ %.1f; the last coefficient first" % (name, mp.log(abs(err), 2)))
    out.append("%s:" % name)
    out.extend("\t.long\t" + ext(x) for x in c[::-1])


sq = mp.sqrt
P4 = (mp.pi / 4) ** 2 * mp.mpf("1.001")
poly("P_SIN", lambda z: (1 - mp.sin(sq(z)) / sq(z)) / z, 9, -1, 0, P4)
poly("P_COS", lambda z: (1 - mp.cos(sq(z))) / z, 9, -1, 0, P4)
poly("P_ATAN", lambda z: (1 - mp.atan(sq(z / 2048)) / sq(z / 2048)) / z, 5, -1, 0, mp.mpf("0.56"))
poly("P_SINH", lambda z: (mp.sinh(sq(z / 16)) / sq(z / 16) - 1) / z, 6, 1)
poly("P_TANH", lambda z: (1 - mp.tanh(sq(z / 16)) / sq(z / 16)) / z, 11, -1)
poly("P_EXP", lambda z: (mp.power(2, z / 1024) - 1) / z, 5, 1)
lg = lambda z: mp.log(1 + z / 2048, 2) * 1024 / z
poly("P_LOGP", lg, 5, -1, mp.mpf("-0.36"), mp.mpf("0.36"))
poly("P_LOGM", lambda z: lg(-z), 5, 1, mp.mpf("-0.36"), mp.mpf("0.36"))

C2 = 1 / mp.ln2 / 2
poly("P_LOGQP", lambda z: (C2 - lg(z)) / z * 4096, 4, -1, mp.mpf("-0.36"), mp.mpf("0.36"))   # what is missing to log2(e) / 2
poly("P_LOGQM", lambda z: (lg(-z) - C2) / z * 4096, 4, 1, mp.mpf("-0.36"), mp.mpf("0.36"))

out.append("\n\t.macro\tTABLES")
out.append("t_exp1:\t\t\t\t\t| 2 ^ (i / 32 - 1)")
out += ["\t.long\t" + ", ".join(fix(mp.power(2, mp.mpf(i + k) / 32 - 1)) for k in range(2)) for i in range(0, 32, 2)]
out.append("t_exp2:\t\t\t\t\t| 2 ^ (i / 1024) - 1")
out += ["\t.long\t" + ", ".join(fix(mp.power(2, mp.mpf(i + k) / 1024) - 1) for k in range(2)) for i in range(0, 32, 2)]
out.append("t_atan:\t\t\t\t\t| atan(i / 32)")
out += ["\t.long\t" + ", ".join(fix(mp.atan(mp.mpf(i + k) / 32)) for k in range(min(2, 33 - i))) for i in range(0, 33, 2)]
out.append("t_logc:\t\t\t\t\t| for a mantissa m from (64 + i) / 128: c near 256 / m, or 256 / 2 m below the root of 1/2")
low = [i for i in range(64) if (64 + i + mp.mpf(1) / 2) / 128 < sq(mp.mpf(1) / 2)]
NLOW = len(low)
cc = []
for i in range(64):
    m = (64 + i + mp.mpf(1) / 2) / 128 * (2 if i < NLOW else 1)
    cc.append(256 if i in (0, 63) else max(182, int(mp.nint(256 / m))))    # 182: so that no logarithm in the table is above 1/2
for i in range(64):             # the largest rest
    a, b = [mp.mpf(64 + j) / 128 * (2 if i < NLOW else 1) * cc[i] / 256 - 1 for j in (i, i + 1)]
    assert max(abs(a), abs(b)) <= mp.mpf(1) / 64 and abs(mp.log(mp.mpf(cc[i]) / 256, 2)) < .5, (i, a, b)
out += ["\t.word\t" + ", ".join(map(str, cc[i:i + 16])) for i in range(0, 64, 16)]
out.append("t_log1:\t\t\t\t\t| - log2(c / 256), 96 bits; those from the root of 1/2 on are below 0")
out += ["\t.long\t" + fix(-mp.log(mp.mpf(c) / 256, 2), 96) for c in cc]
out.append("t_log2:\t\t\t\t\t| - log2(1 - k / 4096), k from -64 to 64")
out += ["\t.long\t" + fix(-mp.log(1 - mp.mpf(k) / 4096, 2), 96) + ("\t| k = 0" if not k else "") for k in range(-64, 65)]
out.append("t_2pi:\t\t\t\t\t| 2 / pi in words")
p = int(mp.floor(2 / mp.pi * mp.mpf(2) ** 1280)) if mp.mp.prec > 1300 else None
mp.mp.prec = 1400
p = int(mp.floor(2 / mp.pi * mp.mpf(2) ** 1280))
mp.mp.prec = 400
w = [p >> 1264 - 16 * i & 0xFFFF for i in range(80)]
out += ["\t.word\t" + ", ".join("0x%04x" % x for x in w[i:i + 10]) for i in range(0, 80, 10)]


def digits(v, half):
    x = int(mp.nint(v * mp.mpf(2) ** 128))
    return "\t.word\t" + ", ".join("0x%04x" % (x >> 128 - 16 * i & 0xFFFF) for i in range(9)) + ", 0x%04x, 0x%04x, %d" % (*divmod(int(mp.mpf(2) ** 32 / v / (2 if half else 1)), 65536), half)


out.append("c_pi2:\t\t\t\t\t| pi / 2: a word before the point, 8 after it; 2 / pi; 0")
out.append(digits(mp.pi / 2, 0))
out.append("c_ln2:\t\t\t\t\t| ln 2 the same way; half of 1 / ln 2; 1")
out.append(digits(mp.ln2, 1))
out.append("c_log2e:\t.long\t%s\t| log2(e) / 2, 96 bits" % fix(1 / mp.ln2 / 2, 96))
out.append("\t.endm")
for n, v in (("PIQ", mp.pi / 4), ("LN2", mp.ln2), ("LG2X2", 2 * mp.log(2, 10))):
    a, b = fix(v).split(", ")
    out.append("\t.equ\t%s_H, %s\n\t.equ\t%s_L, %s" % (n, a, n, b))
out.append("\t.equ\tNLOW, %d" % NLOW)
out += ["\n\t.macro\tFTABLES\t\t\t\t| extended precision, for the FPU"]
z2 = lambda f: (lambda z: f(sq(z)) if z > 0 else mp.re(f(mp.mpc(0, sq(-z)))))
fpoly("f_sin", lambda z: (mp.sin(sq(z)) / sq(z) - 1) / z, 8, 0, P4)
fpoly("f_cos", lambda z: (mp.cos(sq(z)) - 1) / z, 8, 0, P4)
fpoly("f_atan", lambda z: (mp.atan(sq(z)) / sq(z) - 1) / z, 5, 0, mp.mpf("0.00028"))
fpoly("f_sinh", lambda z: (mp.sinh(sq(z)) / sq(z) - 1) / z, 7, 0, mp.mpf("0.25"))
fpoly("f_exp", lambda r: mp.expm1(r) / r, 8, mp.mpf("-0.0113"), mp.mpf("0.0113"))
fpoly("f_ln", lambda r: (mp.log1p(r) - r) / r ** 2, 10, mp.mpf("-0.015626"), mp.mpf("0.015626"))


def cut(v, bits):
    """the upper bits of v, and what is left"""
    m, e = mp.frexp(v)
    h = mp.ldexp(mp.floor(mp.ldexp(m, bits)), e - bits)
    return h, v - h


h1, r1 = cut(mp.pi / 2, 47)
h2, r2 = cut(r1, 47)
out.append("f_2pi:\t.long\t%s\t| 2 / pi, and pi / 2 in three parts" % ext(2 / mp.pi))
out += ["\t.long\t" + ext(x) for x in (h1, h2, r2)]
h1, r1 = cut(mp.ln2 / 32, 46)
out.append("f_32ln:\t.long\t%s\t| 32 / ln 2, and ln 2 / 32 in two parts" % ext(32 / mp.ln2))
out += ["\t.long\t" + ext(x) for x in (h1, r1)]
out.append("f_ln2:\t.long\t" + ext(mp.ln2))
out.append("f_lg:\t.long\t" + ext(1 / mp.ln(10)))
out.append("f_pi:\t.long\t" + ext(mp.pi))
out.append("f_pi2:\t.long\t" + ext(mp.pi / 2))
h1, r1 = cut(1 / mp.ln2, 38)
out.append("f_k:\t.long\t%s\t| 1 / ln 2 in two parts, and whole" % ext(h1))
out += ["\t.long\t" + ext(x) for x in (r1, 1 / mp.ln2)]
out.append("f_exp2:\t\t\t\t\t| 2 ^ (i / 32)")
out += ["\t.long\t" + ext(mp.power(2, mp.mpf(i) / 32)) for i in range(32)]
out.append("f_atn:\t\t\t\t\t| atan(i / 32)")
out += ["\t.long\t" + ext(mp.atan(mp.mpf(i) / 32)) for i in range(33)]
out.append("f_c:")
out += ["\t.word\t" + ", ".join(map(str, cc[i:i + 16])) for i in range(0, 64, 16)]
out.append("f_log2:\t\t\t\t\t| - log2(c / 256): the first 32 bits behind the point, and the rest")
for c in cc:
    v = -mp.log(mp.mpf(c) / 256, 2)
    h1 = mp.nint(v * 2 ** 32) / 2 ** 32
    out.append("\t.long\t%s, %s" % (ext(h1), ext(v - h1)))
out.append("\t.endm")
t = ["\n".join(out) + "\n"]
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "doubtrans", "const.S"), "w", newline="\n").write(t[0])
print("\n".join(x for x in out if "error" in x), NLOW)
