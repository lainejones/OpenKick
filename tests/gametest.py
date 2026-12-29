#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""gametest.py MACHINE ROM31 OURS DISKDIR [NAME...] - start real disks under 3.1 and under ours in Copperline, with the same clicks at the same
times, and put the pictures side by side: out/games/MACHINE-NAME.png (above 3.1, below ours). MACHINE: A500 (68000, 1 MB), A600 or A1200.
DISKDIR: one drawer for each program with its disks in it, in the order of the drives; they are only read. The disks are not part of OpenKick."""
import concurrent.futures as cf
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
from PIL import Image, ImageChops, ImageDraw

SHOTS = (20, 40, 60, 90, 120, 160)
CLICKS = (45, 65, 75, 95, 105, 125, 140)
MACHINES = {"A500": ("A500", "68000", 'chip = "512K"\nslow = "512K"\n'), "A600": ("A600", "68000", 'chip = "1M"\n'), "A1200": ("A1200", "68EC020", 'chip = "2M"\n')}
OUT = os.path.join(b.OUT, "games")


def start(machine, rom, tag, name, disks):
    prof, cpu, mem = MACHINES[machine]
    base = os.path.join(OUT, "%s-%s-%s" % (machine, name, tag))
    t = '[machine]\nprofile = "%s"\n\n[cpu]\nmodel = "%s"\n\n[memory]\n%s\n[floppy]\ndrives = %d\n' % (prof, cpu, mem, len(disks))
    for i, d in enumerate(disks):
        t += '\n[floppy.df%d]\npath = "%s"\nwrite_protected = true\n' % (i, d.replace("\\", "/"))
    open(base + ".toml", "w", encoding="utf-8").write(t)
    pics = ["%s-%d.png" % (base, s) for s in SHOTS]
    for p in pics:
        if os.path.exists(p):
            os.remove(p)
    cmd = [b.EXE, "--config", base + ".toml", "--noaudio", "--serial", "off", "--warp-until", str(SHOTS[-1])]
    for c in CLICKS:
        cmd += ["--click-after", str(c), "left", "200"]
    for s, p in zip(SHOTS, pics):
        cmd += ["--screenshot-after", str(s), p]
    try:
        r = subprocess.run(cmd + [os.path.abspath(rom)], capture_output=True, text=True, errors="replace", timeout=100)
        open(base + ".log", "w", encoding="utf-8").write(r.stdout + r.stderr)
    except subprocess.TimeoutExpired:
        open(base + ".log", "w").write("timed out")
    return pics


def sheet(machine, name, old, new):
    w, h = 300, 225
    im = Image.new("RGB", (w * len(SHOTS), 2 * h + 14), (40, 40, 40))
    say = []
    for i, (p, q) in enumerate(zip(old, new)):
        a, c = (Image.open(x).convert("RGB") if os.path.exists(x) else None for x in (p, q))
        for k, x in enumerate((a, c)):
            if x:
                im.paste(x.resize((w - 4, h - 2)), (i * w, 14 + k * h))
        if a and c:
            d = ImageChops.difference(a, c.resize(a.size)).convert("L").point(lambda v: 255 if v > 24 else 0)
            say.append("%3d%%" % round(100 * d.histogram()[255] / (a.size[0] * a.size[1])))
        else:
            say.append("none")
        ImageDraw.Draw(im).text((i * w + 4, 1), "%d s, differs %s" % (SHOTS[i], say[-1]), fill=(255, 255, 0))
    im.save(os.path.join(OUT, "%s-%s.png" % (machine, name)))
    print("%-6s %-14s %s" % (machine, name, " ".join(say)), flush=True)


def main(machine, rom31, ours, root, *names):
    os.makedirs(OUT, exist_ok=True)
    with cf.ThreadPoolExecutor(8) as ex:
        jobs = []
        for n in names or sorted(os.listdir(root)):
            disks = sorted(os.path.join(root, n, f) for f in os.listdir(os.path.join(root, n)) if f.lower().endswith(".adf"))[:4]
            jobs.append((n, ex.submit(start, machine, rom31, "31", n, disks), ex.submit(start, machine, ours, "ok", n, disks)))
        for n, x, y in jobs:
            sheet(machine, n, x.result(), y.result())


if __name__ == "__main__":
    if len(sys.argv) < 5:
        sys.exit(__doc__)
    main(*sys.argv[1:])
