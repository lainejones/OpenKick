#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""iffreal.py [ROM] - 3.1 in Copperline twice, once with its own iffparse.library in LIBS: and once with ours: tests/iffreal.c (files, clipboard), 3.1's Prefs
programs loading and saving settings, MultiView with the clipboard (PIC=1: with an IFF picture). Compares output, the settings files they leave and the screens (out/boot/iffreal-*.png)."""
import os
import shutil
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b


def ck(i, d):
    return i + struct.pack(">I", len(d)) + d + bytes(len(d) & 1)


def form(t, *c):
    x = t + b"".join(c)
    return ck(b"FORM", x)


def pref(*c):
    return form(b"PREF", ck(b"PRHD", bytes(6)), *c)


def text(s, n):
    return s.encode().ljust(n, b"\0")


TV = lambda s, m: struct.pack(">II", s, m)
# as in prefs/*.h
inpt = text("usa", 16) + struct.pack(">H", 2) + TV(0, 700000) + TV(0, 300000) + TV(0, 60000) + struct.pack(">h", 1)
ictl = bytes(16) + struct.pack(">HhIBBBB", 50, 0, 3, ord("n"), ord("m"), ord("v"), ord("b"))
font = lambda k: bytes(14) + struct.pack(">HBBBx", k, 1, 0, 0) + struct.pack(">IHBB", 0, 8 if k else 9, 0, 1) + text("topaz.font", 128)
sond = bytes(16) + struct.pack(">HHHHHH", 1, 0, 0, 40, 500, 6) + bytes(256)
serl = bytes(12) + struct.pack(">IIIIBBBBB", 0, 19200, 4096, 4096, 1, 1, 0, 8, 1) + bytes(3)
PREFS = {
    "Input": pref(ck(b"ANNO", b"odd"), ck(b"INPT", inpt)),
    "IControl": pref(ck(b"ICTL", ictl)),
    "Sound": pref(ck(b"SOND", sond)),
    "Serial": pref(ck(b"SERL", serl)),
    "Font": pref(*[ck(b"FONT", font(k)) for k in range(3)]),
}


def picture():
    w, h, d = 320, 160, 4
    cm = b"".join(bytes([(i * 17) & 0xF0, (i * 40) & 0xF0, 0xF0 - i * 15]) for i in range(16))
    body = bytearray()
    for y in range(h):
        px = [((x // 20) + (y // 16)) & 15 if (x - 160) ** 2 + (y - 80) ** 2 > 3600 else (x * y // 300) & 15 for x in range(w)]
        for p in range(d):
            for x in range(0, w, 8):
                body.append(sum(((px[x + i] >> p) & 1) << (7 - i) for i in range(8)))
    hd = struct.pack(">HHhhBBBBHBBhh", w, h, 0, 0, d, 0, 0, 0, 0, 10, 11, w, h)
    return form(b"ILBM", ck(b"BMHD", hd), ck(b"ANNO", b"an odd one!"), ck(b"CMAP", cm), ck(b"CAMG", bytes(4)), ck(b"BODY", bytes(body)))


def run(kind, rom):
    src = os.path.join(b.OUT, "iffsrc")
    os.makedirs(src, exist_ok=True)
    files = [os.path.join(b.OUT, "iffreal")]
    for n, x in list(PREFS.items()) + [("pic", picture())]:
        p = os.path.join(src, n + ".iff")
        open(p, "wb").write(x)
        files.append(p)
    s = "Echo boot >>Test:boots.txt\nStack 40000\nFailAt 30\nTest:iffreal LIBS:iffparse.library Test:time.txt >Test:out.txt\nTest:iffreal LIBS:iffparse.library Test:time.txt >Test:out2.txt\n"
    for n in PREFS:
        s += 'SYS:Prefs/%s FROM Test:%s.iff SAVE >>Test:prefs.txt\nEcho "%s rc $RC" >>Test:prefs.txt\n' % (n, n, n)
    s += "Wait 2\nMakeDir Test:env\nCopy ENV:Sys Test:env ALL QUIET\nMakeDir Test:envarc\nCopy ENVARC:Sys Test:envarc ALL QUIET\nVersion LIBS:iffparse.library >>Test:ver.txt\n"
    s += "Echo ended >>Test:prefs.txt\nRun >NIL: <NIL: C:Execute Test:view.s\n"
    p = os.path.join(src, "view.s")                 # when Workbench is there
    open(p, "w", newline="\n").write("FailAt 30\nC:Wait 12\nIF EXISTS C:AddDataTypes\nC:AddDataTypes REFRESH QUIET\nENDIF\nC:Run >NIL: <NIL: SYS:Utilities/MultiView Test:pic.iff\nC:Wait 8\n"                                      + ("" if os.environ.get("PIC") else "C:Run >NIL: <NIL: SYS:Utilities/MultiView CLIPBOARD\n"))
    files.append(p)
    fn = lambda sysd: shutil.copyfile(os.path.join(b.OUT, "iffparse.library"), os.path.join(sysd, "Libs", "iffparse.library")) if kind == "ours" else None
    t = b.boot(rom, "iffreal-" + kind, s, files, int(os.environ.get("AT", "110")), prepare=fn)
    r = {}
    for f in ("boots.txt", "out.txt", "out2.txt", "prefs.txt", "ver.txt", "time.txt"):
        p = os.path.join(t, f)
        r[f] = open(p, "rb").read() if os.path.exists(p) else b"(missing)"
    for d in ("env", "envarc"):
        for q, _, fs in os.walk(os.path.join(t, d)):
            for f in fs:
                if not f.endswith(".uaem"):
                    r[os.path.relpath(os.path.join(q, f), t)] = open(os.path.join(q, f), "rb").read()
    return r


if __name__ == "__main__":
    if sys.platform == "win32":
        import ctypes
        ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)      # idle: the emulator gets the same
    rom = sys.argv[1] if len(sys.argv) > 1 else os.path.join(b.OUT, "..", "roms", "A4000.40.68.rom")
    A, B = run("orig", rom), run("ours", rom)
    print(B["out.txt"].decode("latin1"))
    print(A["time.txt"].decode(), B["time.txt"].decode())
    print(A["ver.txt"], B["ver.txt"], A["prefs.txt"].decode("latin1").split("\n"))
    bad = 0
    for k in sorted(set(A) | set(B)):
        same = A.get(k) == B.get(k)
        if k in ("ver.txt", "time.txt"):
            continue
        bad += not same
        print("%-28s %6d bytes  %s" % (k, len(A.get(k, b"")), "same" if same else "DIFFERENT"))
        if not same and k.endswith(".txt"):
            p, q = A[k].decode("latin1").split("\n"), B[k].decode("latin1").split("\n")
            for x, y in zip(p, q):
                if x != y:
                    print("   3.1:  %s\n   ours: %s" % (x[:300], y[:300]))
    print("%d differences" % bad)
