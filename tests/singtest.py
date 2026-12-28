#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""singtest.py OURS.rom [ORIGINAL.rom [OURS_68000.rom]] - our mathieeesingbas.library against the original, call by call.

The original works only with a 68881 (on the A4000's ROM), so: original on a 68030 with FPU against ours on a 68030
with and without FPU, a 68040 and a 68060 without. Prints which calls differ and how often.
"""
import collections
import concurrent.futures as cf
import os
import subprocess
import sys

import boottest
import cputest

AUTORUN = "FailAt 30\nStack 20000\nTest:fputest >RAM:sing sing\nCopy RAM:sing Test:sing\n"


def one(j):
    name, rom, cpu, fpu = j
    if cpu == "68000":
        r = subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "blittest.py"), "fputest", "sing"], capture_output=True, text=True,
                           env={**os.environ, "MODEL": "A500Plus 68000", "ROM": rom, "FASTMEM": "8M", "NAME": "sing000"})
        x = r.stdout.split("\n")
        return name, x[0], "# end" in x, {tuple(l.split()[:3]): l.split()[3] for l in x if len(l.split()) == 4 and l[0] != "#"}
    t = boottest.boot(rom, "sing-" + name, AUTORUN.replace(" sing\n", " sing nomul\n") if name == "orig-int" else AUTORUN, [os.path.join(boottest.OUT, "fputest")], seconds=45, cpu=cpu, fpu=fpu, prepare=cputest.bare)
    f = os.path.join(t, "sing")
    x = open(f, encoding="latin1").read().split("\n") if os.path.exists(f) else []
    return name, x[0] if x else "", "# end" in x, {tuple(l.split()[:3]): l.split()[3] for l in x if l and l[0] != "#"}


def main():
    ours, orig = sys.argv[1], (sys.argv[2:] or [r"roms\A4000.40.68.rom"])[0]
    small = sys.argv[3:4]           # the image with the 68000 version: on a 68000 with Kickstart's A500 chips
    jobs = [("original", orig, "68030", True), ("orig-int", orig, "68030", False), ("030fpu", ours, "68030", True), ("030", ours, "68030", False), ("040", ours, "68040", True),
            ("060", ours, "68060", False)] + [("000", x, "68000", False) for x in small]
    with cf.ThreadPoolExecutor(5) as ex:
        got = list(ex.map(one, jobs))
    ref, bad = got[0], 0
    print("%-9s %s, %d results" % (ref[0], ref[1].strip(), len(ref[3])))
    for name, ident, end, r in got[2:]:
        d = [(k, ref[3].get(k), v) for k, v in r.items() if ref[3].get(k) != v]
        n0 = len(d)
        # results in the denormal range (the original loses bits; singhost.c proves ours), and fix without an FPU,
        # which cuts off in the original too (infinity and "not a number" give 0 there)
        d = [x for x in d if not (x[0][0] in ("mul", "div") and int(x[2], 16) & 0x7FFFFFFF <= 0x800000)
             and not (x[0][0] == "fix" and name in ("000", "030", "060") and (x[2] == got[1][3].get(x[0]) or int(x[0][1], 16) & 0x7F800000 == 0x7F800000))]
        n = collections.Counter(k[0] for k, _, _ in d)
        ok = end and (len(r) == len(ref[3]) or name == "orig-int") and not d
        bad += not ok
        print("%-9s %s, %d results, %s" % (name, ident, len(r), "the same (%d known differences)" % n0 if ok else "DIFFERENT: %s" % dict(n)))
        shown = collections.Counter()
        for k, a, b in d:
            shown[k[0]] += 1
            if shown[k[0]] <= 3:
                print("     %s: original %s, ours %s" % (" ".join(k), a, b))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
