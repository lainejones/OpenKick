#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""iconcolw.py ROM ICONDRAWER - colour icons in 3.1's Workbench by mouse and keyboard: select all, snapshot, copy; then the information window of one icon,
its Save. Afterwards every icon file must still have its colours. Pictures: out/boot/iconcolw-*.png"""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import boottest as b
import iconcol
import iconref
from iconwork import chord

OPEN = ["--mouse-to-after", "36", "60", "50", "--click-after", "37", "left", "80", "--click-after", "37.3", "left", "80"]


def run(what, rom, src, icons):
    base = iconcol.prepare(icons, 8)

    def prep(s):
        base(s)
        for i in icons:
            open(os.path.join(s, "Icons", os.path.basename(i)[:-5]), "w").write("x\n")
        open(os.path.join(s, "later"), "w", newline="\n").write("FailAt 30\nC:Wait %d\nC:MakeDir Test:ram\nC:Copy RAM: Test:ram ALL QUIET\nC:Avail >Test:end\n" % (72 if what == "copy" else 50))
    # the icons take a few seconds to load
    a = OPEN + (chord(50, "a") + chord(53, "s") + chord(60, "c") if what == "copy" else chord(43, "a") + chord(45, "s") + chord(49, "i"))
    if what == "info":                                                  # Save in the window in front; the others stay open
        a += ["--mouse-to-after", "58", "56", "218", "--click-after", "59", "left", "80", "--mouse-to-after", "61", "60", "500"]
    t = b.boot(rom, "iconcolw-" + what, "FailAt 30\nC:Copy SYS:Icons/#? RAM:\nC:Run >NIL: <NIL: C:Execute SYS:later\n", [], 105 if what == "copy" else 80, prepare=prep, args=a)
    out = []
    want = {os.path.basename(i): iconref.decode(open(i, "rb").read()) for i in icons}
    d = os.path.join(t, "ram")
    n = 0
    for f in sorted(os.listdir(d)) if os.path.isdir(d) else []:
        if f.endswith(".info") and f != "Disk.info":
            x = open(os.path.join(d, f), "rb").read()
            o = f[8:] if f.lower().startswith("copy_of_") else f
            pos = x[58:66].hex() if x[:2] == b"\xe3\x10" else x[x.find(b"\x80\x00\x10\x01") + 4:][:4].hex()
            same = o in want and iconref.decode(x) == want[o]
            n += 1
            if not same or (f == o and pos.startswith("80000000")):
                out.append("WRONG %s: colours %s, position %s" % (f, "kept" if same else "LOST", pos))
    return what, n, out


if __name__ == "__main__":
    rom, src = sys.argv[1:3]
    icons = [os.path.join(src, f) for f in sorted(os.listdir(src)) if f.endswith(".info")]
    bad = 0
    with cf.ThreadPoolExecutor(2) as ex:
        for r in ex.map(lambda q: run(*q), [("copy", rom, src, icons), ("info", rom, src, [i for i in icons if os.path.basename(i)[:-5] in ("ARGB0", "GLOW3", "NEWI0", "PNG3")])]):
            print(r[0], r[1], "icon files", "all right" if not r[2] else "")
            print("\n".join(r[2]))
            bad += len(r[2]) + (r[0] == "copy" and r[1] != 2 * len(icons))
    sys.exit(bad != 0)
