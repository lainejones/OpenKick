#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""disktry.py ROM,ROM... DISK.adf... - what each ROM makes of a game disk, in Copperline: a row for each disk and ROM, a picture at each of AT="15 30 50 70 90" seconds: out/disktry.png.
MACHINE="A500 68000", MEM='chip = "512K"\\nslow = "512K"'; MORE= more options of Copperline, for all. The disks are not part of OpenKick."""
import concurrent.futures as cf
import os
import subprocess
import sys

import boottest as b
from PIL import Image, ImageDraw

AT = os.environ.get("AT", "15 30 50 70 90").split()
PROF, CPU = os.environ.get("MACHINE", "A500 68000").split()
MEM = os.environ.get("MEM", 'chip = "512K"\\nslow = "512K"').replace("\\n", "\n")
OUT = os.path.join(b.OUT, "rt", "run")


def one(a):
    rom, disk = a
    n = os.path.join(OUT, "%s-%s" % (os.path.basename(disk)[:-4], os.path.basename(rom)[:-4].replace(" ", "_")[:24]))
    open(n + ".toml", "w", encoding="utf-8").write('[machine]\nprofile = "%s"\n\n[cpu]\nmodel = "%s"\n\n[memory]\n%s\n\n[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = true\n' % (PROF, CPU, MEM, os.path.abspath(disk).replace("\\", "/")))
    for t in AT:
        if os.path.exists("%s-%s.png" % (n, t)):
            os.remove("%s-%s.png" % (n, t))
    try:
        r = subprocess.run([b.EXE, "--config", n + ".toml", "--noaudio", "--serial", "off", "--warp-until", AT[-1]] + [x for t in AT for x in ("--screenshot-after", t, "%s-%s.png" % (n, t))] + os.environ.get("MORE", "").split() + [os.path.abspath(rom)], capture_output=True, text=True, errors="replace", timeout=int(os.environ.get("LIMIT", "110")))
        open(n + ".log", "w", encoding="utf-8").write(r.stdout + r.stderr)
    except subprocess.TimeoutExpired:
        open(n + ".log", "w").write("timed out")
    return n


def main(roms, *disks):
    jobs = [(r, d) for d in disks for r in roms.split(",")]
    with cf.ThreadPoolExecutor(int(os.environ.get("JOBS", "8"))) as ex:
        res = list(ex.map(one, jobs))
    im = Image.new("RGB", (len(AT) * 260, len(jobs) * 216), (40, 40, 40))
    for y, n in enumerate(res):
        ImageDraw.Draw(im).text((4, y * 216 + 1), os.path.basename(n), fill=(255, 255, 0))
        for x, t in enumerate(AT):
            if os.path.exists("%s-%s.png" % (n, t)):
                im.paste(Image.open("%s-%s.png" % (n, t)).convert("RGB").resize((256, 200)), (x * 260, y * 216 + 14))
    im.save(os.path.join(b.OUT, "disktry.png"))


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
