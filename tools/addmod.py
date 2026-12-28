#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""addmod.py IN.rom OUT.rom MODULE [MODULE ...] - put modules (one hunk, as okrom.py --add takes them) into the free end of a finished 512 KB Kickstart, without moving anything in it, and put
the checksum right. For a 3.2.3 of your own with openkick.diskretry: docs/diskretry.md. The ROM is not ours: neither file goes into git."""
import struct
import sys

BASE, SUM = 0xF80000, 0x7FFE8


def module(name, at):
    d = open(name, "rb").read()
    u = lambda o: struct.unpack_from(">I", d, o)[0]
    if u(0) != 0x3F3 or u(4) or u(8) != 1:
        sys.exit(name + ": not a program with one hunk")
    o, code = 24, None
    while o < len(d):
        t = u(o) & 0x3FFFFFFF
        if t == 0x3E9:
            n = u(o + 4) * 4
            code = bytearray(d[o + 8:o + 8 + n])
            o += 8 + n
        elif t == 0x3EC:
            o += 4
            while u(o):
                for i in range(u(o)):
                    r = u(o + 8 + 4 * i)
                    struct.pack_into(">I", code, r, struct.unpack_from(">I", code, r)[0] + at)
                o += 8 + 4 * u(o)
            o += 4
        elif t == 0x3F2:
            break
        else:
            sys.exit("%s: hunk %x" % (name, t))
    return code


def main(a):
    rom = bytearray(open(a[0], "rb").read())
    if len(rom) != 0x80000:
        sys.exit("not a 512 KB ROM")
    free = SUM
    while rom[free - 1] == 0xFF:
        free -= 1
    at = (free + 0x100 + 15) & ~15
    for m in a[2:]:
        c = module(m, BASE + at)
        if at + len(c) > SUM:
            sys.exit("no room")
        rom[at:at + len(c)] = c
        print("%s at $%x, %d bytes" % (m, BASE + at, len(c)))
        at = (at + len(c) + 15) & ~15
    rom[SUM:SUM + 4] = bytes(4)
    s = 0
    for (v,) in struct.iter_unpack(">I", rom):
        s += v
        s = (s & 0xFFFFFFFF) + (s >> 32)
    struct.pack_into(">I", rom, SUM, 0xFFFFFFFF - s)
    open(a[1], "wb").write(rom)
    print("%s: checksum $%08x" % (a[1], 0xFFFFFFFF - s))


main(sys.argv[1:]) if len(sys.argv) > 3 else sys.exit(__doc__)
