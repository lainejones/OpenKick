#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""iconref.py FILE|DRAWER ... - decodes colour icons on the PC: GlowIcons (OS 3.5: IFF FORM ICON behind the old icon), ARGB chunks, NewIcons (tool types
IM1=, IM2=) and PNG icons. The reference for src/icon/colour.c. Prints what was found and what could not be read.
decode(bytes) -> list of (kind, state, width, height, RGBA bytes)"""
import collections
import concurrent.futures as cf
import os
import struct
import sys
import zlib


class Bad(Exception):
    pass


def unrle(x, depth, count):
    """OS 3.5's packing: 8 bit counts and values of depth bits, one after the other without padding"""
    out = bytearray()
    pos, end = 0, len(x) * 8

    def bits(n):
        nonlocal pos
        if pos + n > end:
            raise Bad("packed data too short")
        v = 0
        for _ in range(n):
            v = v << 1 | (x[pos >> 3] >> (7 - (pos & 7))) & 1
            pos += 1
        return v
    while len(out) < count:
        c = bits(8)
        if c > 128:
            out += bytes([bits(depth)]) * (257 - c)
        elif c < 128:
            for _ in range(c + 1):
                out.append(bits(depth))
    return bytes(out[:count])


def classic_end(x):
    """where the old icon ends, its tool types"""
    if len(x) < 78:
        raise Bad("short")
    o = 78 + (56 if x[66:70] != bytes(4) else 0)
    for p in (22, 26):
        if x[p:p + 4] != bytes(4):
            w, h, d = struct.unpack(">HHH", x[o + 4:o + 10])
            o += 20 + ((w + 15) // 16 * 2 * h * d if x[o + 10:o + 14] != bytes(4) else 0)

    def text():
        nonlocal o
        if o + 4 > len(x):
            raise Bad("short")
        n = struct.unpack(">I", x[o:o + 4])[0]
        s = x[o + 4:o + 4 + n]
        o += 4 + n
        if o > len(x):
            raise Bad("short")
        return s.split(b"\0")[0]
    tt = []
    if x[50:54] != bytes(4):
        text()
    if x[54:58] != bytes(4):
        n = struct.unpack(">I", x[o:o + 4])[0]
        o += 4
        tt = [text() for _ in range((n + 3) // 4 - 1)]
    if x[70:74] != bytes(4):
        text()
    if x[66:70] != bytes(4) and x[47] == 1:
        o += 6
    return o, tt


def glow(x, o):
    out = []
    if x[o:o + 4] != b"FORM" or x[o + 8:o + 12] != b"ICON":
        return out
    end = min(len(x), o + 8 + struct.unpack(">I", x[o + 4:o + 8])[0])
    o += 12
    w = h = 0
    last = None
    state = argb = 0
    while o + 8 <= end:
        k, n = x[o:o + 4], struct.unpack(">I", x[o + 4:o + 8])[0]
        c = x[o + 8:o + 8 + n]
        o += 8 + n + (n & 1)
        if k == b"FACE":
            w, h = c[0] + 1, c[1] + 1
        elif k == b"IMAG" and state < 2:
            transp, ncol, flags, ifmt, pfmt, depth, ni, np = struct.unpack(">BBBBBBHH", c[:10])
            ncol, ni, np = ncol + 1, ni + 1, np + 1
            d = c[10:10 + ni]
            pix = unrle(d, depth, w * h) if ifmt == 1 else d[:w * h]
            if flags & 2:
                p = c[10 + ni:10 + ni + np]
                last = unrle(p, 8, ncol * 3) if pfmt == 1 else p[:ncol * 3]
            if last is None or len(pix) < w * h:
                raise Bad("IMAG without colours or too short")
            col = [last[i * 3:i * 3 + 3].ljust(3, b"\0") + b"\xff" for i in range(256)]
            if flags & 1:
                col[transp] = bytes(4)
            out.append(("GLOW", state, w, h, b"".join(col[v] for v in pix)))
            state += 1
        elif k == b"ARGB" and argb < 2:
            try:
                r = zlib.decompressobj().decompress(c[10:])
            except zlib.error as e:
                raise Bad("ARGB: %s, starts %s" % (e, c[:14].hex()))
            if len(r) < w * h * 4:
                raise Bad("ARGB too short: %d of %d, starts %s" % (len(r), w * h * 4, c[:14].hex()))
            out.append(("ARGB", argb, w, h, b"".join(r[i + 1:i + 4] + r[i:i + 1] for i in range(0, w * h * 4, 4))))
            argb += 1
    return out


def newicon(tt):
    out = []
    for state in (0, 1):
        lines = [t[4:] for t in tt if t[:4] == b"IM%d=" % (state + 1)]
        if not lines:
            continue
        a = lines[0]
        if len(a) < 5:
            raise Bad("NewIcon header")
        tr, w, h = a[0] == 66, a[1] - 0x21, a[2] - 0x21
        ncol = ((a[3] - 0x21) << 6) + a[4] - 0x21
        if not (0 < w < 200 and 0 < h < 200 and 0 < ncol <= 256):
            raise Bad("NewIcon header %s" % a[:5].hex())

        def stream(l, width):
            """7 bits for every character; what is left of a line is lost"""
            acc = n = 0
            for c in l:
                if c >= 0xD1:
                    run, v = c - 0xD0, 0
                elif c >= 0xA1:
                    run, v = 1, c - 0x51
                elif 0x20 <= c <= 0x6F:
                    run, v = 1, c - 0x20
                else:
                    raise Bad("NewIcon character %02x" % c)
                for _ in range(run):
                    acc = acc << 7 | v
                    n += 7
                    while n >= width:
                        n -= width
                        yield acc >> n & (1 << width) - 1
                    acc &= (1 << n) - 1
        pal = []
        i = 0
        first = a[5:]
        while len(pal) < ncol * 3:
            if i >= len(lines):
                raise Bad("NewIcon colours too short")
            pal += list(stream(first if i == 0 else lines[i], 8))
            i += 1
        bits = 1
        while 1 << bits < ncol:
            bits += 1
        pix = []
        while len(pix) < w * h:
            if i >= len(lines):
                raise Bad("NewIcon image too short: %d of %d" % (len(pix), w * h))
            pix += list(stream(lines[i], bits))
            i += 1
        col = [bytes(pal[k * 3:k * 3 + 3]).ljust(3, b"\0") + b"\xff" for k in range(256)]
        if tr:
            col[0] = bytes(4)
        out.append(("NEWICON", state, w, h, b"".join(col[v] for v in pix[:w * h])))
    return out


def png(x):
    out = []
    o = state = 0
    while x[o:o + 8] == b"\x89PNG\r\n\x1a\n" and state < 2:
        o += 8
        dat, pal, trns, head = b"", b"", b"", None
        while o + 8 <= len(x):
            n, k = struct.unpack(">I4s", x[o:o + 8])
            c = x[o + 8:o + 8 + n]
            o += 12 + n
            if k == b"IHDR":
                head = struct.unpack(">IIBBBBB", c)
            elif k == b"PLTE":
                pal = c
            elif k == b"tRNS":
                trns = c
            elif k == b"IDAT":
                dat += c
            elif k == b"IEND":
                break
        if not head:
            raise Bad("PNG without IHDR")
        w, h, bd, ct, _, _, inter = head
        if inter:
            raise Bad("PNG interlaced")
        ch = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ct]
        bpp, row = max(1, ch * bd // 8), (w * ch * bd + 7) // 8
        r = zlib.decompressobj().decompress(dat)
        if len(r) < (row + 1) * h:
            raise Bad("PNG data too short")
        prev, q, res = bytearray(row), 0, bytearray()
        for _ in range(h):
            f, l = r[q], bytearray(r[q + 1:q + 1 + row])
            q += row + 1
            for i in range(row):
                a, b, c = l[i - bpp] if i >= bpp else 0, prev[i], prev[i - bpp] if i >= bpp else 0
                if f == 1:
                    l[i] = l[i] + a & 255
                elif f == 2:
                    l[i] = l[i] + b & 255
                elif f == 3:
                    l[i] = l[i] + (a + b) // 2 & 255
                elif f == 4:
                    p = a + b - c
                    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                    l[i] = l[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c) & 255
            prev = l
            step = bd // 8
            for i in range(w):
                if bd >= 8:
                    s = [l[i * bpp + j * step] for j in range(ch)]
                else:
                    v = l[i * bd // 8] >> (8 - bd - i * bd % 8) & (1 << bd) - 1
                    s = [v if ct == 3 else v * 255 // ((1 << bd) - 1)]
                if ct == 3:
                    v = s[0]
                    res += pal[v * 3:v * 3 + 3].ljust(3, b"\0") + bytes([trns[v] if v < len(trns) else 255])
                elif ct == 0:
                    res += bytes([s[0]] * 3 + [255])
                elif ct == 4:
                    res += bytes([s[0]] * 3 + [s[1]])
                else:
                    res += bytes(s[:3] + [s[3] if ct == 6 else 255])
        out.append(("PNG", state, w, h, bytes(res)))
        state += 1
    return out


def decode(x):
    if x[:4] == b"\x89PNG":
        return png(x)
    if x[:2] != b"\xe3\x10":
        return []
    o, tt = classic_end(x)
    f = glow(x, o)
    if not f:
        i = x.find(b"FORM", 78)
        if i >= 0 and x[i + 8:i + 12] == b"ICON":
            raise Bad("FORM at %d, the old icon ends at %d" % (i, o))
    return f or newicon(tt)


def one(p):
    try:
        x = open(p, "rb").read()
        r = decode(x)
        return p, [(k, s, w, h) for k, s, w, h, _ in r], None
    except (Bad, IndexError, struct.error, KeyError, zlib.error, OSError) as e:
        return p, [], "%s: %s" % (type(e).__name__, e)


if __name__ == "__main__":
    files, seen = [], set()
    for a in sys.argv[1:]:
        for d, _, fs in os.walk(a) if os.path.isdir(a) else [("", None, [a])]:
            for f in fs:
                p = os.path.join(d, f)
                if f.lower().endswith(".info") and os.path.getsize(p) < 400000:
                    h = hash(open(p, "rb").read())
                    if h not in seen:
                        seen.add(h)
                        files.append(p)
    n, size, bad = collections.Counter(), collections.Counter(), []
    with cf.ProcessPoolExecutor(max(1, (os.cpu_count() or 4) // 2)) as ex:
        for p, r, e in ex.map(one, files, chunksize=20):
            if e:
                bad.append((e, p))
            n["+".join("%s%d" % x[:2] for x in r) or ("BAD" if e else "none")] += 1
            for x in r[:1]:
                size[x[0], max(x[2:]) // 16 * 16] += 1
    print(len(files), "different files:", dict(n.most_common()))
    print("sizes:", sorted(size.items()))
    for e, p in bad[:40]:
        print(e, "|", p)
