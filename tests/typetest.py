#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""typetest.py REFERENCE.rom ROM - keys typed into a CON: window in Copperline: plain, Shift, Ctrl, Alt, dead keys, cursor
keys, with the US keymap and after SetMap with the German one. The files they end up in must be the same with both ROMs.
Needs out/km31/d, 3.1's keymap file."""
import concurrent.futures as cf
import os
import sys

import boottest as b

AUTO = """FailAt 30
Echo "ready" >Test:ready.txt
Copy CON:0/20/600/120/us Test:us.txt
Test:setkm Test:d >Test:km.txt
Copy CON:0/20/600/120/de Test:de.txt
Echo "done" >Test:cmd.txt
"""


def keys(t):
    a = []

    def press(k, hold=()):
        nonlocal t
        for h in hold:
            a.extend(["--key-after", "%.2f" % t, h, "300"])
        a.extend(["--key-after", "%.2f" % (t + .1), k, "60"])
        t += .45

    def line():
        for k in ("0x20", "0x10", "0x15", "0x31", "0x01", "0x02", "0x0b", "0x1a", "0x29", "0x2a", "0x30", "0x0d"):
            press(k)
            press(k, ("0x60",))
        press("0x44")
        for k in ("0x20", "0x16", "0x18", "0x21", "0x04", "0x35"):
            press(k, ("0x64",))
            press(k, ("0x64", "0x60"))
        press("0x44")
        for d in ("0x23", "0x24", "0x25", "0x26", "0x27", "0x0c", "0x0d"):     # dead keys: US with Alt, German also plain
            for k in ("0x12", "0x20", "0x40"):
                press(d, ("0x64",))
                press(k)
        press("0x44")
        press("0x33")
        press("0x34")
        press("0x4f")                                                          # cursor left, backspace
        press("0x41")
        press("0x44")
        press("0x0d", ("0x63",))                                              # Ctrl-\\: end of file (US)
        press("0x0c", ("0x63",))
        return t

    line()
    t += 4
    line()
    return a, t


def one(rom):
    a, end = keys(START)
    t = b.boot(rom, "type-" + os.path.basename(rom)[:-4], AUTO, [os.path.join(b.OUT, "km31", "d"), os.path.join(b.OUT, "setkm")], int(end + 8), args=a, done=("cmd.txt", "done"))
    return [open(os.path.join(t, f), "rb").read() if os.path.exists(os.path.join(t, f)) else None for f in ("us.txt", "de.txt")]


START = 22
with cf.ThreadPoolExecutor(2) as ex:
    r = list(ex.map(one, sys.argv[1:3]))
bad = 0
for i, n in enumerate(("US", "German")):
    print(n, "keymap:", r[0][i])
    ok = r[0][i] and r[0][i] == r[1][i]
    bad += not ok
    print("  same" if ok else "  DIFFERENT: %s" % (r[1][i],))
sys.exit(bad)
