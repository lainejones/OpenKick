#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""defragmake.py FILE KIND BLOCKS FREE [SEED] [BS=1024 ...] - makes an OFS or FFS disk (DOS\\0 to DOS\\3) of any size with FREE blocks left, files of all sizes in random pieces, for DiskDefrag."""
import random
import struct
import sys


def make(path, kind, total, free, seed=1, reserved=2, pieces=(1, 3, 10, 40, 200, 1000), larger=(4000, 20000), bs=512, big=100000):
    W = bs // 4
    T, bits, fmt = W - 56, (W - 1) * 32, ">%dI" % W
    r = random.Random(seed)
    ffs, intl = kind & 1, kind >= 2
    per = bs if ffs else bs - 24
    root = (reserved + total - 1) // 2
    d = bytearray(total * bs)
    used = bytearray(total)
    used[0] = used[1] = used[root] = 1
    npages = (total - reserved + bits - 1) // bits
    cur, left = reserved, 0

    def new():
        nonlocal cur, left
        if left <= 0:           # another piece
            cur, left = r.randrange(reserved, total), r.choice(pieces)
        while used[cur]:
            cur = cur + 1 if cur + 1 < total else reserved
        used[cur] = 1
        left -= 1
        return cur

    def put(k, b):
        b[5] = 0
        b[5] = -sum(b) & 0xffffffff
        d[k * bs:k * bs + bs] = struct.pack(fmt, *b)

    def name(b, s):
        raw = bytearray(struct.pack(fmt, *b))
        raw[bs - 80:bs - 79 + len(s)] = bytes([len(s)]) + s
        b[:] = struct.unpack(fmt, raw)
    left_blocks = total - reserved - 1 - free
    pages = [new() for _ in range(npages)]
    exts = [new() for _ in range(max(0, npages - 25 + W - 2) // (W - 1))]
    left_blocks -= npages + len(exts)
    dirs = [[root, 0, [0] * T, b"", 0]]          # key, parent, table, name, chain
    heads = []
    n = 0
    while left_blocks > 0:
        n += 1
        parent = r.choice(dirs[:200])
        if n % 40 == 0 and left_blocks > 200:
            k = new()
            left_blocks -= 1
            o = [k, parent, [0] * T, b"Drawer%d" % n, 0]
            dirs.append(o)
        else:
            want = min(r.choice([0, 1, 2, 5, 20, 100, 700] + (list(larger) if total > big else [])) * r.randrange(1, 4), left_blocks - 1)
            while want and want + 1 + (want - 1) // T > left_blocks:
                want -= 1
            k = new()
            o = [k, parent, None, b"File%d" % n, 0, want, r.randrange(1, per + 1)]
            left_blocks -= 1 + want + max(0, (want - 1) // T)
        h = o[3][0:0]
        v = len(o[3])
        for c in o[3].upper():
            v = (v * 13 + c) & 0x7ff
        heads.append((k, o, v % T))
    for k, o, slot in sorted(heads, key=lambda x: -x[0]):        # chains ascending
        o[4] = o[1][2][slot]
        o[1][2][slot] = k
    for k, o, slot in sorted(heads, key=lambda x: r.random()):
        b = [0] * W
        b[0], b[1], b[W - 4], b[W - 3] = 2, k, o[4], o[1][0]
        b[W - 23:W - 20] = [17000, n % 1440, k % 3000]
        name(b, o[3])
        if o[2] is not None:
            b[6:6 + T] = o[2]
            b[W - 1] = 2
            put(k, b)
            continue
        want, tail = o[5], o[6]
        b[W - 47] = (want - 1) * per + tail if want else 0
        b[W - 1] = 0xfffffffd
        data, cur_, hb, i = [], k, b, 0
        lists = []
        for i in range(want):
            if i and i % T == 0:
                lists.append(new())
            data.append(new())
        for i, q in enumerate(data):
            size = per if i + 1 < want else tail
            fill = (b"%08d%08d" % (k, i) * (bs // 16))[:size].ljust(per, b"\0")
            if ffs:
                d[q * bs:q * bs + bs] = fill
            else:
                x = [8, k, i + 1, size, data[i + 1] if i + 1 < want else 0, 0] + list(struct.unpack(">%dI" % (W - 6), fill))
                put(q, x)
        chunk = data[:T]
        b[2], b[4] = len(chunk), data[0] if data else 0
        for i, q in enumerate(chunk):
            b[T + 5 - i] = q
        b[W - 2] = lists[0] if lists else 0
        put(k, b)
        for j, x in enumerate(lists):
            c, chunk = [0] * W, data[T * (j + 1):T * (j + 2)]
            c[0], c[1], c[2], c[W - 3], c[W - 1] = 16, x, len(chunk), k, 0xfffffffd
            c[W - 2] = lists[j + 1] if j + 1 < len(lists) else 0
            for i, q in enumerate(chunk):
                c[T + 5 - i] = q
            put(x, c)
    b = [0] * W
    b[0], b[3], b[W - 1], b[W - 50] = 2, T, 1, 0xffffffff
    b[6:6 + T] = dirs[0][2]
    for i, q in enumerate(pages[:25]):
        b[W - 49 + i] = q
    b[W - 24] = exts[0] if exts else 0
    b[W - 23:W - 20] = b[W - 10:W - 7] = b[W - 7:W - 4] = [17000, 1, seed]
    name(b, b"Defrag%d" % (seed % 1000))
    put(root, b)
    for j, x in enumerate(exts):
        c = (pages[25 + (W - 1) * j:25 + (W - 1) * (j + 1)] + [0] * (W - 1))[:W - 1] + [exts[j + 1] if j + 1 < len(exts) else 0]
        d[x * bs:x * bs + bs] = struct.pack(fmt, *c)
    for i, q in enumerate(pages):
        w = [0] * W
        for j in range(bits):
            k = reserved + i * bits + j
            if k < total and not used[k]:
                w[1 + j // 32] |= 1 << (j % 32)
        w[0] = -sum(w) & 0xffffffff
        d[q * bs:q * bs + bs] = struct.pack(fmt, *w)
    d[:4] = b"DOS" + bytes([kind])
    open(path, "wb").write(d)
    return used.count(0)


if __name__ == "__main__":
    a = [int(x) for x in sys.argv[2:] if "=" not in x]
    print(sys.argv[1], make(sys.argv[1], *a, **{k.lower(): int(v) for k, v in (x.split("=") for x in sys.argv[2:] if "=" in x)}), "blocks free")
