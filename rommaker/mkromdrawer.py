#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""mkromdrawer.py DRAWER [tool] - the drawer to copy to an Amiga: RomMaker and RomTool with their icons, OpenKick's modules (from out/), our
recipes, and an empty drawer 'roms' for a 3.1 ROM, which is not needed. Nothing of a ROM is in it. With 'tool': only RomTool, which needs nothing else."""
import os
import shutil
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rommaker as rm
from rompicture import H, W, picture


def icon():
    p = picture()
    planes = b"".join(struct.pack(">H", sum((p[y][x + i] >> b & 1) << 15 - i for i in range(16))) for b in (0, 1) for y in range(H) for x in range(0, W, 16))
    free = 0x80000000
    return (struct.pack(">HHIhhhhHHHIIIiIHI", 0xE310, 1, 0, 0, 0, W, H + 1, 4, 3, 1, 1, 0, 0, 0, 0, 0, 0)
            + struct.pack(">BBIIIIIIi", 3, 0, 0, 0, free, free, 0, 0, 16384)
            + struct.pack(">hhhhhIBBI", 0, 0, W, H, 2, 1, 3, 0, 0) + planes)


def program(name, dest):
    shutil.copy(os.path.join(HERE, "out", name), dest)
    with open(os.path.join(dest, name + ".info"), "wb") as f:
        f.write(icon())


def main(dest, only=None):
    os.makedirs(dest, exist_ok=True)
    program("RomTool", dest)
    if only:
        print("%s: copy this drawer to the Amiga" % dest)
        return
    parts = os.path.join(rm.ROOT, "out")
    os.makedirs(os.path.join(dest, "modules"), exist_ok=True)
    os.makedirs(os.path.join(dest, "recipes"), exist_ok=True)
    os.makedirs(os.path.join(dest, "roms"), exist_ok=True)
    program("RomMaker", dest)
    for f in sorted({x[0] for t in (rm.OURS, rm.NEW) for l in t.values() for x in l} | {"packed.stub"}):
        if os.path.exists(os.path.join(parts, f)):
            shutil.copy(os.path.join(parts, f), os.path.join(dest, "modules"))
        else:
            print("not built, left out: " + f)
    r = os.path.join(HERE, "recipes")
    for f in os.listdir(r):
        x = open(os.path.join(r, f), encoding="utf-8").read().replace("../../out", "../modules").replace("../../", "../")           # roms/ lies next to recipes/ there
        with open(os.path.join(dest, "recipes", f), "w", encoding="utf-8", newline="\n") as g:
            g.write(x)
    print("%s: copy this drawer to the Amiga" % dest)


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3) or sys.argv[2:] not in ([], ["tool"]):
        sys.exit(__doc__)
    main(*sys.argv[1:])
