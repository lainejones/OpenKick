#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""toolwin.py [CASE...] - the windows of DiskRepair and DiskDefrag by mouse and keyboard in Copperline, on PFS3 and SFS volumes (fsvol.py make). Pictures: out/shots/tool-CASE-NAME.png, to be looked at.
HEIGHT=200, 256, 512: the screen (tests/pubscr.c), topaz 8. ROM=: another Kickstart."""
import concurrent.futures as cf
import os
import random
import sys

import boottest as b
import fsvol as v
import othertest

O = os.path.join(b.OUT, "shots")
H = int(os.environ.get("HEIGHT", "256"))


class Hand:
    def __init__(self, case, t):
        self.a, self.t, self.case, self.shots = [], t, case, []

    def click(self, x, y, wait=2):
        self.a += ["--mouse-to-after", str(self.t), str(x), str(y), "--click-after", str(self.t + 1), "left", "80"]
        self.t += 1 + wait

    def key(self, k, wait=2):
        self.a += ["--press-after", str(self.t), k]
        self.t += wait

    def shot(self, name, wait=1):
        f = os.path.join(O, "tool-%s-%d-%s.png" % (self.case, H, name))
        self.shots.append(f)
        self.a += ["--screenshot-after", str(self.t), f]
        self.t += wait


def hurt(vol, d, seed=7, n=2):
    d, r = bytearray(d), random.Random(seed)
    meta = [m for m in othertest.places(vol, bytes(d))[0] if m[2].startswith(("map", "hash", "reserved"))]
    for _ in range(n):
        othertest.damage(vol, d, r, meta, len(d) // 512)
    return bytes(d)


def case(name):
    prog, k = {"repair": ("DiskRepair", "p"), "repairs": ("DiskRepair", "s"), "defrag": ("DiskDefrag", "p"), "defrags": ("DiskDefrag", "s"), "stop": ("DiskDefrag", "p"),
               "size": ("DiskRepair", "p"), "look": ("DiskDefrag", "s"), "looks": ("DiskRepair", "s")}[name]
    vols = [x for x in v.VOLS if x[0] == k]
    data = {x: open(os.path.join(v.D, x + ".vol"), "rb").read() for x in vols}
    if prog == "DiskRepair":
        data[vols[2]] = hurt(vols[2], data[vols[2]])
    h = Hand(name, float(os.environ.get("BEGIN", "16")))
    CASES[name](h)
    s = "Run >NIL: Test:pubscr 640 %d\nC:Wait 2\nTest:%s >Test:o2\n" % (H, prog)
    [os.remove(x) for x in h.shots if os.path.exists(x)]
    get, after, _ = v.boot("win-" + name, vols, s, [os.path.join(b.OUT, x) for x in (prog, "pubscr")], data=data, args=h.a, seconds=h.t + 2)
    out = ["%s: %d of %d pictures; %s" % (name, sum(map(os.path.exists, h.shots)), len(h.shots), get("o2").strip())]
    for x in vols:
        faults, tree = v.judge(x).check(after[x])
        out.append("   %s: %s, faults %s, %d files in pieces" % (x, "unchanged" if after[x] == data[x] else "changed", faults[:3], sum(o.get("pieces", 0) > 1 for o in tree.values())))
    return "\n".join(out)


V = {0: 90, 1: 105, 2: 121}         # the lines of the drives in a picture (256 lines, twice as large)


def c_repair(h):
    h.click(200, V[2])
    h.key("c", 6)
    h.shot("checked")
    h.key("r", 3)
    h.shot("question")
    h.click(62, 240, 10)
    h.shot("repaired")
    h.key("u", 5)
    h.shot("undo-file")
    h.click(100, 92, 2)
    h.click(91, 372, 4)
    h.shot("undo-question")
    h.click(70, 122, 10)
    h.shot("undone")


def c_defrag(h):
    h.click(200, V[0])
    h.key("l", 8)
    h.shot("looked")
    h.key("d", 3)
    h.click(78, 236, 3)
    h.shot("working")
    h.t += 60
    h.shot("done")


def c_stop(h):
    h.click(200, V[1])
    h.key("d", 3)
    h.click(78, 236, 5)
    h.key("s", 6)
    h.shot("stopped")
    h.key("d", 3)
    h.click(78, 236, 5)
    h.click(25, 46, 4)                  # the window's close gadget while it works
    h.shot("close")


def c_size(h):                          # smaller by its corner, with a drive chosen and text in the list
    h.click(200, V[1])
    h.key("c", 8)
    h.a += ["--mouse-to-after", str(h.t), "690", "516", "--mouse-to-after", str(h.t + 2), "500", "400"]
    h.a[-8:-8] = []
    h.a += ["--click-after", str(h.t + 1), "left", "2000"]
    h.t += 5
    h.shot("smaller")


def c_look(h):
    h.shot("open")


CASES = {"size": c_size, "look": c_look, "looks": c_look, "repair": c_repair, "repairs": c_repair, "defrag": c_defrag, "defrags": c_defrag, "stop": c_stop}
if __name__ == "__main__":
    os.makedirs(O, exist_ok=True)
    with cf.ThreadPoolExecutor(3) as ex:
        for x in ex.map(case, sys.argv[1:] or ["repair", "repairs", "defrag", "defrags", "stop"]):
            print(x)
