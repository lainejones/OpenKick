#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""iconwork.py ROM ... - work in Workbench by mouse and keyboard on each ROM (open RAM:, snapshot, copy, new drawer, information), at the same time.
Then: which vectors of icon.library it called, and whether the icon files it left are the same as with the first ROM. Screens: out/boot/iconwork-*.png"""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b


def chord(t, key):
    return ["--key-after", str(t), "rami", "500", "--press-after", str(t + 0.2), key]


def run(rom):
    n = os.path.splitext(os.path.basename(rom))[0]
    s = os.path.join(b.OUT, "iconwork.s")
    open(s, "w", newline="\n").write("FailAt 30\nC:Wait 62\nTest:iconlog show >Test:log.txt\nC:MakeDir Test:ram\nC:Copy RAM: Test:ram ALL QUIET\nEcho end >>Test:log.txt\n")
    first = ("FailAt 30\nC:Copy SYS:Utilities.info RAM:Tools.info\nC:MakeDir RAM:Tools\nC:Copy SYS:Utilities/Clock#? RAM:\nC:Copy SYS:Prefs.info RAM:\nC:MakeDir RAM:Prefs\n"
             "C:Copy SYS:S/Startup-Sequence RAM:Plain\nC:Copy SYS:C/List RAM:Prefs/\nC:Run >NIL: <NIL: Test:iconlog\nC:Wait 1\nC:Run >NIL: <NIL: C:Execute Test:iconwork.s\n")
    a = ["--mouse-to-after", "32", "60", "88", "--click-after", "33", "left", "80", "--click-after", "33.3", "left", "80"]     # RAM: opens
    a += chord(37, "a") + chord(39, "s") + chord(42, "c")          # select contents, snapshot, copy
    a += chord(48, "a") + chord(50, "i")                         # select all, information (one window for each)
    shot = os.environ.get("AT", "80")
    t = b.boot(rom, "iconwork-" + n, first, [os.path.join(b.OUT, "iconlog"), s], float(shot), args=tuple(a))
    files = {}
    for d, _, fs in os.walk(os.path.join(t, "ram")):
        for f in fs:
            if f.endswith(".uaem"):                                    # the emulator's note: protection, then the date
                files[os.path.relpath(os.path.join(d, f), os.path.join(t, "ram"))] = open(os.path.join(d, f), "rb").read()[:8]
                continue
            p = os.path.join(d, f)
            files[os.path.relpath(p, os.path.join(t, "ram"))] = open(p, "rb").read()
    p = os.path.join(t, "log.txt")
    return n, open(p, encoding="latin1").readline().strip() if os.path.exists(p) else "no log", files


def bare(x):
    """an icon file without the pointers of the program that wrote it"""
    if x[:2] != b"\xe3\x10":
        return x
    x = bytearray(x)
    o = 78
    if x[66:70] != bytes(4):
        x[o + 18:o + 38] = bytes(20)
        o += 56
    for p in (22, 26):
        if x[p:p + 4] != bytes(4):
            w, h, d = (int.from_bytes(x[o + i:o + i + 2], "big") for i in (4, 6, 8))
            x[o + 10:o + 14] = x[o + 16:o + 20] = bytes(4)
            o += 20 + (w + 15) // 16 * 2 * h * d
    for p in (4, 22, 26, 30, 50, 54, 66, 70):
        x[p:p + 4] = b"ptr." if any(x[p:p + 4]) else bytes(4)
    return bytes(x)


if __name__ == "__main__":
    with cf.ThreadPoolExecutor(3) as ex:
        res = list(ex.map(run, sys.argv[1:]))
    base = res[0][2]
    for n, log, f in res:
        print("%s: %s" % (n, " ".join(w for w in log.replace(": ", ":").split() if not w.endswith(":0"))))
        print("   %d files: %s" % (len(f), " ".join("%s(%d)" % (k, len(v)) for k, v in sorted(f.items()))))
        for k in sorted(set(base) | set(f)):
            if bare(base.get(k, b"")) != bare(f.get(k, b"")) or (k in base) != (k in f):
                print("   DIFFERENT", k, len(base.get(k, b"")), len(f.get(k, b"")))
