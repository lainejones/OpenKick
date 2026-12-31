#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""setupwide.py [PROGRAM ...] - DiskSetup's list of drives with long lines: a table with the markers [LAST DISK] and [LAST LUN] that says 74.4 GB (the window must grow, the
whole line is there) and 1234.5 TB (wider than the screen: cut before the scroller), at 256 and 512 lines with topaz 8 (tests/pubscr.c).
Pictures: out/shots/wide-DRAWER-HEIGHT-MB.png, to be looked at. Needs out/setup/five.img (setupcase.py makes it)."""
import os
import shutil
import struct
import sys

import boottest as b
import fstest as f
import setupcase
import setuptest as s

O = os.path.join(b.OUT, "shots")


def marked(img, mb):
    """both flags and the size in the table, and its checksum made right again"""
    with open(img, "r+b") as d:
        for n in range(16):
            d.seek(n * 512)
            x = bytearray(d.read(512))
            if x[:4] == b"RDSK":
                break
        else:
            sys.exit("no partition table")
        struct.pack_into(">L", x, 20, struct.unpack_from(">L", x, 20)[0] | 3)
        cyl, sec, heads = struct.unpack_from(">3L", x, 64)
        struct.pack_into(">L", x, 64, (mb << 11) // (sec * heads))
        size = struct.unpack_from(">L", x, 4)[0]
        struct.pack_into(">L", x, 8, 0)
        struct.pack_into(">L", x, 8, -sum(struct.unpack_from(">%dL" % size, x)) & 0xffffffff)
        d.seek(n * 512)
        d.write(x)


def run(prog, h, mb, start=40.0):
    tag = "wide-%s-%d-%d" % (os.path.basename(os.path.dirname(prog)), h, mb)
    img = os.path.join(s.D, tag + ".img")
    shutil.copy(setupcase.make_five(), img)
    marked(img, mb)
    png = os.path.join(O, tag + ".png")
    a = []
    for t, line in ((start, 88), (start + 2, 353)):         # scsi.device, Select: as in setupwin.py
        y = int(14 + ((line - 14) / 2 + (h - 200) / 2) * (1 if h > 256 else 2))
        a += ["--mouse-to-after", str(t), "200", str(y), "--click-after", str(t + 1), "left", "80"]
    a += ["--screenshot-after", str(start + 9), png]
    mach = dict(s.A4000)
    mach["machine"] = mach["machine"] + [("[memory]", '[ide]\nmaster = "%s"\n\n[memory]' % img.replace("\\", "/"))]
    script = "FailAt 30\nStack 8000\nRun >NIL: Test:pubscr 640 %d\nC:Wait 2\nTest:DiskSetup >Test:o\n" % h
    b.boot(s.R31, tag, script, [prog, os.path.join(b.OUT, "pubscr")], start + 11, prepare=f.plain, args=("--jit", "--cpu-clock", "100", *a), **mach)
    os.remove(img)
    print(png if os.path.exists(png) else tag + ": no picture  FAIL")


if __name__ == "__main__":
    os.makedirs(O, exist_ok=True)
    for p in sys.argv[1:] or [os.path.join(b.OUT, "DiskSetup")]:
        for h in (256, 512):
            for mb in (76286, 1294467072):
                run(os.path.abspath(p), h, mb)
