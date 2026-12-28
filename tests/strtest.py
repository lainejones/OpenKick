#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""strtest.py [SEED] - our mathieeesingtrans.library on five emulated machines, strcmp's answers against exact ones (mpmath), a minute.
strtest.py [-l] FILE... - only the comparison, of files strcmp wrote. -l also lists the answers that are more than MOST units off or special and different.
Units are of the last of the 24 bits. Special arguments have to give the answer of the IEEE rules."""
import concurrent.futures as cf
import math
import os
import struct
import subprocess
import sys

import mpmath as mp

from dtrtest import FAST, HERE, INF, NAMES, ROOT, off, right, sgl

MOST = {"Sin": .75, "Cos": .75, "Tan": .75, "Sincos": .75, "Sqrt": .5, "Tieee": 0, "Fieee": 0}
LANES = [("68000", dict(FAST, MODEL="A500Plus 68000", ROM="roms/A2000.40.63.rom"), 200, ""), ("68030", dict(FAST, MODEL="A4000 68030"), 1500, ""), ("68040", dict(FAST, MODEL="A4000 68040"), 1500, ""), ("68030+68882", {}, 1500, ""),
         ("code for a 68040/68060 FPU", {}, 1500, "fpx")]


def look(path, tell):
    d = open(path, "rb").read()
    worst, wrong, text, n = {}, {}, [], len(d) // 40
    for k in range(n):
        q = struct.unpack_from(">10I", d, 40 * k)
        name, x, y, got = NAMES[q[0]], sgl(q[1]), sgl(q[3]), sgl(q[5])
        if name in ("Tieee", "Fieee"):
            u = [0 if q[5] == q[1] else INF]
        elif name == "Sincos":
            u = [off(right("Sin", x, y), got, 24, -149, 128), off(right("Cos", x, y), sgl(q[7]), 24, -149, 128)]
        else:
            u = [off(right(name, x, y), got, 24, -149, 128)]
        t = max((v for v in u if v is not None), default=None)
        if t is not None and t < INF:
            worst[name] = max(worst.get(name, 0), t)
        if t is not None and t > MOST.get(name, .6) or q[9] & ~15:
            wrong[name] = wrong.get(name, 0) + 1
            if tell and wrong[name] <= tell:
                text.append("  %s %08x %08x (%.9g, %.9g): %08x %08x flags %x, off %s" % (name, q[1], q[3], x, y, q[5], q[7], q[9], u))
    text.append("%s : %d answers, %d wrong %s" % (path, n, sum(wrong.values()), wrong or ""))
    text.append("    largest errors: " + ", ".join("%s %.3f" % (a, worst[a]) for a in NAMES if a in worst))
    return sum(wrong.values()), "\n".join(text)


def lane(a):
    i, (name, env, n, lib), seed = a
    out = os.path.join(ROOT, "out", "boot", "blit-str%dstrcmp" % i, "test", "str.bin")
    if os.path.exists(out):
        os.remove(out)
    r = subprocess.run([sys.executable, os.path.join(HERE, "blittest.py"), "strcmp", lib or "Test:mathieeesingtrans.library", "map", str(seed + i), str(n)], capture_output=True, text=True, cwd=ROOT,
                       env={**os.environ, "LIMIT": "50", **env, "NAME": "str%d" % i, "FILES": "out/mathieeesingtrans.library"})
    if "ended" not in r.stdout or not os.path.exists(out) or not lib and "out of memory again" not in r.stdout:
        return name, None, r.stdout[-300:]
    return (name, *look(out, 12))


def main():
    args = sys.argv[1:]
    if args and not args[0].isdigit():
        got = [("", *look(a, 12 if "-l" in args else 0)) for a in args if a != "-l"]
    else:
        with cf.ProcessPoolExecutor(5) as ex:
            got = list(ex.map(lane, [(i, l, int((args or ["1"])[0]) * 100) for i, l in enumerate(LANES)]))
    for name, bad, text in got:
        print("==" if name else "", name, "did not finish" if bad is None else "")
        print(text)
    return any(bad != 0 for _, bad, _ in got)


if __name__ == "__main__":
    sys.exit(main())
