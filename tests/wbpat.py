#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""wbpat.py ROM [ROM...] - backdrop patterns: makes ENV:sys/wbpattern.prefs files (prefs/wbpattern.h) and, as a program, runs tests/wbspat.c with them"""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b


def ptrn(which, flags, depth, data):
    d = struct.pack(">4L2H2bH", 0, 0, 0, 0, which, flags, 0, depth, len(data)) + data
    return b"PTRN" + struct.pack(">L", len(d)) + d + b"\0" * (len(d) & 1)


def prefs(*chunks):
    d = b"PREF" + b"PRHD" + struct.pack(">L", 6) + bytes(6) + b"".join(chunks)
    return b"FORM" + struct.pack(">L", len(d)) + d


def lines(depth):                               # 16 x 16: each plane another picture
    return b"".join(struct.pack(">16H", *[(0x8000 >> y) | 0xff if p == 0 else (0xf0f0 if y & 4 else 0x0f0f) for y in range(16)]) for p in range(depth))


FILES = {"root": prefs(ptrn(0, 1, 2, lines(2)), ptrn(1, 1, 0, b""), ptrn(2, 1, 0, b"")), "draw": prefs(ptrn(0, 1, 0, b""), ptrn(1, 1, 2, lines(2)), ptrn(2, 1, 0, b"")),
         "both": prefs(ptrn(0, 1, 1, lines(1)), ptrn(1, 1, 3, lines(3)), ptrn(2, 1, 2, lines(2))), "pic": prefs(ptrn(0, 0, 0, b"Test:pic.iff"), ptrn(1, 1, 0, b""), ptrn(2, 1, 0, b"")), "none": prefs(ptrn(0, 1, 0, b""), ptrn(1, 1, 0, b""), ptrn(2, 1, 0, b""))}


def write(d):
    os.makedirs(d, exist_ok=True)
    for n, x in FILES.items():
        open(os.path.join(d, "p-" + n), "wb").write(x)
    return [os.path.join(d, "p-" + n) for n in FILES]


if __name__ == "__main__":
    f = write(os.path.join(b.OUT, "wbpat"))
    for i, rom in enumerate(sys.argv[1:]):
        t = b.boot(rom, "wbpat%d" % i, "FailAt 30\nStack 20000\nC:LoadWB\nC:Wait 5\nTest:wbspat >Test:o.txt Test:p-root Test:p-draw Test:p-both Test:p-pic Test:p-none\nEcho >>Test:o.txt done\n",
                   f + [os.path.join(b.OUT, "wbspat"), os.path.join(b.OUT, "wbpat", "pic.iff")], 60, done=("o.txt", "\ndone"), limit=80)
        p = os.path.join(t, "o.txt")
        print("==== " + rom); print(open(p, encoding="latin1").read() if os.path.exists(p) else "nothing")
