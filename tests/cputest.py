#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""cputest.py ROM [MACHINE ...] - okmmu.library, the FPU and the math libraries on every CPU Copperline has.

Boots them side by side (out/boot/cpu-*). mmutest and fputest run in each; the math results are compared
with Python's to the last bits.
"""
import concurrent.futures as cf
import math
import os
import struct
import sys

import boottest

OUT = boottest.OUT
#           CPU       FPU    has an MMU
MACHINES = {"020": ("68020", True, False), "ec030": ("68EC030", True, False), "030": ("68030", True, True), "030nofpu": ("68030", False, True),
            "ec040": ("68EC040", False, False), "040": ("68040", True, True), "lc040": ("68040", False, True),
            "060": ("68060", True, True), "ec060": ("68EC060", False, False), "lc060": ("68060", False, True),
            "040lib": ("68040", True, True)}        # with SetPatch and the 68040.library of the disk; the others without
AUTORUN = """FailAt 30
Stack 20000
Test:mmutest >Test:mmu.txt Test:okmmu.library 3
Test:fputest >Test:switch.txt switch
Test:fputest >Test:ops.txt ops
Test:fputest >Test:math0 math 0
Test:fputest >Test:math1 math 1
Test:fputest >Test:math2 math 2
Test:fputest >Test:math3 math 3
Echo >Test:done.txt "all done"
"""
IN = [1.0, .5, .25, 3.0] + [struct.unpack(">f", struct.pack(">I", x))[0] for x in (
    0x3DCCCCCD, 0x3F7FFFFE, 0x40490FDB, 0x42C80000, 0x3A83126F, 0x3F3504F3, 0x41200000, 0x3EAAAAAB)]
F = {"add": lambda a, b: a + b, "sub": lambda a, b: a - b, "mul": lambda a, b: a * b, "div": lambda a, b: a / b, "pow": lambda a, b: a ** b}


def off(line):
    """how many units in the last place a result is off; None: not defined"""
    kind, name, a, b, h = line.split()
    a, b = int(a), int(b)
    try:
        want = F[name](IN[a], IN[b]) if name in F else getattr(math, name)(IN[a])
        if kind == "s":
            struct.pack(">f", want)
    except (ValueError, OverflowError):
        return None
    f, i = (">f", ">i") if kind == "s" else (">d", ">q")
    return abs(struct.unpack(i, struct.pack(f, want))[0] - struct.unpack(i, bytes.fromhex(h))[0])


def bare(sysdir):
    """no SetPatch, no CPU library: the MMU is nobody's"""
    f = os.path.join(sysdir, "S", "Startup-Sequence")
    t = open(f, encoding="latin1").read()
    assert "C:SetPatch QUIET\n" in t
    open(f, "w", encoding="latin1", newline="\n").write(t.replace("C:SetPatch QUIET\n", ""))
    os.remove(os.path.join(sysdir, "Libs", "68040.library"))


def one(rom, name):
    cpu, fpu, mmu = MACHINES[name]
    t = boottest.boot(rom, "cpu-" + name, AUTORUN, [os.path.join(OUT, f) for f in ("mmutest", "fputest", "okmmu.library")],
                      seconds=50, cpu=cpu, fpu=fpu, prepare=None if name == "040lib" else bare, done=("done.txt", "all done"))

    def get(f):
        f = os.path.join(t, f)
        return open(f, encoding="latin1").read() if os.path.exists(f) else ""
    m, s, x = get("mmu.txt"), get("switch.txt").strip() + "\n   " + get("ops.txt"), "".join(get("math%d" % i) for i in range(4))
    last = (m.strip().split("\n") or [""])[-1]
    bad = []
    if " 0 FAIL" not in last or last.startswith("mmutest: no MMU") == mmu:
        bad.append("MMU")
    if ("PASS" if fpu and cpu != "68060" else "no FPU") not in s:       # 3.1 switches the 68060's FPU off
        bad.append("FPU switch")
    worst = {}
    for l in x.splitlines():
        if l and l[0] in "sd" and len(l.split()) == 5:
            o, k = off(l), " ".join(l.split()[:2])
            if o is not None:
                worst[k] = max(worst.get(k, 0), o)
    crash = [l for l in x.splitlines() if l.startswith("!")]
    if crash:
        s += "\n   ".join(["   math:"] + crash) if len(crash) < 6 else "   math: %d functions crash, first: %s\n   (%s)" % (
            len(crash), crash[0], " ".join("".join(l.split()[1:3]) for l in crash))
        bad.append("math")
    if x.count("# end") != 4:
        bad.append("%d of 4 math libraries finished; last: %s" % (x.count("# end"), (x.strip().split("\n") or [""])[-1]))
    s += "\n   " + ", ".join(sorted({l[2:] for l in x.splitlines() if l.startswith("# Attn") or ".library" in l}))
    return name, bad, m, s.strip(), worst


def main():
    sys.stdout.reconfigure(errors="replace")
    names = sys.argv[2:] or list(MACHINES)
    with cf.ThreadPoolExecutor(11) as ex:
        got = list(ex.map(lambda n: one(sys.argv[1], n), names))
    for name, bad, m, s, worst in got:
        print("== %-8s %s" % (name, "FAIL: " + "; ".join(bad) if bad else "ok"))
        print("   " + m.strip().replace("\n", "\n   ") + "\n   " + s)
        print("   off by more than 1 in the last place: " + (", ".join("%s %d" % (k, v) for k, v in sorted(worst.items()) if v > 1) or "none")
              + " (%d functions)" % len(worst))
    return any(g[1] for g in got)


if __name__ == "__main__":
    sys.exit(main())
