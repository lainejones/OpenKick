#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""execmark.py IN.rom OUT.rom - marks in the first steps of exec 40.10, before any module runs (docs/softkick.md, "When it stops").

For an image SoftKick loads on a 68030: the log is at $17E800 there. At each place 6 bytes of whole instructions that use neither the
stack nor the PC move to a stub, which first writes a letter behind SoftKick's own "123". The instructions come from the image itself.
"""
import struct
import sys

LOG, SIZE, BASE = 0x17E800, 0x80000, 0xF80000
PLACES = ((0x174, "chips quiet, before the ROM sum and the vectors are looked at"), (0x1DC, "vectors ok"), (0xC40, "VBR set, before CACR"),
          (0xC84, "68030 found, caches next, then the FPU probe"), (0x242, "CPU known, before the search for the end of chip RAM"),
          (0x286, "chip RAM known"), (0x294, "its memory list made"), (0x306, "ExecBase filled"), (0x322, "before the search at $C00000"),
          (0x334, "after it"), (0x358, "modules listed, before the first one"))


def main():
    d = bytearray(open(sys.argv[1], "rb").read())
    assert len(d) == SIZE and struct.unpack_from(">HH", d, 12) == (40, 63), "only for 40.63 images"
    stubs = b""
    for i, (at, _) in enumerate(PLACES):
        code = bytes(d[at:at + 6])
        stubs += (struct.pack(">HHHIHII", 0x42E7, 0x13FC, 65 + i, LOG + 11 + i, 0x23FC, 4 + i, LOG + 4)     # move ccr,-(sp); the letter; how many
                  + b"\x44\xDF" + code + b"\x4E\x75")                                                       # move (sp)+,ccr; what was there; rts
    n = len(stubs) // len(PLACES)
    room = d.rfind(b"\xff" * (len(stubs) + 4), 0, SIZE - 64)
    assert room > 0, "no room"
    room = (room + 3) & ~1
    d[room:room + len(stubs)] = stubs
    for i, (at, what) in enumerate(PLACES):
        d[at:at + 6] = struct.pack(">HI", 0x4EB9, BASE + room + i * n)
        print(chr(65 + i), "$%06x" % (BASE + at), what)
    struct.pack_into(">I", d, SIZE - 24, 0)
    s = 0
    for v in struct.unpack(">%dI" % (SIZE // 4), d):
        s += v
        s = (s & 0xFFFFFFFF) + (s >> 32)
    struct.pack_into(">I", d, SIZE - 24, ~s & 0xFFFFFFFF)
    open(sys.argv[2], "wb").write(d)
    print("stubs at $%06x, %d bytes" % (BASE + room, len(stubs)))


main()
