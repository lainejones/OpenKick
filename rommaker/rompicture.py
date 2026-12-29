# SPDX-License-Identifier: MPL-2.0
"""rompicture.py - the programs' picture, a chip with a window: for the Amiga icon, for Windows, for the window's corner"""
import struct

W, H = 48, 26


def picture():
    """an EPROM: legs, body, window"""
    p = [[0] * W for _ in range(H)]

    def box(x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            p[y][x0:x1 + 1] = [c] * (x1 - x0 + 1)
    for x in range(6, 42, 5):
        box(x, 1, x + 1, 24, 2)
        box(x + 2, 1, x + 2, 24, 1)
    box(2, 5, 45, 20, 1)
    box(3, 6, 44, 6, 2)
    box(3, 6, 3, 19, 2)
    for y in range(8, 18):                                      # the round window
        for x in range(16, 33):
            r = ((x - 24) / 8) ** 2 + ((y - 12.5) / 4.6) ** 2
            if r <= 1:
                p[y][x] = 3 if r < .6 else 2
    box(4, 11, 6, 14, 0)
    return p


def ico():
    """the Amiga icon's picture, 48 x 48, twice as high"""
    p, n = picture(), 48
    colour = {0: (0, 0, 0, 0), 1: (0x20, 0x20, 0x20, 255), 2: (0xE8, 0xE8, 0xE8, 255), 3: (0x3B, 0x67, 0xA2, 255)}
    rows = [[0] * n] * 5 + [r for r in p for _ in range(2)][5:-5] + [[0] * n] * 5
    rows = (rows + [[0] * n] * n)[:n]
    px = b"".join(bytes((b, g, r, a)) for row in reversed(rows) for r, g, b, a in (colour[c] for c in row))
    d = struct.pack("<IiiHHIIiiII", 40, n, 2 * n, 1, 32, 0, len(px), 0, 0, 0, 0) + px + bytes(8 * n)
    return struct.pack("<HHH", 0, 1, 1) + struct.pack("<BBBBHHII", n, n, 0, 0, 1, 32, len(d), 22) + d
