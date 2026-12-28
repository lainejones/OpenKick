#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""the pictures of the insert-disk screen and the boot menu, drawn here from lines and arcs, nothing taken over: python tools/strapart.py [MOCK.png] writes src/strap/art.h (and a picture of the whole screen).
640 x 200, 16 colours of 12 bits, so an A500 shows it too. Pixels are twice as high as wide; everything is drawn at 16 x 8 and scaled down."""
import math, os, sys
from PIL import Image, ImageDraw, ImageFont
SX, SY = 8, 16                       # points for one pixel: hires pixels are half as wide as high
HERE = os.path.dirname(os.path.abspath(__file__))
# pens: 0 background (a gradient by the copper), 1-3 lettering from dark to light, 4 text, 5 quiet text, 6-8 emblem, 9-10 disk, 11-12 shutter, 13 label, 14-15 drive
PAL = [0x002, 0x357, 0x9ab, 0xfff, 0xdef, 0x79b, 0x831, 0xe62, 0xfa3, 0x28a, 0x157, 0xabc, 0x678, 0xeee, 0x445, 0x889]
SKY = [0x002, 0x003, 0x013, 0x014, 0x024, 0x025, 0x035, 0x036, 0x046]            # from the top; one goes into the next line by line, 0-4 lines of 4 more each time


class Pic:
    """a drawing in square points; w, h in pixels of the screen"""
    def __init__(s, w, h):
        s.w, s.h = w, h
        s.i = Image.new("L", (w * SX, h * SY), 0)
        s.d = ImageDraw.Draw(s.i)

    def small(s):
        return s.i.resize((s.w, s.h), Image.BOX)


def word():
    """OpenKick, in strokes of one width: arcs and straight lines"""
    T, X, A, H = 78, 250, 90, 370     # width of a stroke, height of small letters, ascender above it, all in points
    p = Pic(304, 36)
    d = p.d
    base = 60 + H
    x = 20
    top = base - X

    def ring(x, y, r, a=0, b=360, ry=None):
        d.arc([x, y, x + 2 * r, y + 2 * (ry or r)], a, b, fill=255, width=T)

    def bar(x0, y0, x1, y1):
        d.rectangle([x0, y0, x1, y1], fill=255)

    def slant(x0, y0, x1, y1, t=T):
        l = math.hypot(x1 - x0, y1 - y0)
        dx, dy = (y1 - y0) / l * t / 2, (x0 - x1) / l * t / 2
        d.polygon([(x0 - dx, y0 - dy), (x0 + dx, y0 + dy), (x1 + dx, y1 + dy), (x1 - dx, y1 - dy)], fill=255)
    ring(x, base - H, H // 2); x += H + 34                                   # O
    r = X // 2
    bar(x, top, x + T, base + 110); ring(x, top, r); x += X + 34               # p
    ring(x, top, r, 40, 360); bar(x + 30, top + r - 30, x + X - 6, top + r + 30); x += X + 34       # e
    bar(x, top, x + T, base); ring(x, top, r - 8, 180, 360); bar(x + X - 16 - T, top + r - 8, x + X - 16, base); x += X + 26   # n
    bar(x, base - H, x + T, base); slant(x + T // 2, base - 130, x + 255, base - H + 5, T + 4); slant(x + 110, base - 205, x + 285, base - 8, T + 4)     # K
    d.rectangle([x, base, x + 400, base + 60], fill=0); d.rectangle([x + T + 1, base - H - 60, x + 400, base - H - 1], fill=0); x += 318
    bar(x, top, x + T, base); d.ellipse([x - 6, top - 112, x + T + 6, top - 112 + T + 12], fill=255); x += T + 34      # i
    ring(x, top, r, 42, 318); x += X + 8                                       # c
    bar(x, base - H, x + T, base); slant(x + T // 2, base - 85, x + 205, top + 3, T); slant(x + 90, base - 140, x + 225, base - 6, T)      # k
    d.rectangle([x + T + 1, base, x + 400, base + 60], fill=0); d.rectangle([x + T + 1, base - H - 60, x + 400, top - 1], fill=0)
    return p


def emblem():
    """an open ring, and an arrow that goes out through the opening. Three pictures: the shades"""
    ring, arrow = Pic(108, 54), Pic(108, 54)
    c = 54 * SX
    R = 395
    ring.d.arc([c - R, 432 - R, c + R, 432 + R], 5, 265, fill=255, width=120)
    a = arrow.d
    k = math.sqrt(.5)

    def at(u, v):                    # u along the arrow (up and to the right), v across
        return c - 60 + (u - v) * k, 480 - (u + v) * k
    a.polygon([at(-150, -52), at(250, -52), at(250, -150), at(455, 0), at(250, 150), at(250, 52), at(-150, 52)], fill=255)
    return ring, arrow


def pens():
    """the pictures as pens: (name, width, height, rows)"""
    out = []
    w = word().small().load()
    out.append(("word", 288, 36, [[(0, 1, 2, 3)[min(3, (w[x, y] + 42) // 85)] for x in range(288)] for y in range(36)]))
    r, a = (p.small().load() for p in emblem())
    rows = []
    for y in range(54):
        row = []
        for x in range(112):
            v = 0
            if x < 108:
                if a[x, y] > 60:
                    v = 3 if a[x, y] > 150 else 2
                elif r[x, y] > 40:
                    v = 7 if r[x, y] > 150 else 6
            row.append(v)
        rows.append(row)
    for y in range(54):                                                       # the ring gets lighter upwards
        for x in range(112):
            if rows[y][x] == 7 and (y < 16 or y < 26 and (x + y) % 2):
                rows[y][x] = 8
    out.append(("emblem", 112, 54, rows))
    return out


def disk():
    """as rectangles x0 y0 x1 y1 pen: the disk is 96 x 48"""
    return [(2, 0, 91, 47, 9), (0, 1, 1, 46, 9), (92, 2, 93, 46, 9), (94, 3, 95, 46, 9), (2, 47, 93, 47, 10), (94, 4, 95, 46, 10),
            (24, 0, 69, 15, 11), (54, 2, 63, 12, 10), (22, 0, 23, 15, 10), (24, 15, 69, 15, 12), (70, 0, 73, 15, 10),
            (12, 21, 83, 46, 13), (12, 21, 83, 23, 7), (18, 28, 77, 28, 11), (18, 33, 77, 33, 11), (18, 38, 59, 38, 11), (4, 42, 7, 44, 10), (88, 42, 91, 44, 0)]


def drive():
    """144 x 18; the disk goes in from below"""
    return [(0, 0, 143, 17, 14), (0, 0, 143, 0, 15), (0, 0, 1, 17, 15), (12, 11, 131, 14, 0), (12, 15, 131, 15, 15), (112, 4, 127, 6, 15), (16, 5, 23, 6, 7)]


def sky(y, h=200):
    """the background of line y: the share of the next colour grows, lines of both in turn"""
    k = y * (len(SKY) - 1) * 16 // h
    i, f = divmod(k, 16)
    return SKY[i + (f > (2, 10, 6, 14)[y & 3])]


def pack(rows):
    """pen runs: a byte with the pen above and the length below; length 0: the next byte is the length. An empty row at the end is not needed"""
    o = []
    for r in rows:
        i = 0
        while i < len(r):
            n = i
            while n < len(r) and r[n] == r[i] and n - i < 255:
                n += 1
            n -= i
            o += [r[i] << 4 | n] if n < 16 else [r[i] << 4, n]
            i += n
    return o


def main():
    P = pens()
    s = "/* made by tools/strapart.py */\n#define PALETTE " + ", ".join("0x%03x" % c for c in PAL) + "\n"
    for n, w, h, rows in P:
        b = pack(rows)
        s += "static const UBYTE pic_%s[] = {%s};      /* %d x %d, %d bytes */\n" % (n, ",".join(map(str, b)), w, h, len(b))
    for n, l in (("disk", disk()), ("drive", drive())):
        s += "static const UBYTE box_%s[] = {%s};\n" % (n, ", ".join(",".join(map(str, r)) for r in l))
    steps, last = [], None
    for y in range(200):
        if sky(y) != last:
            last = sky(y)
            steps += [y, last]
    s += "static const UWORD sky[] = {%s};      /* from line, colour */\n" % ", ".join("%d,0x%03x" % (steps[i], steps[i + 1]) for i in range(0, len(steps), 2))
    open(os.path.join(HERE, "..", "src", "strap", "art.h"), "w", newline="\n").write(s)
    print("%d bytes of pictures" % sum(len(pack(r[3])) for r in P))
    if len(sys.argv) > 1:
        im = Image.new("RGB", (640, 200))
        px = im.load()
        f = lambda c: ((c >> 8) * 17, (c >> 4 & 15) * 17, (c & 15) * 17)
        for y in range(200):
            c = f(sky(y))
            for x in range(640):
                px[x, y] = c

        def put(rows, X, Y):
            for y, r in enumerate(rows):
                for x, v in enumerate(r):
                    if v:
                        px[X + x, Y + y] = f(PAL[v])

        def boxes(l, X, Y, bottom=999, top=0):
            for a, b, c, d, v in l:
                for y in range(b, d + 1):
                    for x in range(a, c + 1):
                        if top <= Y + y < bottom:
                            px[X + x, Y + y] = f(PAL[v])
        put(P[1][3], 40, 28); put(P[0][3], 160, 38)
        boxes(drive(), 456, 40); boxes(disk(), 480, 66)
        im = im.resize((1280, 800), Image.NEAREST)
        d = ImageDraw.Draw(im)
        fn = ImageFont.truetype("consola.ttf", 29)
        for t, x, y, p in [("A free Kickstart for the Amiga", 160, 80, 5), ("Insert a disk to start", 432, 124, 4), ("68060  FPU  2 MB chip  128 MB fast", 40, 124, 5), ("Drives: DF0", 40, 136, 5), ("No hard disk found", 40, 148, 8),
                           ("Hold both mouse buttons at the start for the boot menu", 40, 180, 5)]:
            d.text((x * 2, y * 4), t, fill=f(PAL[p]), font=fn)
        im.save(sys.argv[1])


if __name__ == "__main__":
    main()
