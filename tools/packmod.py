#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""packmod.py DRIVER OUT [LOADER] - a ROM module out of a driver that must run in RAM.

DRIVER is an ordinary Amiga executable (up to 8 hunks, data and BSS allowed) with a
ROMTag in its first hunk. The module holds that ROMTag's name, id, version, type and
priority, a small loader, and the driver packed. At boot the loader unpacks the driver
into RAM and calls its rt_Init with no segment list. OUT goes into a ROM with
okrom.py build --swap.

Loader and packer are IDESCSI's (rom/loader.S, tools/pack.py), looked for in
../IDESCSI or where the environment variable IDESCSI says.
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
IDESCSI = os.environ.get("IDESCSI") or os.path.join(HERE, "..", "..", "IDESCSI")
sys.path[:0] = [HERE, os.path.join(IDESCSI, "tools")]
import okrom
from pack import pack, unpack

RT = ">HIIBBBbIII"


def first_hunk(d):
    """data and relocations (offset -> hunk) of hunk 0"""
    be = okrom.be32
    if be(d, 0) != 0x3F3 or be(d, 4):
        okrom.die("the driver is not an Amiga executable")
    n = be(d, 8)
    if n > 8:
        okrom.die("the driver has %d hunks, the loader takes 8" % n)
    p, data, rel = 20 + 4 * n, None, {}
    while True:
        t = be(d, p) & 0x3FFFFFFF
        p += 4
        if t in (0x3E9, 0x3EA):
            k = be(d, p) * 4
            data = d[p + 4:p + 4 + k]
            p += 4 + k
        elif t == 0x3EC:
            while be(d, p):
                k, to = be(d, p), be(d, p + 4)
                for o in struct.unpack_from(">%dI" % k, d, p + 8):
                    rel[o] = to
                p += 8 + 4 * k
            p += 4
        elif t == 0x3F2:
            return data, rel
        else:
            okrom.die("the driver has a hunk of type $%x, which the loader does not know" % t)


def main(a):
    if len(a) < 2:
        sys.exit(__doc__)
    drv = open(a[0], "rb").read()
    code, rel = first_hunk(drv)
    hit = [o for o in range(0, len(code) - 26, 2)
           if code[o:o + 2] == b"\x4a\xfc" and okrom.be32(code, o + 2) == o and rel.get(o + 2) == 0]
    if not hit:
        okrom.die("no ROMTag in the driver's first hunk")
    _, _, _, flags, ver, typ, pri, name, ident, _ = struct.unpack_from(RT, code, hit[0])
    if flags & 0x80:
        okrom.die("the driver's ROMTag is RTF_AUTOINIT, which the loader cannot start")
    text = [code[p:code.index(b"\0", p) + 1] for p in (name, ident)]
    loader, lrel = okrom.hunk_read(a[2] if len(a) > 2 else os.path.join(IDESCSI, "out", "loader.hunk"))
    if lrel:
        okrom.die("the loader has relocations")
    packed = pack(drv)
    if bytes(unpack(packed, len(drv))) != drv:
        okrom.die("the packed driver does not unpack to the same bytes")
    n = 26 + len(text[0])
    s = b"".join(text)
    s += b"\0" * (-(26 + len(s)) % 4)
    init = 26 + len(s)
    body = s + loader + struct.pack(">I", len(drv)) + packed
    body += b"\0" * (-(26 + len(body)) % 4)
    mod = struct.pack(RT, 0x4AFC, 0, 26 + len(body), flags, ver, typ, pri, 26, n, init) + body
    okrom.hunk_write(a[1], mod, [2, 6, 14, 18, 22])
    print("%s: %s v%d pri %d, %d bytes (driver %d, packed %d)"
          % (a[1], text[0][:-1].decode(), ver, pri, len(mod), len(drv), len(packed)))


if __name__ == "__main__":
    main(sys.argv[1:])
