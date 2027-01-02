#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""xsys.py ROM ROM... - xSysInfo's figures (https://github.com/reinauer/xSysInfo) with each ROM in Copperline, side by side.
XSYS= its unpacked drawer, which is not part of this repository. MODEL="A1200 68EC020": another machine than the A4000 with a 68030.
An emulator: good for comparing ROMs on one machine, not for what a real Amiga reaches."""
import os, re, shutil, sys
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

WANTED = ("Dhrystones", "MIPS", "MFLOPS", "Memory Speed")


def one(job):
    k, rom = job
    how = {}
    if os.environ.get("MODEL"):
        model, cpu = os.environ["MODEL"].split()
        how = dict(cpu=cpu, fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % model), ('motherboard = "8M"\n', "")])
    t = b.boot(rom, "xsys%d" % k, "Stack 20000\nSYS:xs/xSysInfo FULL >Test:full.txt\nEcho end >Test:end.txt\n", [], 90,
               prepare=lambda d: shutil.copytree(os.environ["XSYS"], os.path.join(d, "xs"), ignore=shutil.ignore_patterns("Catalogs")),
               done=("end.txt", "end"), **how)
    p = os.path.join(t, "full.txt")
    s = open(p, encoding="latin1").read() if os.path.exists(p) else ""
    s = s[s.find("=== SPEED"):]
    return {w: m.group(1).strip() for w in WANTED for m in [re.search(r"^%s:(.*)$" % w, s, re.M)] if m}


roms = sys.argv[1:]
with ThreadPoolExecutor(4) as e:
    got = list(e.map(one, enumerate(roms)))
for r, g in zip(roms, got):
    print(r, *("%s %s" % (w, g.get(w, "MISSING")) for w in WANTED), sep="\n    ")
sys.exit(any(len(g) < len(WANTED) for g in got))
