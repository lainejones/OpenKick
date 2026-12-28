#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""softmodels.py - SoftKick with the stock 3.1 images of other models, in Copperline: A1200 40.68, and 40.63 (A500/A600/A2000) on an
A500 Plus with a CPU card, as Copperline has no A2000. Fast RAM is a Zorro III board. A2000ok: our own A2000 image there. Same run as softtest.py.
No 68060: Copperline 1.1.0 ignores ITT0 and ITT1 for a 68060's code, so it cannot run code from Zorro III memory under SoftKick's tables. WinUAE
(softuae.py) and the real 68060 do it right."""
import concurrent.futures as cf
import os
import sys

import boottest
import softtest

R = os.path.dirname(softtest.OWN)
A1200 = os.path.join(R, "KS ROM v3.1 (A1200) rev 40.68 (512k).rom")
A2000 = os.path.join(R, "KS ROM v3.1 (A500,A600,A2000) rev 40.63 (512k).rom")
JOBS = [(m, own, img, cpu) for m, own, img in (("A1200", os.path.join(R, "A1200.47.115.rom"), A1200), ("A500Plus", A2000, A2000), ("A2000ok", A2000, os.path.join(boottest.OUT, os.environ.get("RC", "rc2"), "OpenKick-a2000.rom")),
                                                ("A1200ok", os.path.join(R, "A1200.47.115.rom"), os.path.join(boottest.OUT, os.environ.get("RC", "rc2"), "OpenKick-a1200.rom")))
        for cpu in ("68030", "68040")]


def one(job):
    model, own, img, cpu = job
    name = "%s-%s%s" % (model, cpu, os.environ.get("LANE", ""))
    kick = os.path.join(boottest.OUT, "kick-" + name, "kick.rom")
    os.makedirs(os.path.dirname(kick), exist_ok=True)
    open(kick, "wb").write(open(img, "rb").read())
    files = [os.path.join(boottest.OUT, x) for x in ("SoftKick", "resdump", "reboot", "kicktag", "OkMMU", "mmutest", "okmmu.library")]
    t = boottest.boot(own, "model-" + name, softtest.RUN, files + [kick], cpu=cpu, prepare=softtest.early, done=("log.txt", "all done"),
                      machine=[('profile = "A4000"', 'profile = "%s"' % model.replace("A2000ok", "A500Plus").replace("A1200ok", "A1200")), ('motherboard = "8M"', 'z3 = "16M"')])

    def get(f):
        f = os.path.join(t, f)
        return open(f, encoding="latin1").read() if os.path.exists(f) else ""
    log, mmu = get("log.txt"), get("mmu.txt").strip().splitlines()[-1:]
    ok = "all done" in log and "tag: kept" in log and log.count("Kickstart 40.") >= 3 and " 0 FAIL" in "".join(mmu)
    return name, ok, mmu, log, open(os.path.join(t, "..", "emulator.log")).read()[-300:]


def main():
    bad = 0
    todo = [j for j in JOBS if not sys.argv[1:] or j[0] in sys.argv[1:]]
    with cf.ThreadPoolExecutor(6) as ex:
        for name, ok, mmu, log, emu in ex.map(one, todo):
            print("%-15s %s %s" % (name, "ok  " if ok else "FAIL", "".join(mmu)))
            bad += not ok
            if not ok:
                print(log + "\n" + emu)
    return bad


if __name__ == "__main__":
    raise SystemExit(main())
