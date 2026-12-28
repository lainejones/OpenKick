#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""strcoef.py - writes src/singtrans/const.S: the series and tables of mathieeesingtrans.library for the FPU of a 68040 or 68060. (The integer version's: ftrcoef.py)"""
import os

import mpmath as mp

mp.mp.prec = 200
out = ["| SPDX-License-Identifier: MPL-2.0", "| made by tools/strcoef.py: do not edit", "\t.macro\tFTABLES"]
eps = mp.mpf(2) ** -50


def d(v):
    return "\t.double\t0d" + mp.nstr(v, 19, min_fixed=-5, max_fixed=20)


def poly(name, text, f, n, lo, hi):
    """the highest term first"""
    c, err = mp.chebyfit(lambda z: f(z if abs(z) > eps else eps), [lo, hi], n, error=True)
    out.append("%s:\t\t\t\t\t| %s, largest error 2 ^ %.1f" % (name, text, mp.log(err, 2)))
    out.extend(d(x) for x in c)


q = (mp.pi / 4 + mp.mpf(1) / 1000) ** 2
poly("f_sin", "sin x = x + x z f(z), z = x ^ 2", lambda z: (mp.sin(mp.sqrt(z)) / mp.sqrt(z) - 1) / z, 4, 0, q)
poly("f_cos", "cos x = 1 + z f(z)", lambda z: (mp.cos(mp.sqrt(z)) - 1) / z, 5, 0, q)
poly("f_atan", "atan x = x + x z f(z), x to 1 / 32", lambda z: (mp.atan(mp.sqrt(z)) / mp.sqrt(z) - 1) / z, 3, 0, mp.mpf(1) / 1000)
poly("f_sinh", "sinh x = x + x z f(z), x to 1 / 2", lambda z: (mp.sinh(mp.sqrt(z)) / mp.sqrt(z) - 1) / z, 4, 0, mp.mpf(1) / 4)
r = mp.log(2) / 63
poly("f_exp", "e ^ x = 1 + x f(x), x to ln 2 / 64", lambda x: (mp.exp(x) - 1) / x, 4, -r, r)
C = [mp.mpf(1) if i == 0 else mp.mpf(1) / 2 if i == 31 else mp.nint(256 / (1 + (i + mp.mpf(1) / 2) / 32)) / 256 for i in range(32)]       # about 1 / mantissa; the mantissa times this is exact, and 1 next to 1
R = [c * (1 + mp.mpf(i + e) / 32) - 1 for i, c in enumerate(C) for e in (0, 1)]
poly("f_log", "log2(1 + x) = x f(x), x from %.4f to %.4f" % (min(R), max(R)), lambda x: mp.log(1 + x, 2) / x, 6, min(R), max(R))
out.append("f_32ln:" + d(32 / mp.log(2)) + "\t\t| 32 / ln 2, ln 2 / 32")
out.append(d(mp.log(2) / 32))
for n, v in (("f_ln2", mp.log(2)), ("f_lg", mp.log(2, 10)), ("f_pi2", mp.pi / 2), ("f_pi", mp.pi)):
    out.append("%s:%s" % (n, d(v)))
one = mp.nint(mp.pi / 2 * 2 ** 36) / 2 ** 36
out.append("f_2pi:%s\t\t| 2 / pi, pi / 2 in two parts, the first with 37 bits" % d(2 / mp.pi))
out.append(d(one))
out.append(d(mp.pi / 2 - one))
out.append("f_atn:\t\t\t\t\t| atan(i / 32)")
out.extend(d(mp.atan(mp.mpf(i) / 32)) for i in range(33))
out.append("f_exp2:\t\t\t\t\t| 2 ^ (i / 32)")
out.extend(d(mp.power(2, mp.mpf(i) / 32)) for i in range(32))
out.append("f_log2:\t\t\t\t\t| for a mantissa from 1 + i / 32: minus log2(c), and c, about 1 / mantissa")
for c in C:
    out.append(d(-mp.log(c, 2)) + "\n" + d(c))
out.append("\t.endm")
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "singtrans", "const.S"), "w", newline="\n").write("\n".join(out) + "\n")
print("\n".join(x for x in out if "error" in x))
