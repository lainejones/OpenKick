#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Settings files (the FORM PREF of the NDK's prefs/*.h) with values that are easy to find again: prefsmake.py FOLDER"""
import os, struct, sys
P = struct.pack
def form(*chunks):
    body = b"PREF" + b"".join(i + P(">I", len(d)) + d + b"\0" * (len(d) & 1) for i, d in ((b"PRHD", bytes(6)),) + chunks)
    return b"FORM" + P(">I", len(body)) + body
def pointer(which, x, y, w=16, h=8, depth=2, size=0, ysize=0):
    planes = b"".join(P(">H", (0xff00 if p else 0xaaaa) >> (l & 3)) * (w // 16) for p in range(depth) for l in range(h))
    return b"PNTR", bytes(16) + P(">6H2h", which, size, w, h, depth, ysize, x, y) + bytes([0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99]) + planes
def icontrol(timeout, meta, flags, keys): return b"ICTL", bytes(16) + P(">HhI", timeout, meta, flags) + keys + bytes(2) + bytes(0)
def input_(ticks, dc, dl, sp, accel, keymap=b"usa"): return b"INPT", keymap.ljust(16, b"\0") + P(">H6Ih", ticks, *dc, *dl, *sp, accel)
def overscan(mode, view, text, std): return b"OSCN", P(">IIHHHHI2h2h4h", 0, 0xFEDCBA89, 0x81, 0x1c1, 0x2c, 0x12c, mode, *view, *text, *std)
def palette(pens4, pens8, colors): return b"PALT", bytes(16) + P(">32H", *(pens4 + [0xffff] * (32 - len(pens4)))) + P(">32H", *(pens8 + [0xffff] * (32 - len(pens8)))) + b"".join(P(">hHHH", i if i < len(colors) else -1, *(colors[i] if i < len(colors) else (0, 0, 0))) for i in range(32))
def screenmode(mode, w, h, d, ctl): return b"SCRM", bytes(16) + P(">IHHHH", mode, w, h, d, ctl)
def font(kind, name, size): return b"FONT", bytes(14) + P(">H4BIHBB", kind, 1, 0, 0, 0, 0, size, 0, 0) + name.ljust(128, b"\0")
FILES = {
    "pointer": form(pointer(0, -3, -2), pointer(1, -5, -6, h=12)), "pointer2": form(pointer(0, 0, 0, w=32, h=20)),
    "icontrol": form(icontrol(77, 2, 0x25, b"qwer")), "icontrol0": form(icontrol(50, 0, 0x24, b"nmvb")),
    "input": form(input_(2, (0, 700000), (0, 300000), (0, 30000), 1)), "input1": form(input_(1, (1, 0), (0, 500000), (0, 80000), 0)),
    "overscan": form(overscan(0x21000, (0x7d, 0x2b), (660, 270), (-4, -5, 670, 280))), "palette": form(palette([1, 2, 3, 1, 2, 3, 1, 0, 2, 1, 2, 1], [4, 5, 6, 1, 2, 3, 1, 0, 2, 1, 2, 1], [(0x9999, 0x8888, 0x7777), (0x1111, 0x2222, 0x3333), (0xeeee, 0xdddd, 0xcccc), (0x5555, 0x6666, 0xaaaa)])),
    "screenmode": form(screenmode(0x29000, 700, 300, 3, 1)), "screenmode0": form(screenmode(0x29000, 0xffff, 0xffff, 2, 0)),
    "font": form(font(1, b"topaz.font", 9)), "wbfont": form(font(2, b"topaz.font", 11)),
}
if __name__ == "__main__":
    os.makedirs(sys.argv[1], exist_ok=True)
    for n, d in FILES.items(): open(os.path.join(sys.argv[1], n), "wb").write(d)
