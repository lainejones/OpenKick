#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""toolicon.py [31|32] - the icons of the disk tools on Workbench 3.1 and 3.2.3 in Copperline, and the tools started by a double click. Pictures: out/shots/icon-*.png, to be looked at."""
import os
import sys

import boottest as b

S = os.path.join(b.OUT, "shots")
SRC = os.path.join(b.OUT, "..", "src")
TOOLS = {"DiskRepair": "diskrepair", "DiskDefrag": "diskdefrag", "DiskSetup": "disksetup"}


def main(v):
    b.DISK, rom = (b.rig.get("SYS32"), b.rig.get("ROM32")) if v == "32" else (b.DISK, b.rig.get("ROM31") if False else os.path.join(b.OUT, "..", "roms", "A4000.40.68.rom"))
    files = [os.path.join(b.OUT, t) for t in TOOLS if os.path.exists(os.path.join(b.OUT, t))] + [os.path.join(SRC, d, t + ".info") for t, d in TOOLS.items()]
    run = "Run >NIL: Execute Test:look\n"
    look = os.path.join(b.OUT, "look")
    open(look, "w", newline="\n").write("Wait 12\nInfo >Test:info\nEcho >Test:o ended\n")
    a, t = [], float(os.environ.get("BEGIN", "30"))
    for x in os.environ.get("CLICKS", "").split():          # x,y,times or a key
        if x[1:] == "":                 # a key
            a += ["--press-after", str(t), x]
            t += 6
            continue
        px, py, n = x.split(",")
        a += ["--mouse-to-after", str(t), px, py]
        for i in range(int(n)):
            a += ["--click-after", str(t + 1 + i * .25), "left", "80"]
        t += 6
    a += ["--screenshot-after", str(t), os.path.join(S, "icon-%s.png" % v)]
    b.boot(rom, "icon-" + v, run, files + [look], t + 2, args=("--jit", "--cpu-clock", "50", *a))
    print(v, os.path.exists(os.path.join(S, "icon-%s.png" % v)))


if __name__ == "__main__":
    for v in sys.argv[1:] or ("31", "32"):
        main(v)
