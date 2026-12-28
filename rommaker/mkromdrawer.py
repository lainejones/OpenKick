#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""mkromdrawer.py DRAWER - the drawer to copy to an Amiga: RomMaker with its icon, OpenKick's modules (from out/), our
recipes, and an empty drawer 'roms' for a 3.1 ROM, which is not needed. Nothing of a ROM is in it."""
import os
import shutil
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rommaker as rm

W, H = 48, 26


def picture():
    """an EPROM: legs, body, window"""
    p = [[0] * W for _ in range(H)]

    def box(x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            p[y][x0:x1 + 1] = [c] * (x1 - x0 + 1)
    for x in range(6, 42, 5):
        box(x, 1, x + 1, 24, 2)
        box(x + 2, 1, x + 2, 24, 1)
    box(2, 5, 45, 20, 1)
    box(3, 6, 44, 6, 2)
    box(3, 6, 3, 19, 2)
    for y in range(8, 18):                                      # the round window
        for x in range(16, 33):
            r = ((x - 24) / 8) ** 2 + ((y - 12.5) / 4.6) ** 2
            if r <= 1:
                p[y][x] = 3 if r < .6 else 2
    box(4, 11, 6, 14, 0)
    return p


def icon():
    p = picture()
    planes = b"".join(struct.pack(">H", sum((p[y][x + i] >> b & 1) << 15 - i for i in range(16))) for b in (0, 1) for y in range(H) for x in range(0, W, 16))
    free = 0x80000000
    return (struct.pack(">HHIhhhhHHHIIIiIHI", 0xE310, 1, 0, 0, 0, W, H + 1, 4, 3, 1, 1, 0, 0, 0, 0, 0, 0)
            + struct.pack(">BBIIIIIIi", 3, 0, 0, 0, free, free, 0, 0, 16384)
            + struct.pack(">hhhhhIBBI", 0, 0, W, H, 2, 1, 3, 0, 0) + planes)


def main(dest):
    parts = os.path.join(rm.ROOT, "out")
    os.makedirs(os.path.join(dest, "modules"), exist_ok=True)
    os.makedirs(os.path.join(dest, "recipes"), exist_ok=True)
    os.makedirs(os.path.join(dest, "roms"), exist_ok=True)
    shutil.copy(os.path.join(HERE, "out", "RomMaker"), dest)
    with open(os.path.join(dest, "RomMaker.info"), "wb") as f:
        f.write(icon())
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
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(*sys.argv[1:])
