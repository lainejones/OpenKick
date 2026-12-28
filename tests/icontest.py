#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""icontest.py [MODULE|orig] [show] - tests/iconcmp.c in Copperline (3.1 ROM): our icon.library against 3.1's. All output: out/boot/iconcmp[TAG]/test/out.txt.
Environment: SEED (other damaged icons), EXTRA (how many), LIMIT (seconds), TAG (to run several at once)"""
import os
import random
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

sys.stdout.reconfigure(encoding="utf-8", errors="replace")
mod = sys.argv[1] if len(sys.argv) > 1 else os.path.join(b.OUT, "icon.raw")
show = "show" if "show" in sys.argv[2:] else "trace 1 2" if "trace" in sys.argv[2:] else "x"
SRC = [b.rig.get("OK31"), b.rig.get("SYS32")]
EXTRA = int(os.environ.get("EXTRA", "150"))


def icons():
    """real icons (every size once), then damaged ones: cut short, other types and versions, changed fields"""
    out, seen = {}, set()
    for s in SRC:
        for d, _, fs in os.walk(s):
            for f in sorted(fs):
                if f.lower().endswith(".info") and f != ".info":
                    x = open(os.path.join(d, f), "rb").read()
                    if x[:2] == b"\xe3\x10" and hash(x) not in seen and len(x) < 20000 and len(out) < 110:
                        seen.add(hash(x))
                        out["r%03d" % len(out)] = x
    r = random.Random(int(os.environ.get("SEED", "5")))
    real = [x for x in out.values() if len(x) < 6000]
    n = 0
    for x in r.sample(real, 6):
        for cut in sorted({0, 1, 2, 4, 40, 77, 78, 79, 100, 133, 134, 135, 150, 153, 154, 160, len(x) // 2, len(x) - 7, len(x) - 6, len(x) - 5, len(x) - 1, len(x)}):
            out["c%03d" % n] = x[:max(0, cut)]
            n += 1
    # drawers and volumes with the data of 2.0 (6 bytes, last in the file) that stop in it or before it
    late = [x for x in real if struct.unpack_from(">I", x, 44)[0] & 255 == 1 and struct.unpack_from(">I", x, 66)[0]]
    for i, x in enumerate(late[:3]):
        for cut in range(1, 9):
            out["d%d%d" % (i, cut)] = x[:-cut]
    for i in range(EXTRA):
        x = bytearray(r.choice(real))
        k = i % 10
        if k == 0:
            x[0:2] = r.choice([b"\xe3\x11", b"\0\0", b"\x10\xe3"])
        elif k == 1:
            x[2:4] = struct.pack(">H", r.choice([0, 2, 3, 255, 65535]))
        elif k == 2:
            x[48] = r.randrange(0, 12)                          # do_Type
        elif k == 3:
            x[44:48] = struct.pack(">I", r.choice([0, 1, 2, 3, 0x101, 0xffffffff]))    # gg_UserData: which DrawerData
        elif k == 4:
            x[58:66] = bytes(r.randrange(256) for _ in range(8))  # position
        elif k == 5:
            p = r.choice([16, 17, 18, 19, 20, 21, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43])     # flags, activation, type, text, exclude, special, id
            x[p] = r.randrange(256)
        elif k == 6:
            x[74:78] = struct.pack(">I", r.randrange(1 << 32))    # stack
        elif k == 8:
            o = 78 + (56 if x[66:70] != bytes(4) else 0) + r.choice([4, 6, 8, 10])                  # the first image's width, height, depth, data
            x[o:o + 2] = bytes(2)
        elif k == 9:
            x[50:54], x[54:58], x[70:74] = bytes(4), bytes(3) + b"\1", r.choice([bytes(4), b"\1\2\3\4"])      # tool types with odd lengths
            o = 78 + (56 if x[66:70] != bytes(4) else 0)
            for q in (22, 26):
                if x[q:q + 4] != bytes(4):
                    w, h, dd = struct.unpack(">HHH", x[o + 4:o + 10])
                    o += 20 + (w + 15) // 16 * 2 * h * dd
            x[o:] = struct.pack(">I", r.choice([12, 13, 11])) + struct.pack(">I", r.choice([0, 1, 5])) + b"abcd\0" + struct.pack(">I", 3) + b"xy\0" + bytes(60)
        else:
            x += bytes(r.randrange(256) for _ in range(r.randrange(1, 90)))
        out["m%03d" % i] = bytes(x)
    for i, x in enumerate(real[:12]):                               # image data without an address, data and all (the TF4060's own disk icon), then without the data
        x = bytearray(x)
        o = 78 + (56 if x[66:70] != bytes(4) else 0)
        for q in (22, 26):
            if x[q:q + 4] != bytes(4):
                w, h, dd = struct.unpack(">HHH", x[o + 4:o + 10])
                n = (w + 15) // 16 * 2 * h * dd
                if q == 22 or i & 1:
                    x[o + 10:o + 14] = bytes(4)
                    if i >= 8:
                        del x[o + 20:o + 20 + n]
                        n = 0
                o += 20 + n
        out["z%03d" % i] = bytes(x)
    return out


def prep(test):
    d = os.path.join(test, "icons")
    __import__("shutil").rmtree(d, ignore_errors=True)
    os.makedirs(d)
    for n, x in icons().items():
        open(os.path.join(d, n + ".info"), "wb").write(x)


if __name__ == "__main__":
    work = os.path.join(b.OUT, "boot", "iconsrc" + os.environ.get("SEED", ""))
    os.makedirs(work, exist_ok=True)
    prep(work)
    lane = "iconcmp" + os.environ.get("TAG", "")
    files = [os.path.join(b.OUT, "iconcmp")] + ([] if mod == "orig" else [mod])
    # the icons go in through the system disk: boottest copies only files into Test:
    t = b.boot(os.path.join(b.OUT, "..", "roms", "A4000.40.68.rom"), lane,
               "Echo boot >>Test:boots.txt\nStack 40000\nFailAt 30\nAssign Icons: SYS:testicons\nTest:iconcmp >Test:out.txt %s %s\nEcho \"ended, rc $RC\" >>Test:out.txt\n"
               % ("orig" if mod == "orig" else "Test:" + os.path.basename(mod), show), files, 900,
               prepare=lambda s: __import__("shutil").copytree(os.path.join(work, "icons"), os.path.join(s, "testicons")), done=("out.txt", "ended"), limit=int(os.environ.get("LIMIT", "80")))
    p = os.path.join(t, "out.txt")
    x = open(p, encoding="latin1").read() if os.path.exists(p) else "(no output)"
    n = open(os.path.join(t, "boots.txt")).read().count("boot") if os.path.exists(os.path.join(t, "boots.txt")) else 0
    if n != 1:
        print("=== %d starts: THE MACHINE WENT DOWN" % n)
    keep = [l for l in x.split("\n") if l.startswith(("DIFF", "   A:", "   B:", "A: ", "B: ", "===", "ended", "cannot"))]
    print("\n".join(l[:240] for l in keep))
    sys.exit(0 if ", 0 differences" in x and "ended" in x else 1)
