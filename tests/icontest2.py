#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""icontest2.py ROM DRAWER [DEPTH] - tests/iconcol.c in Copperline: every icon of the drawer (names up to 25 characters) as Workbench gets it, against
tools/iconref.py: sizes, transparent parts, how far the colours are off; then the icon that was saved: same pictures, same classic part, new position."""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import boottest as b
import iconcol
import iconref


def check(t, icons, depth):
    x = open(os.path.join(t, "pix"), "rb").read()
    o, bad, far, n = 0, [], {}, 0

    def long():
        nonlocal o
        o += 4
        return struct.unpack(">I", x[o - 4:o])[0]

    def pic():
        nonlocal o
        wh = long()
        if not wh:
            return None
        d = long()
        w, h = wh >> 16, wh & 65535
        o += w * h * 4
        return w, h, d >> 16, d & 1, x[o - w * h * 4:o]
    while o < len(x):
        name = x[o:o + 32].decode("latin1").strip()
        o += 32
        n += 1
        src = open(icons[name], "rb").read()
        try:
            ref = iconref.decode(src)
        except Exception:
            ref = []
        if not long():
            bad.append((name, "not read"))
            continue
        a = [pic(), pic()]
        if not long():
            bad.append((name, "not saved"))
            continue
        if not long():
            bad.append((name, "saved, but not readable"))
            continue
        c = [pic(), pic()]                                              # the pens may have changed: more were taken since
        for g, k in zip(a, c):
            if (g and g[:4]) != (k and k[:4]):
                bad.append((name, "saved, other pictures"))
            elif g and g[4] != k[4]:
                e = sum(abs(p - q) for i, (p, q) in enumerate(zip(g[4], k[4])) if i & 3) / (3 * g[0] * g[1])
                if e > 4:
                    bad.append((name, "saved, colours %.1f away" % e))
        s = open(os.path.join(t, "saved", name), "rb").read()
        if src[:2] == b"\xe3\x10":
            e = iconref.classic_end(src)[0]
            g = src[e:] if src[e:e + 4] == b"FORM" and src[e + 8:e + 12] == b"ICON" else b""
            v = 6 if src[66:70] != bytes(4) and src[47] != 1 else 0       # older drawers get their 6 bytes
            if s[58:66] != struct.pack(">II", 77, 88) or s[8:22] != src[8:22] or len(s) != e + v + len(g) or not s.endswith(g):
                bad.append((name, "saved: %d bytes of %d, or another classic part" % (len(s), e + v + len(g))))
            tt = [sorted(iconref.classic_end(q)[1], key=lambda l: l[:4] in (b"IM1=", b"IM2=")) for q in (s, src)]        # those lines go to the end
            if tt[0] != tt[1] and sorted(tt[0]) != sorted(tt[1]):
                bad.append((name, "tool types changed"))
        else:
            if iconref.decode(s) != ref:
                bad.append((name, "saved PNG differs"))
            if struct.pack(">II", 0x80001001, 77) not in s:
                bad.append((name, "position not in the PNG"))
            q = 8
            while q < len(s):                                          # the checksums
                if s[q:q + 4] == b"\x89PNG":
                    q += 8
                    continue
                k = struct.unpack(">I", s[q:q + 4])[0]
                if iconref.zlib.crc32(s[q + 4:q + 8 + k]) != struct.unpack(">I", s[q + 8 + k:q + 12 + k])[0] and s[q + 4:q + 8] == b"icOn":
                    bad.append((name, "icOn checksum"))
                q += 12 + k
        if a[0][2] == 2 and depth < 4:
            continue
        for st, k, w, h, p in ref:
            g = a[k]
            if g[:3] != (w, h, depth) or g[3]:
                bad.append((name, "picture %d is %s, should be %s" % (k, g[:4], (w, h, depth))))
                continue
            back = None
            e = tr = 0
            for i in range(0, len(p), 4):
                al = p[i + 3]
                if al < 8:
                    tr += g[4][i] != 0
                elif al == 255:
                    e += sum(abs(p[i + j] - g[4][i + 1 + j]) for j in range(3))
            if tr:
                bad.append((name, "%d transparent pixels are not" % tr))
            far.setdefault(st, []).append((e / (3 * w * h), name))
    return n, bad, far


if __name__ == "__main__":
    rom, src = sys.argv[1:3]
    depth = int(sys.argv[3]) if len(sys.argv) > 3 else 8
    icons = {f: os.path.join(src, f) for f in os.listdir(src) if f.lower().endswith(".info")}
    lane = "icontest2" + os.environ.get("TAG", "")
    go = "FailAt 30\nStack 40000\nC:Wait 12\nTest:iconcol SYS:Icons/ Test:pix show >Test:out.txt\nEcho \"ended, rc $RC\" >>Test:out.txt\n"
    t = b.boot(rom, lane, "FailAt 30\nC:MakeDir Test:saved\nC:Run >NIL: <NIL: C:Execute SYS:go\n", [os.path.join(b.OUT, "iconcol")], 900,
               done=("out.txt", "ended"), limit=int(os.environ.get("LIMIT", "55")), prepare=iconcol.prepare(icons.values(), depth, go))
    x = open(os.path.join(t, "out.txt"), encoding="latin1").read().split("\n")
    print("\n".join(x[:1] + x[-4:-1] + sorted(x[1:-4], key=lambda y: -int((y.split() or "0")[-1]))[:3]))
    n, bad, far = check(t, icons, depth)
    for y in bad[:20]:
        print("WRONG", *y)
    for k, v in far.items():
        v.sort()
        print("%s: %d pictures, colours off by %.1f of 255 on average, at most %.1f (%s)" % (k, len(v), sum(q[0] for q in v) / len(v), *v[-1]))
    print("%d icons, %d wrong" % (n, len(bad)))
    sys.exit(bool(bad))
