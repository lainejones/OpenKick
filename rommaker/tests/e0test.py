#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""e0test.py ROM - does a 1 MB image work, and does exec look at its first half ($E00000)? Two A1200s in Copperline, about 20 s.

The ROM (512 KB, A1200) becomes two 1 MB files as the ROM maker writes them: with the image again in front, and with a ROM of nothing but one ROMTag in
front. Copperline takes no 1 MB file, so each half is put where its address line A19 has it: the second at $F80000, the first at $E00000."""
import concurrent.futures as cf
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, ".."), os.path.join(HERE, "..", "..", "tests")]
import rommaker as rm
import boottest
import okrom

OUT = os.path.join(HERE, "..", "out", "e0")
SIZE = rm.SIZE
image = open(sys.argv[1], "rb").read()
os.makedirs(OUT, exist_ok=True)

probe, at = bytearray(b"\xff" * SIZE), 0xE00000
struct.pack_into(">HHI", probe, 0, 0x1111, 0x4EF9, at + 8)
struct.pack_into(">H", probe, 8, 0x4E75)
struct.pack_into(">HIIBBBbIII", probe, 0x100, 0x4AFC, at + 0x100, at + 0x200, 1, 40, 0, -60, at + 0x140, at + 0x160, at + 0x180)
probe[0x140:0x14C], probe[0x160:0x174], probe[0x180:0x184] = b"e0probe.mod\0", b"e0probe 40.1 (test)\0", b"\x70\0\x4e\x75"
okrom.footer(probe)
open(os.path.join(OUT, "probe.rom"), "wb").write(probe)


def run(how):
    s = rm.spec({"format": "emulator", "size": 1024, "low": how, "low file": os.path.join(OUT, "probe.rom")})
    big = rm.produce(s, image)[0][1]
    paths = [os.path.join(OUT, how + x) for x in ("-e0.rom", "-f8.rom")]
    for p, d in zip(paths, (big[:SIZE], big[SIZE:])):
        open(p, "wb").write(d)
    test = boottest.boot(paths[1], "e0-" + how, boottest.AUTORUN, [os.path.join(boottest.OUT, "resdump")], cpu="68EC020", fpu=False,
                         machine=[('profile = "A4000"', 'profile = "A1200"'), ('motherboard = "8M"\n', ""),
                                  ("[machine]", 'extended_rom = "%s"\n\n[machine]' % os.path.abspath(paths[0]).replace("\\", "/"))])
    log = open(os.path.join(test, "..", "emulator.log")).read()
    read = lambda f: open(os.path.join(test, f), encoding="latin1").read() if os.path.exists(os.path.join(test, f)) else ""
    return how, "0xE00000" in log, "finished" in read("cmd.txt"), len(boottest.residents(read("res.txt"))), "e0probe" in read("res.txt")


bad = 0
for how, mapped, up, n, found in cf.ThreadPoolExecutor(2).map(run, ("copy", "file")):
    ok = mapped and up and not found
    bad += not ok
    print("%s  in front: %-5s mapped %s, started %s, %d residents, the ROMTag at $E00000 %s"
          % ("ok   " if ok else "WRONG", how, mapped, up, n, "was started" if found else "was not found" if how == "file" else "-"))
sys.exit(bool(bad))
