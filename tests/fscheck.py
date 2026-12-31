#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""fscheck.py IMAGE... - is an OFS/FFS disk (DOS\\0 to DOS\\7, blocks of 512 bytes to 32 KB) in order? Written from the published disk format, independent of src/filesystem.
Checks every block that belongs to the tree: type, own number, checksum, parent, place in the hash chain, file tables, OFS data headers, links in both directions, directory cache
against headers, and the bitmap against all that. check(bytes) gives (faults, {path: description}); bs: the size of a block, else what the root says."""
import struct
import sys


def up(c, intl):
    return c - 32 if 97 <= c <= 122 or intl and 224 <= c <= 254 and c != 247 else c


def size(d, reserved=2):
    """the size of a block as the root in the middle has it; 512 if there is none"""
    for s in range(9, 16):
        bs = 1 << s
        k = (reserved + len(d) // bs - 1) // 2 * bs
        x = d[k:k + bs]
        if len(x) == bs and struct.unpack(">4I", x[:16])[0::3] == (2, bs // 4 - 56) and x[-4:] == b"\0\0\0\1":
            return bs
    return 512


def check(d, reserved=2, bs=None):
    bs = bs or size(d, reserved)
    W = bs // 4                 # long words; the fields behind the table count from the end: -50 the map's flag, -48 protection ...
    T, bits, fmt = W - 56, (W - 1) * 32, ">%dI" % W
    bad, tree, n = [], {}, len(d) // bs
    root = (reserved + n - 1) // 2
    kind = d[3]
    ffs, intl, cached, longn = kind & 1, kind >= 2, kind in (4, 5), kind >= 6
    if d[:3] != b"DOS" or kind > 7:
        return ["not a DOS disk"], tree
    L = lambda k: struct.unpack(fmt, d[k * bs:k * bs + bs]) if 0 <= k < n else (0,) * W
    used = {}
    s32 = lambda v: v - (1 << 32) if v >> 31 else v

    def use(k, who):
        if not reserved <= k < n:
            bad.append("%s: block %d is outside" % (who, k))
            return False
        if k in used:
            bad.append("block %d belongs to %s and %s" % (k, used[k], who))
            return False
        used[k] = who
        return True

    def okay(k, typ, who):
        b = L(k)
        if b[0] != typ or k != root and b[1] != k or sum(b) & 0xffffffff:
            bad.append("%s: block %d type %d own %d sum %x" % (who, k, b[0], b[1], sum(b) & 0xffffffff))
            return None
        return b

    def bstr(k, off):
        p = k * bs + off
        return d[p + 1:p + 1 + d[p]]

    def nameof(k):
        """with long names name and comment share 112 bytes"""
        return bstr(k, bs - 184 if longn else bs - 80)

    def info(k, b, t):
        if longn:
            nm = nameof(k)
            cm = bstr(k, bs - 183 + len(nm))
            if len(nm) + len(cm) > 110:
                bad.append("block %d: name of %d and comment of %d do not fit" % (k, len(nm), len(cm)))
            if b[W - 18]:
                if use(b[W - 18], "comment of %d" % k):
                    c = okay(b[W - 18], 64, "comment of %d" % k)
                    if c and c[2] != k:
                        bad.append("comment block %d says it belongs to %d" % (b[W - 18], c[2]))
                    cm = bstr(b[W - 18], 24)
            return dict(key=k, type=t, size=b[W - 47] if t < 0 else 0, prot=b[W - 48], owner=b[W - 49], comment=cm, date=b[W - 15:W - 12], links=b[W - 10], real=b[W - 11], name=nm)
        return dict(key=k, type=t, size=b[W - 47] if t < 0 else 0, prot=b[W - 48], owner=b[W - 49], comment=bstr(k, bs - 184), date=b[W - 23:W - 20], links=b[W - 10], real=b[W - 11], name=bstr(k, bs - 80))

    def file(k, b, who):
        size, blocks, cur, cb = b[W - 47], [], k, b
        while True:
            cnt = cb[2]
            if cnt > T:
                bad.append("%s: %d entries in block %d" % (who, cnt, cur))
                break
            blocks += [cb[T + 5 - i] for i in range(cnt)]
            if cb[W - 2] and cnt != T:
                bad.append("%s: list goes on after %d entries" % (who, cnt))
            if any(cb[T + 5 - i] for i in range(cnt, T)):
                bad.append("%s: entries behind the count in %d" % (who, cur))
            nxt = cb[W - 2]
            if not nxt:
                break
            if not use(nxt, who + " (list)"):
                break
            cb = okay(nxt, 16, who)
            if not cb:
                break
            if cb[W - 3] != k or s32(cb[W - 1]) != -3:
                bad.append("%s: list %d says parent %d type %d" % (who, nxt, cb[W - 3], s32(cb[W - 1])))
            cur = nxt
        per = bs if ffs else bs - 24
        if len(blocks) != (size + per - 1) // per:
            bad.append("%s: %d bytes in %d blocks" % (who, size, len(blocks)))
        data = []
        for i, q in enumerate(blocks):
            use(q, who + " (data)")
            if ffs:
                data.append(d[q * bs:q * bs + bs])
            else:
                x = okay(q, 8, who) if False else L(q)
                want = (8, k, i + 1, min(per, size - i * per), blocks[i + 1] if i + 1 < len(blocks) else 0)
                if x[:5] != want or sum(x) & 0xffffffff:
                    bad.append("%s: data block %d has %s, not %s, sum %x" % (who, q, x[:5], want, sum(x) & 0xffffffff))
                data.append(d[q * bs + 24:q * bs + bs])
        if not ffs and blocks and b[4] != blocks[0]:
            bad.append("%s: first data %d, not %d" % (who, b[4], blocks[0]))
        return b"".join(data)[:size]

    links, objs = [], {}
    todo = [(root, "")]
    use(root, "root")
    r = okay(root, 2, "root")
    if not r:
        return bad, tree
    if s32(r[W - 1]) != 1 or r[3] != T:
        bad.append("root: type %d table %d" % (s32(r[W - 1]), r[3]))
    while todo:
        k, path = todo.pop()
        b, seen = L(k), {}
        for slot in range(T):
            q, last = b[6 + slot], 0
            while q:
                if not use(q, "entry of " + (path or "root")):
                    break
                e = okay(q, 2, "entry of " + (path or "root"))
                if not e:
                    break
                name = nameof(q)
                p = path + "/" + name.decode("latin1")
                h = len(name)
                for c in name:
                    h = (h * 13 + up(c, intl)) & 0x7ff
                if h % T != slot:
                    bad.append("%s: in chain %d, not %d" % (p, slot, h % T))
                if q < last:
                    bad.append("%s: chain not in order" % p)
                last = q
                if e[W - 3] != k:
                    bad.append("%s: parent %d, not %d" % (p, e[W - 3], k))
                key = bytes(up(c, intl) for c in name)
                if key in seen or not name or len(name) > (106 if longn else 30):
                    bad.append("%s: name twice or bad" % p)
                seen[key] = q
                t = s32(e[W - 1])
                x = tree[p] = objs[q] = info(q, e, t)
                x["path"] = p
                if t == 2:
                    todo.append((q, p))
                elif t == -3:
                    x["data"] = file(q, e, p)
                elif t in (-4, 4):
                    links.append(q)
                elif t == 3:
                    x["to"] = d[q * bs + 24:q * bs + bs - 200].split(b"\0")[0]
                else:
                    bad.append("%s: type %d" % (p, t))
                q = e[W - 4]
        if cached:
            q, recs = b[W - 2], {}
            while q:
                if not use(q, "cache of " + (path or "root")):
                    break
                c = okay(q, 33, "cache of " + (path or "root"))
                if not c:
                    break
                if c[2] != k:
                    bad.append("%s: cache block %d says parent %d" % (path, q, c[2]))
                a = 24
                for i in range(c[3]):
                    z = d[q * bs + a:q * bs + bs]
                    if len(z) < 26:
                        bad.append("%s: cache block %d too full" % (path, q))
                        break
                    ky, sz, pr, ow, da, mi, ti, ty, nl = struct.unpack(">IIIIHHHbB", z[:24])
                    nm = z[24:24 + nl]
                    cm = z[25 + nl:25 + nl + z[24 + nl]]
                    if ky in recs:
                        bad.append("%s: %d twice in the cache" % (path, ky))
                    recs[ky] = (sz, pr, ow, da, mi, ti, ty, nm, cm)
                    a += (25 + nl + len(cm) + 1) & ~1
                q = c[4]
            if not b[W - 2]:
                bad.append("%s: no cache" % (path or "root"))
            for ky in set(recs) | set(seen.values()):
                if ky not in recs or ky not in seen.values():
                    bad.append("%s: block %d is only in the %s" % (path or "root", ky, "cache" if ky in recs else "drawer"))
                    continue
                o = objs[ky]
                want = (o["size"], o["prot"], o["owner"]) + tuple(o["date"]) + (o["type"], o["name"], o["comment"])
                if recs[ky] != want:
                    bad.append("%s: cache has %s" % (o["path"], [(i, x, y) for i, (x, y) in enumerate(zip(recs[ky], want)) if x != y]))
    back = {}
    for q, o in objs.items():
        if o["type"] in (-3, 2) and o["links"]:
            k, c = o["links"], 0
            while k and c < 500:
                back[k] = q
                if k not in objs or objs[k]["type"] not in (-4, 4) or objs[k]["real"] != q:
                    bad.append("%s: link chain has block %d" % (o["path"], k))
                    break
                k, c = objs[k]["links"], c + 1
    for k in links:
        if back.get(k) != objs[k]["real"]:
            bad.append("%s: link to %d, which does not know it" % (objs[k]["path"], objs[k]["real"]))
    free, pages, ext = bytearray(n + 32), [x for x in r[W - 49:W - 24]], r[W - 24]
    need = -(-(n - reserved) // bits)
    while len(pages) < need and ext:
        use(ext, "bitmap list")
        x = L(ext)
        pages += x[:W - 1]
        ext = x[W - 1]
    for i in range(need):
        use(pages[i], "bitmap")
        x = L(pages[i])
        if sum(x) & 0xffffffff:
            bad.append("bitmap block %d: sum" % pages[i])
        for j in range(W - 1):
            k, w = reserved + i * bits + j * 32, x[1 + j]
            if k < n and w == 0xffffffff:
                free[k:k + 32] = b"\1" * 32
            elif k < n and w:
                free[k:k + 32] = bytes(w >> m & 1 for m in range(32))
    if bs > 512:                # 3.1 makes one more than needed with 16 KB, three with 32 KB
        for k in [x for x in pages[need:25] if x]:
            use(k, "bitmap, not needed")
            if sum(L(k)) & 0xffffffff:
                bad.append("bitmap block %d, not needed: sum" % k)
    if r[W - 50] != 0xffffffff:
        bad.append("bitmap not valid: %x" % r[W - 50])
    both = sorted(k for k in used if free[k])
    lost = sorted(k for k in range(reserved, n) if not free[k] and k not in used)
    if both:
        bad.append("%d used blocks are free in the bitmap: %s %s" % (len(both), both[:6], used[both[0]]))
    if lost:
        bad.append("%d blocks lost: %s" % (len(lost), lost[:6]))
    tree[""] = dict(name=bstr(root, bs - 80), type=1, blocks=len(used))
    return bad, tree


if __name__ == "__main__":
    rc = 0
    for f in sys.argv[1:]:
        bad, tree = check(open(f, "rb").read())
        print("%s: %d entries, %s blocks, %d faults" % (f, len(tree) - 1, tree.get("", {}).get("blocks"), len(bad)))
        for x in bad[:20]:
            print("   " + x)
        rc |= bool(bad)
    sys.exit(rc)
