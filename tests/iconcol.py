#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""iconcol.py ROM ICONDRAWER [DEPTH] - 3.1's Workbench with OpenKick's icon.library and okicon.library on a screen of 2^DEPTH colours (8), showing the
icons of a drawer. Picture: out/boot/iconcol[TAG].png"""
import os
import shutil
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b


def screenmode(depth, mode=0x29004):
    body = b"PRHD" + struct.pack(">I", 6) + bytes(6) + b"SCRM" + struct.pack(">I", 28) + bytes(16) + struct.pack(">IHHHH", mode, 0xFFFF, 0xFFFF, depth, 1)
    return b"FORM" + struct.pack(">I", len(body) + 4) + b"PREF" + body


def anywhere(x):
    """the icon without its position, so that Workbench finds a place"""
    free = struct.pack(">I", 0x80000000)
    if x[:2] == b"\xe3\x10":
        return x[:58] + free * 2 + x[66:]
    for a in (0x80001001, 0x80001002):
        i = x.find(struct.pack(">I", a))
        if i > 0:
            x = x[:i + 4] + free + x[i + 8:]
    return x


def window(x):
    """a disk's icon with a big window, the icon at the left"""
    return x[:58] + struct.pack(">II", 10, 10) + x[66:78] + struct.pack(">HHHH", 100, 30, 520, 440) + x[86:126] + bytes(8) + x[134:]


def prepare(icons, depth, go=None):
    def f(s):
        if not os.environ.get("ROMONLY"):           # ROMONLY=1: okicon.library in the ROM
            shutil.copy(os.path.join(b.OUT, "okicon.library"), os.path.join(s, "Libs"))
        e = os.path.join(s, "Prefs", "Env-Archive", "Sys")
        os.makedirs(e, exist_ok=True)
        open(os.path.join(e, "screenmode.prefs"), "wb").write(screenmode(depth))
        d = os.path.join(s, "Icons")
        os.makedirs(d)
        for i in icons:
            open(os.path.join(d, os.path.basename(i)), "wb").write(open(i, "rb").read() if go else anywhere(open(i, "rb").read()))
        if go:
            open(os.path.join(s, "go"), "w", newline="\n").write(go)
            return
        open(os.path.join(d, "Disk.info"), "wb").write(window(open(os.path.join(s, "Disk.info"), "rb").read()))
    return f


if __name__ == "__main__":
    rom, src = sys.argv[1:3]
    depth = int(sys.argv[3]) if len(sys.argv) > 3 else 8
    icons = [os.path.join(src, f) for f in sorted(os.listdir(src)) if f.lower().endswith(".info")]
    b.boot(rom, "iconcol" + os.environ.get("TAG", ""), "FailAt 30\nC:Copy SYS:Icons/#?.info RAM:\n", [], float(os.environ.get("AT", "60")), prepare=prepare(icons, depth),
           args=("--mouse-to-after", "36", "60", "50", "--click-after", "37", "left", "80", "--click-after", "37.3", "left", "80"))
