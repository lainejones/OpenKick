#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""diskicons.py [PREVIEW.png] - the icons of DiskRepair, DiskDefrag and DiskSetup, each with two pairs of pictures: the classic one in four colours for every Workbench, and a glowing one in OS 3.5's
format. They are in the repository beside the sources; this makes them anew. It needs iconlib.py and makeicon_glow.py (ICONTOOLS=drawer, else `tools` beside this repository), which are not part of OpenKick."""
import os
import sys

sys.path.insert(0, os.environ.get("ICONTOOLS", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools")))
import iconlib
import makeicon_glow as m

W, H = m.W, m.H
HERE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src")
OUT = {"DiskRepair": "diskrepair", "DiskDefrag": "diskdefrag", "DiskSetup": "disksetup"}
COLS = [m.BLUE, m.GREEN, m.AMBER, m.RED]


# ---- glowing
def drive(cv, y0=14, y1=35):
    m.soft_box(cv, 5, y0, 42, y1, m.MET0, m.MET1)
    m.hrect(cv, 8, y1 - 4, 16, y1 - 3, m.dk(m.MET1, .7))
    m.hrect(cv, 37, y1 - 4, 39, y1 - 3, m.lt(m.GREEN, .2))


def rows(cv, order, x0=8, y0=17, n=8):
    for i, c in enumerate(order):
        x, y = x0 + i % n * 4, y0 + i // n * 5
        if c is not None:
            m.hrect(cv, x, y, x + 2.75, y + 3.4, COLS[c])
            m.hrect(cv, x, y, x + 2.75, y, m.lt(COLS[c], .45))
        else:
            m.hrect(cv, x, y, x + 2.75, y + 3.4, m.dk(m.MET1, .8))


def repair(cv, sel):
    drive(cv)
    m.hdisc(cv, 17, 23, 7.2, lambda x, y, d: m.lerp(m.WHITE, m.MET1, min(1, max(0, .45 + (x + y) / 20))))
    m.hdisc(cv, 17, 23, 1.8, lambda x, y, d: m.dk(m.MET1, .6))
    if sel:                             # the tick
        m.hline(cv, 26, 17, 31, 23, m.dk(m.GREEN, .6), 5), m.hline(cv, 31, 23, 41, 7, m.dk(m.GREEN, .6), 5)
        m.hline(cv, 26, 17, 31, 23, m.lt(m.GREEN, .15), 3), m.hline(cv, 31, 23, 41, 7, m.lt(m.GREEN, .15), 3)
    else:                               # a cross; not a red one, that is the emblem of the Red Cross
        m.hdisc(cv, 33, 13, 9.4, lambda x, y, d: m.dk(m.MET1, .65))
        m.hdisc(cv, 33, 13, 8.6, lambda x, y, d: m.lerp(m.WHITE, m.PAPER1, (y + 9) / 18))
        m.hrect(cv, 31, 7, 34.5, 18.5, m.BLUE), m.hrect(cv, 27.2, 11, 38.3, 14.5, m.BLUE)


SCATTER = [0, None, 2, 1, None, 3, 0, None, 1, 3, None, 0, 2, None, 1, 2, None, 0, 1, None, 3, None, 2, 0]
SORTED = [0] * 5 + [1] * 4 + [2] * 4 + [3] * 3 + [None] * 8


def defrag(cv, sel):
    drive(cv, 8, 37)
    m.hrect(cv, 6.5, 11, 40.5, 28, m.dk(m.MET1, .55))
    rows(cv, SORTED if sel else SCATTER, 8, 12.4)


def setup(cv, sel):
    drive(cv)
    parts = [(-90, 70, m.BLUE), (70, 175, m.GREEN), (175, 270, m.AMBER)]

    def pie(cx, cy, r, pull):
        import math
        for a0, a1, c in parts:
            t = math.radians((a0 + a1) / 2)
            k = pull if c == m.AMBER else 0
            ox, oy = cx + math.cos(t) * k, cy + math.sin(t) * k
            for hy in range(m.V(oy - r) - 1, m.V(oy + r) + 2):
                for hx in range(m.V(ox - r) - 1, m.V(ox + r) + 2):
                    x, y = hx / m.SS - ox, hy / m.SS - oy
                    d, a = math.hypot(x, y), math.degrees(math.atan2(y, x))
                    a = a + 360 if a < -90 else a
                    if d <= r and a0 <= a < a1:
                        edge = d > r - .9 or min(a - a0, a1 - a) * d < 45
                        m.hset(cv, hx, hy, m.dk(c, .6) if edge else m.lerp(m.lt(c, .45), c, min(1, max(0, (x + y + r) / (2 * r)))))
    pie(24, 20, 12.5, 4.5 if sel else 0)


GLOW = {"DiskRepair": repair, "DiskDefrag": defrag, "DiskSetup": setup}


# ---- classic: grey 0, black 1, white 2, blue 3
class Flat:
    def __init__(self):
        self.p = [[0] * W for _ in range(H)]

    def box(self, x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.p[y][x] = c

    def raised(self, x0, y0, x1, y1, c=0):
        self.box(x0, y0, x1, y1, 1)
        self.box(x0, y0, x1 - 1, y1 - 1, 2)
        self.box(x0 + 1, y0 + 1, x1 - 1, y1 - 1, c)

    def disc(self, cx, cy, r, c, when=lambda x, y: True):
        for y in range(H):
            for x in range(W):
                if (x - cx) ** 2 + (y - cy) ** 2 <= r * r and when(x - cx, y - cy):
                    self.p[y][x] = c

    def line(self, x0, y0, x1, y1, w, c):
        n = max(abs(x1 - x0), abs(y1 - y0))
        for i in range(n + 1):
            x, y = x0 + (x1 - x0) * i // n, y0 + (y1 - y0) * i // n
            self.box(x, y, x + w - 1, y + 1, c)


def flat(name, sel):
    f = Flat()
    y0 = 8 if name == "DiskDefrag" else 14
    f.raised(4, y0, 43, 36)
    f.box(8, 32, 16, 33, 1)
    f.box(36, 32, 39, 33, 3)
    if name == "DiskRepair":
        f.disc(16, 23, 7.3, 1), f.disc(16, 23, 6.3, 2), f.disc(16, 23, 1.5, 1)
        if sel:
            f.line(26, 15, 32, 22, 5, 1), f.line(31, 22, 41, 6, 5, 1), f.line(27, 15, 32, 21, 3, 2), f.line(32, 21, 41, 7, 3, 2)
        else:
            f.disc(33, 12, 10.3, 1), f.disc(33, 12, 9.3, 2), f.box(31, 6, 35, 18, 3), f.box(27, 10, 39, 14, 3)
    elif name == "DiskDefrag":
        f.box(6, 11, 41, 28, 1)
        for i, c in enumerate(SORTED if sel else SCATTER):
            if c is not None:
                x, y = 8 + i % 8 * 4, 13 + i // 8 * 5
                f.box(x, y, x + 2, y + 3, [3, 2, 0, 3][c])
                if c == 3:
                    f.box(x, y + 2, x + 2, y + 3, 2)
    else:
        def part(x, y):
            return 0 if x >= 0 and y < x * 2.7 or x >= 0 and y < 0 else 1 if y >= 0 else 2
        def pie(cx, cy, which):
            f.disc(cx, cy, 13.2, 1, lambda x, y: part(x, y) in which)
            for k, c in ((0, 3), (1, 2), (2, 0)):
                f.disc(cx, cy, 12.2, c, lambda x, y: part(x, y) == k and k in which)
            if 2 in which:
                f.box(cx - 12, cy, cx, cy, 1), f.box(cx, cy - 12, cx, cy, 1)
        pie(24, 19, (0, 1) if sel else (0, 1, 2))
        f.line(24, 19, 28, 30, 1, 1)
        if sel:
            f.box(24, 7, 24, 19, 1), f.box(12, 18, 24, 18, 1), pie(20, 15, (2,))
    return f.p


def main():
    shots = []
    for name in OUT:
        img = [m.compose(m.downsample((lambda cv: (GLOW[name](cv, s), cv)[1])(m.hcanvas())), glow=s) for s in (False, True)]
        for step in (6.0, 8.0, 10.0, 12.0, 16.0, 20.0):
            pal, idx, c = [m.BG], {m.BG: 0}, [[[0] * W for _ in range(H)] for _ in range(2)]
            for (rgb, trans), out in zip(img, c):
                for y in range(H):
                    for x in range(W):
                        if not trans[y][x]:
                            k = tuple(min(255, int(round(v / step) * step)) for v in rgb[y][x])
                            if k not in idx:
                                idx[k] = len(pal)
                                pal.append(k)
                            out[y][x] = idx[k]
            if len(pal) <= 255:
                break
        a, b = flat(name, False), flat(name, True)
        d = iconlib.build_info(c[0], pal, m.planar_of(pal), W, H, 0, stack=32000, cidx_sel=c[1], classic=a, classic_sel=b, classic_map=[0, 1, 2, 3])
        p = os.path.join(HERE, OUT[name], name + ".info")
        open(p, "wb").write(d)
        print(os.path.normpath(p), len(d), "bytes,", len(pal), "colours")
        four = [(149, 149, 149), (0, 0, 0), (255, 255, 255), (59, 103, 162)]
        shots.append([(a, four), (b, four), (c[0], pal), (c[1], pal)])
    if len(sys.argv) > 1:
        from PIL import Image
        im = Image.new("RGB", (W * 4, H * 3), (149, 149, 149))
        for r, row in enumerate(shots):
            for q, (px, pal) in enumerate(row):
                for y in range(H):
                    for x in range(W):
                        im.putpixel((q * W + x, r * H + y), tuple(pal[px[y][x]]))
        im.resize((W * 20, H * 15), 0).save(sys.argv[1])


main()
