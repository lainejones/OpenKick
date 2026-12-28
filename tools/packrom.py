#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""packrom.py STUB MODULE OUT - a ROM module that lies packed in the ROM and runs from RAM: it saves ROM, costs RAM of its full size.

STUB: out/packed.stub, made from src/packed/entry.S. Same name, version, priority and type as the module. Only for modules with one
ROMTag that is started once (a library that is never thrown out, a device). For a driver with data of its own: packmod.py.
The packer is IDESCSI's, looked for as packmod.py does."""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(os.environ.get("IDESCSI") or os.path.join(HERE, "..", "..", "IDESCSI"), "tools")]
import okrom


def packed(stub, d, rel, src):
    """stub: (code, relocations) of packed.stub; d, rel: the module; src: its name for messages -> (code, relocations) of the packed module"""
    try:
        import pack
    except ImportError:
        sys.exit("packrom: packing needs IDESCSI's tools/pack.py: put IDESCSI next to OpenKick, or its path into the environment variable IDESCSI")
    head, hrel = stub
    tags = [o for o in range(0, len(d) - 25, 2) if d[o:o + 2] == b"\x4a\xfc" and okrom.be32(d, o + 2) == o]
    if len(tags) != 1:
        sys.exit("packrom: %s has %d ROMTags" % (src, len(tags)))
    t = tags[0]
    end, flags, ver, typ, pri, name, idstr = struct.unpack_from(">IBBBbII", d, t + 6)
    if flags & 2:
        sys.exit("packrom: started before there is memory (RTF_SINGLETASK)")

    def text(o):
        return bytes(d[o:d.index(0, o) + 1])

    deltas, last = b"", 0
    for r in rel:
        n = r - last
        if n & 1 or n > 0x1FFFE or not n and r:
            sys.exit("packrom: relocation at $%x" % r)
        if not n:
            sys.exit("packrom: relocation at the very start")
        deltas += bytes([n // 2]) if n < 512 else b"\0" + struct.pack(">H", n // 2)
        last = r
    plain = bytes(d) + deltas + b"\0\0\0"
    try:
        small = pack.pack(plain)
    except ValueError:                                          # offsets of 65281-65536 look like the stream's end mark; only modules over 64 KB meet that
        sys.exit("packrom: %s: IDESCSI's packer cannot do this one (known fault with modules over 64 KB)" % src)
    if bytes(pack.unpack(small, len(plain))) != plain:
        sys.exit("packrom: the packer made a mistake")
    b = bytearray(head) + struct.pack(">IIH", len(plain), len(d), t) + small
    where = {}
    for n, s in ((14, text(name)), (18, text(idstr))):
        where[n] = len(b)
        b += s
    b += b"\0" * (-len(b) % 4)
    struct.pack_into(">IBBBb", b, 6, len(b), flags & 0x7F, ver, typ, pri)      # not RTF_AUTOINIT: the module's own tag has that
    for n, o in where.items():
        struct.pack_into(">I", b, n, o)
    return bytes(b), sorted(set(hrel) | {6, 14, 18})


def main(stub, src, out):
    d, rel = okrom.hunk_read(src)
    b, brel = packed(okrom.hunk_read(stub), d, rel, src)
    okrom.hunk_write(out, b, brel)
    print("%s: %d bytes packed to %d, %d saved" % (os.path.basename(src), len(d), len(b), len(d) - len(b)))


if __name__ == "__main__":
    main(*sys.argv[1:4])
