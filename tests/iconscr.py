#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""iconscr.py ROM ICONDRAWER [DEPTH] - do colour icons keep their colours when the Workbench screen is closed and opened again? The new screen's colour map
often lies where the old one's was, and has other pens. Pictures: out/boot/iconscr-before.png and -after.png; the icons in the window must look the same"""
import concurrent.futures as cf
import os
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
import iconcol

OPEN = ("--mouse-to-after", "36", "60", "50", "--click-after", "37", "left", "80", "--click-after", "37.3", "left", "80")


def run(what, rom, icons, depth):
    base = iconcol.prepare(icons, depth)

    def prep(s):
        base(s)
        for i in icons:
            open(os.path.join(s, "Icons", os.path.basename(i)[:-5]), "w").write("x\n")
        open(os.path.join(s, "later"), "w", newline="\n").write("FailAt 30\nC:Wait 50\n" + ("Test:wbcycle %s >Test:cycle.txt\n" % os.environ.get("CYCLES", "3") if what == "after" else ""))
    b.boot(rom, "iconscr-" + what, "FailAt 30\nC:Copy SYS:Icons/#? RAM:\nC:Run >NIL: <NIL: C:Execute SYS:later\n", [os.path.join(b.OUT, "wbcycle")], int(os.environ.get("AT", "100")), prepare=prep, args=OPEN)
    return Image.open(os.path.join(b.OUT, "boot", "iconscr-%s.png" % what)).convert("RGB")


if __name__ == "__main__":
    rom, src = sys.argv[1:3]
    depth = int(sys.argv[3]) if len(sys.argv) > 3 else 8
    icons = [os.path.join(src, f) for f in sorted(os.listdir(src)) if f.lower().endswith(".info")]
    with cf.ThreadPoolExecutor(2) as ex:
        p, q = ex.map(lambda w: run(w, rom, icons, depth), ("before", "after"))
    w, h = p.size
    top = h // 12                       # not the title line with the free memory
    far = sum(1 for x, y in zip(p.crop((0, top, w, h)).get_flattened_data(), q.crop((0, top, w, h)).get_flattened_data()) if sum(abs(i - j) for i, j in zip(x, y)) > 60)
    print("%d of %d pixels differ" % (far, w * (h - top)))
    sys.exit(far > w * h // 200)
