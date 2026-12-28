# SPDX-License-Identifier: MPL-2.0
"""mkfont.py src/graphics/topaz.txt OUT.c [PICTURE.png]: the ROM font's data, 8x8 and 10x9, from the drawings"""
import sys

g, small, accent, box = {32: [0] * 8, 160: [0] * 8}, {}, {}, None
for l in open(sys.argv[1], encoding="latin-1"):
    l = l.rstrip("\n")
    if not l or l.startswith("# ") and not l.startswith("# 6C"):
        continue
    k, *v = l.split()
    v = [int(x, 16) for x in v]
    if k == "box":
        box = v + [0]
    elif k[0] == "*" and len(k) > 1:
        accent[k[1:]] = v
    elif k[0] == "+" and len(k) > 1:
        small[k[1:]] = v
    else:
        g[ord(k) if len(k) == 1 else int(k, 16)] = (v + [0] * 8)[:8]
NAMES = ["grave", "acute", "circumflex", "tilde", "dieresis", "ring"]
SETS = {"A": (0xC0, "012345"), "E": (0xC8, "0124"), "I": (0xCC, "0124"), "N": (0xD1, "3"), "O": (0xD2, "01234"), "U": (0xD9, "0124"), "Y": (0xDD, "1")}
for c, (first, which) in SETS.items():
    for low in (0, 32):
        for i, w in enumerate(which):
            letter = c if not low else c.lower()
            rows = small[letter] + [0] if letter in small else g[ord(letter)][2:]
            g[first + low + i] = accent[NAMES[int(w)]] + rows
g[0xFF] = accent["dieresis"] + g[ord("y")][2:]
codes = list(range(32, 127)) + list(range(160, 256))
assert all(c in g for c in codes), [hex(c) for c in codes if c not in g]
HANG = set(b"gjpqy") | {0xFD, 0xFE, 0xFF, 0xB5}


def runs(r, n=8):
    """the lines of set points in a row: (start, length)"""
    out, i = [], 0
    while i < n:
        if r >> n - 1 - i & 1:
            k = i
            while i < n and r >> n - 1 - i & 1:
                i += 1
            out.append((k, i - k))
        i += 1
    return out


def wide(rows, c):
    """10 across, 9 down: the column is doubled that makes the fewest stems thicker, then the one next to the middle"""
    if c == ord("_"):
        return [0] * 7 + [0x3FF, 0]
    best = min(range(1, 7), key=lambda q: (sum(1 for r in rows for a, n in runs(r) if n <= 2 and a <= q < a + n), abs(q - 3)))
    out = []
    for r in rows:
        left, right = r >> 7 - best, r & (1 << 7 - best) - 1            # columns 0..best, and those after it
        out.append((left << 1 | left & 1) << 7 - best | right)          # 9 columns, one free on the left
    return out[:7] + [out[6], out[7]] if c in HANG else out + [out[7] if c == ord("|") else 0]


def pack(glyphs, w, h):
    mod = (len(glyphs) * w + 15) // 16 * 2
    lines = []
    for y in range(h):
        v = 0
        for q in glyphs:
            v = v << w | q[y]
        lines.append((v << mod * 8 - len(glyphs) * w).to_bytes(mod, "big"))
    return mod, b"".join(lines)


eight = [g[c] for c in codes] + [box]
ten = [wide(g[c], c) for c in codes] + [wide(box, 0)]
with open(sys.argv[2], "w", newline="\n") as f:
    f.write("/* made by tools/mkfont.py from src/graphics/topaz.txt */\n#include <exec/types.h>\n")
    for name, q, w, h in ("8", eight, 8, 8), ("9", ten, 10, 9):
        mod, d = pack(q, w, h)
        words = ["0x%04x" % int.from_bytes(d[i:i + 2], "big") for i in range(0, len(d), 2)]
        f.write("const UWORD g_topaz%smod = %d;\nconst UWORD g_topaz%s[] = {\n%s };\n" % (name, mod, name, ",\n".join(", ".join(words[i:i + 24]) for i in range(0, len(words), 24))))
        where = [codes.index(c) if c in codes else len(codes) for c in range(32, 256)] + [len(codes)]
        f.write("const ULONG g_topaz%sloc[] = { %s };\n" % (name, ", ".join("0x%x" % (i * w << 16 | w) for i in where)))
if len(sys.argv) > 3:
    from PIL import Image
    im = Image.new("1", (32 * 11 + 1, 6 * 22 + 2), 1)
    for i in range(192):
        for q, w, y0 in (eight, 8, 0), (ten, 10, 10):
            for y, r in enumerate(q[i]):
                for x in range(w):
                    if r >> w - 1 - x & 1:
                        im.putpixel((i % 32 * 11 + x + 1, i // 32 * 22 + y0 + y + 1), 0)
    im.resize((im.width * 4, im.height * 4)).save(sys.argv[3])
