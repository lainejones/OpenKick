#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""machines.py IMAGEDIR DISK.adf [NAME...] - start one disk on many kinds of Amiga (Copperline), under 3.1 and under ours: out/machines.png (above
3.1, below ours). IMAGEDIR: the five images of tools/release.sh. The disk is not part of OpenKick."""
import concurrent.futures as cf
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
from PIL import Image, ImageDraw

# name: profile, cpu, memory, 3.1's image, ours
M = {
    "A500 512K": ("A500", "68000", 'chip = "512K"\nslow = "0"\n', "A2000.40.63", "a500"),
    "A500 1M": ("A500", "68000", 'chip = "512K"\nslow = "512K"\n', "A2000.40.63", "a500"),
    "A500 68010": ("A500", "68010", 'chip = "512K"\nslow = "512K"\n', "A2000.40.63", "a500"),
    "A500+ 1M": ("A500Plus", "68000", 'chip = "1M"\n', "A2000.40.63", "a500"),
    "A500+ 2M+4M": ("A500Plus", "68000", 'chip = "2M"\nfast = "4M"\n', "A2000.40.63", "a500"),
    "A600 1M": ("A600", "68000", 'chip = "1M"\n', "A2000.40.63", "a500"),
    "A600 2M+4M": ("A600", "68000", 'chip = "2M"\nfast = "4M"\n', "A2000.40.63", "a500"),
    "A500 68020": ("A500", "68020", 'chip = "512K"\nslow = "512K"\n', "A2000.40.63", "a2000"),
    "A500 030+8M": ("A500", "68030", 'chip = "1M"\nfast = "8M"\n', "A2000.40.63", "a2000"),
    "A1200 2M": ("A1200", "68EC020", 'chip = "2M"\n', "A1200.40.68", "a1200"),
    "A1200 030": ("A1200", "68030", 'chip = "2M"\nfast = "8M"\n', "A1200.40.68", "a1200"),
    "A1200 040": ("A1200", "68040", 'chip = "2M"\nfast = "4M"\n', "A1200.40.68", "a1200"),
    "A1200 060": ("A1200", "68060", 'chip = "2M"\nfast = "4M"\n', "A1200.40.68", "a1200"),
    "A4000 030": ("A4000", "68030", 'chip = "2M"\nmotherboard = "8M"\n', "A4000.40.68", "a4000"),
    "A4000 040": ("A4000", "68040", 'chip = "2M"\nmotherboard = "8M"\n', "A4000.40.68", "a4000"),
    "A4000 060": ("A4000", "68060", 'chip = "2M"\nmotherboard = "8M"\n', "A4000.40.68", "a4000"),
}


def start(name, ours, images, disk):
    prof, cpu, mem, rom, img = M[name]
    base = os.path.join(b.OUT, "machines", "%s-%s" % (name.replace(" ", "_").replace("+", "p"), "ok" if ours else "31"))
    os.makedirs(os.path.dirname(base), exist_ok=True)
    rom = os.path.join(images, "OpenKick-%s.rom" % img) if ours else os.path.join("roms", rom + ".rom")
    open(base + ".toml", "w", encoding="utf-8").write('[machine]\nprofile = "%s"\n\n[cpu]\nmodel = "%s"\n\n[memory]\n%s\n[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = true\n' % (prof, cpu, mem, disk.replace("\\", "/")))
    if os.path.exists(base + ".png"):
        os.remove(base + ".png")
    sec = os.environ.get("SECONDS_", "75")
    try:
        r = subprocess.run([b.EXE, "--config", base + ".toml", "--noaudio", "--serial", "off", "--warp-until", sec, "--screenshot-after", sec, base + ".png", os.path.abspath(rom)], capture_output=True, text=True, errors="replace", timeout=100)
        open(base + ".log", "w", encoding="utf-8").write(r.stdout + r.stderr)
    except subprocess.TimeoutExpired:
        open(base + ".log", "w").write("timed out")
    return base + ".png"


def main(images, disk, *names):
    names = names or list(M)
    with cf.ThreadPoolExecutor(int(os.environ.get("JOBS", "10"))) as ex:
        r = [(n, ex.submit(start, n, 0, images, disk), ex.submit(start, n, 1, images, disk)) for n in names]
        w, h, col = 330, 250, 8
        im = Image.new("RGB", (w * min(col, len(r)), (2 * h + 14) * ((len(r) + col - 1) // col)), (40, 40, 40))
        for i, (n, x, y) in enumerate(r):
            X, Y = i % col * w, i // col * (2 * h + 14)
            ImageDraw.Draw(im).text((X + 4, Y + 1), n, fill=(255, 255, 0))
            for k, p in enumerate((x.result(), y.result())):
                if os.path.exists(p):
                    im.paste(Image.open(p).convert("RGB").resize((w - 4, h - 2)), (X, Y + 14 + k * h))
                else:
                    print(n, "no picture:", os.path.basename(p))
    im.save(os.path.join(b.OUT, os.environ.get("PIC", "machines.png")))


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
