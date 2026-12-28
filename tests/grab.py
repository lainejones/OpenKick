# SPDX-License-Identifier: MPL-2.0
"""grab.py FILE OUT.png: what tests/grab.c wrote, as a picture"""
import struct
import sys
import zlib
d = open(sys.argv[1], "rb").read()
w, h = struct.unpack(">HH", d[:4])
raw = b"".join(b"\0" + d[772 + y * w:772 + y * w + w] for y in range(h))
ch = lambda t, b: struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
open(sys.argv[2], "wb").write(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0)) + ch(b"PLTE", d[4:772]) + ch(b"IDAT", zlib.compress(raw)) + ch(b"IEND", b""))
