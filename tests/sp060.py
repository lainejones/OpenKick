#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""sp060.py ROM [MACHINE ...] | uae ROM | show - ok060.library (docs/cpu060.md), started from the boot list.

Copperline: 060 and lc060 with it, 060mmu with okmmu.library on as well, 040 where it must stay out of the way.
uae: writes the configs "OpenKick sp060" and "OpenKick sp060mmu" (run each with run_gui_test, volume DH1); show: what they left.
"""
import concurrent.futures as cf
import os
import shutil
import subprocess
import sys

import boottest
import cputest
import mkuae

OUT = boottest.OUT
MACHINES = {"060": ("68060", True, False), "lc060": ("68060", False, False), "060mmu": ("68060", True, True), "040": ("68040", True, False), "030": ("68030", True, False)}
M040 = {"040": ("68040", True, False), "040mmu": ("68040", True, True), "030": ("68030", True, False)}          # sp040.py
LIB = "ok060.library"
FILES = [os.path.join(OUT, f) for f in ("sptest", "fpuprog", "fpufast", "fputest", "mmutest", "okmmu.library", "swprobe", "fpdenorm", "fppend")]
RUN = """FailAt 30
Stack 20000
Copy RAM:OpenKick.log Test:boot.txt
Test:swprobe >Test:probe.txt
Test:fputest >Test:switch.txt switch
Test:fputest >Test:ops.txt ops
Test:fpdenorm >Test:denorm.txt
Test:fppend >Test:pend.txt
Test:sptest >Test:sp.txt
Run >NIL: Test:fpuprog >Test:p2 2
Run >NIL: Test:fpufast >Test:f2 2
Test:fpufast >Test:f1 1
Test:fpuprog >Test:p1 1
Wait 2
Version >Test:lib.txt 68060.library
Version >>Test:lib.txt 68040.library
Test:fputest >Test:math0 math 0
Test:fputest >Test:math1 math 1
Test:fputest >Test:math2 math 2
Test:fputest >Test:math3 math 3
Version >Test:ver.txt ok060.library
Echo >Test:end.txt "finished"
"""


def prepare(mmu, lib=None):
    def f(sysdir):
        cputest.bare(sysdir)
        d = os.path.join(sysdir, "OpenKick")
        os.makedirs(os.path.join(d, "Libs"), exist_ok=True)
        t = "MODULE Libs/%s\n" % LIB
        shutil.copy(os.path.join(OUT, lib or LIB), os.path.join(d, "Libs"))
        if mmu:
            shutil.copy(os.path.join(OUT, "okmmu.library"), os.path.join(d, "Libs"))
            shutil.copy(os.path.join(OUT, "OkMMU"), d)
            t += "MODULE Libs/okmmu.library\nWAIT OkMMU ON COPYBACK\n"
        open(os.path.join(d, "Boot"), "w", newline="\n").write(t)
    return f


def softfloat(name):
    """WinUAE's exact FPU: the usual one has 64 bits, Motorola's package counts on all 80"""
    f = os.path.join(mkuae.DST, name + ".uae")
    t = open(f, encoding="latin1").read().replace("fpu_strict=false", "fpu_strict=true")
    open(f, "w", encoding="latin1").write(t + "fpu_softfloat=true\n")


def report(name, t):
    def get(f):
        f = os.path.join(t, f)
        return open(f, encoding="latin1").read().strip() if os.path.exists(f) else "(%s: not there)" % os.path.basename(f)
    x = "\n".join(get("math%d" % i) for i in range(4))
    crash = [l for l in x.splitlines() if l.startswith("!")]
    worst = {}
    for l in x.splitlines():
        if l and l[0] in "sd" and len(l.split()) == 5:
            o, k = cputest.off(l), " ".join(l.split()[:2])
            if o is not None:
                worst[k] = max(worst.get(k, 0), o)
    ok = " 0 FAIL" in get("sp.txt") and "PASS" in get("switch.txt") and x.count("# end") == 4 and not crash and get("end.txt") == "finished"
    prog, pbad = [], 0
    for f in ("p1", "p2", "f1", "f2"):
        if os.path.exists(os.path.join(t, f)):
            r = subprocess.run([sys.executable, os.path.join(boottest.HERE, "fpucmp.py"), os.path.join(boottest.HERE, "data", "fpuprog-030-%s.txt" % f),
                                os.path.join(t, f)], capture_output=True, text=True)
            prog.append(r.stdout.strip() + r.stderr[-300:])
            pbad |= r.returncode
    ok = ok and not pbad
    print("==", name, "ok" if ok else "(see below)")
    print("   " + "\n".join([get(f) for f in ("boot.txt", "ver.txt", "switch.txt", "ops.txt", "sp.txt", "any.txt", "lib.txt") if f != "any.txt" or os.path.exists(os.path.join(t, f))]).replace("\n", "\n   "))
    print("   math: %d of 4 libraries finished, %d functions crash; off by more than 1: %s" % (
        x.count("# end"), len(crash), ", ".join("%s %d" % (k, v) for k, v in sorted(worst.items()) if v > 1) or "none"), *crash[:3], sep="\n      ")
    print("   compiled FPU programs, compared with a 68030:\n      " + ("\n      ".join(prog) or "not run"))


def main():
    global LIB, RUN, MACHINES
    is040 = "040" in os.path.basename(sys.argv[0])
    if is040:
        LIB, MACHINES = "ok040.library", M040
        RUN = RUN.replace("ok060.library", LIB).replace("Test:sptest >Test:sp.txt", "Test:sptest >Test:sp.txt any")
    pre, cpu0 = ("sp040", "040") if is040 else ("sp060", "060")
    sys.stdout.reconfigure(errors="replace")
    a = sys.argv[1:]
    if a[0] in ("uae", "show"):
        for n in (pre, pre + "mmu") + ((pre + "fix",) if is040 else ()):
            t = mkuae.testdir(cpu0, n)
            if a[0] == "show":
                report(n, t)
                continue
            base = os.path.join(mkuae.BOX, "sys-" + n)
            shutil.rmtree(base, ignore_errors=True)
            shutil.copytree(boottest.DISK, base)
            if n.endswith("fix"):
                import uae040
                uae040.main()
            prepare(n.endswith("mmu"), os.path.join("uae040", LIB) if n.endswith("fix") else None)(base)
            mkuae.config("OpenKick " + n, cpu0 + "mmu", a[1], t, LIB, [], autorun=RUN, sysdir=base, files=FILES)
            softfloat("OpenKick " + n)
        return

    def one(n):
        cpu, fpu, mmu = MACHINES[n]
        run = RUN if cpu == "68030" else "\n".join(l for l in RUN.split("\n") if "Test:fpu" not in l or "fputest" in l)   # they hang on its 68040 and 68060
        return n, boottest.boot(a[0], ("sp4-" if is040 else "sp-") + n, run.replace("sp.txt", "sp.txt notrace") if cpu == "68060" else run.replace("Test:fputest >Test:math0", "Test:sptest >Test:any.txt any\nTest:fputest >Test:math0"), FILES, seconds=100, cpu=cpu, fpu=fpu, prepare=prepare(mmu))
    with cf.ThreadPoolExecutor(4) as ex:
        for n, t in ex.map(one, a[1:] or MACHINES):
            report(n, t)


if __name__ == "__main__":
    main()
