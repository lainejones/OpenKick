#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""dmatest.py ROM | uae ROM | show - CachePreDMA/CachePostDMA (docs/mmu.md) with tests/dmatest.c, on a bare system.

Copperline: 030, 040, 060 and two without an MMU. uae: writes "OpenKick 030dma", "040dma", "060dma" (run_gui_test, volume DH1, settle
40 s), with WinUAE's data cache. old.txt is okmmu.library 1.2, which leaves exec's own calls in place (out/okmmu12.library, if it is there).
"""
import concurrent.futures as cf
import os
import shutil
import sys

import boottest
import cputest
import mkuae

OUT = boottest.OUT
RUN = """FailAt 30
Stack 20000
Test:dmatest >Test:new.txt Test:okmmu.library keep
Echo >Test:end.txt finished
"""
OLD = RUN.replace("Test:dmatest >Test:new.txt Test:", "MakeDir RAM:old\nCopy Test:okmmu12.library RAM:old/okmmu.library\nTest:dmatest >Test:old.txt RAM:old/")
FILES = [os.path.join(OUT, f) for f in ("dmatest", "okmmu.library", "okmmu12.library") if os.path.exists(os.path.join(OUT, f))]


def report(name, t):
    for f in ("new.txt", "old.txt"):
        p = os.path.join(t, f)
        if os.path.exists(p):
            print("== %s %s\n   %s" % (name, f, open(p, encoding="latin1").read().strip().replace("\n", "\n   ")))
    if not os.path.exists(os.path.join(t, "end.txt")):
        print("==", name, "NOT finished")


def main():
    a = sys.argv[1:]
    old = "okmmu12.library" in " ".join(FILES)
    jobs = [(c + v, c, r) for c in ("030", "040", "060") for v, r in (("dma", RUN),) + ((("dmaold", OLD),) if old else ())]
    if a[0] in ("uae", "show"):
        base = os.path.join(mkuae.BOX, "sysbare")
        for n, c, run in jobs:
            t = mkuae.testdir(c, n)
            if a[0] == "show":
                report(n, t)
                continue
            if not os.path.exists(base):
                shutil.copytree(boottest.DISK, base)
                cputest.bare(base)
            mkuae.config("OpenKick " + n, c + "mmu", a[1], t, "DMA calls", [], autorun=run, sysdir=base, files=FILES)
            f = os.path.join(mkuae.DST, "OpenKick " + n + ".uae")
            s = "\n".join(l for l in open(f, encoding="latin1").read().splitlines() if not l.startswith(("cpu_data_cache", "uaeboard")))
            open(f, "w", encoding="latin1").write(s + "\nuaeboard=full+indirect\ncpu_data_cache=true\n")
        return
    jobs += [("020dma", "020", RUN), ("ec040dma", "ec040", RUN)]

    def one(j):
        cpu, fpu, _ = cputest.MACHINES[j[1]]
        return j[0], boottest.boot(a[0], j[0], j[2], FILES, seconds=50, cpu=cpu, fpu=fpu, prepare=cputest.bare)
    with cf.ThreadPoolExecutor(8) as ex:
        for n, t in ex.map(one, jobs):
            report(n, t)


if __name__ == "__main__":
    main()
