#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""fscheck.py IMAGE... - is an OFS/FFS disk (DOS\\0 to DOS\\7, 512 byte blocks) in order? Written from the published disk format, independent of src/filesystem.
Checks every block that belongs to the tree: type, own number, checksum, parent, place in the hash chain, file tables, OFS data headers, links in both directions, directory cache
against headers, and the bitmap against all that. check(bytes) gives (faults, {path: description})."""
import struct
import sys


def up(c, intl):
    return c - 32 if 97 <= c <= 122 or intl and 224 <= c <= 254 and c != 247 else c


def check(d, reserved=2):
    bad, tree, n = [], {}, len(d) // 512
    root = (reserved + n - 1) // 2
    kind = d[3]
    ffs, intl, cached, longn = kind & 1, kind >= 2, kind in (4, 5), kind >= 6
    if d[:3] != b"DOS" or kind > 7:
        return ["not a DOS disk"], tree
    L = lambda k: struct.unpack(">128I", d[k * 512:k * 512 + 512]) if 0 <= k < n else (0,) * 128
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
        p = k * 512 + off
        return d[p + 1:p + 1 + d[p]]

    def nameof(k):
        """with long names name and comment share 112 bytes"""
        return bstr(k, 328 if longn else 432)

    def info(k, b, t):
        if longn:
            nm = nameof(k)
            cm = bstr(k, 329 + len(nm))
            if len(nm) + len(cm) > 110:
                bad.append("block %d: name of %d and comment of %d do not fit" % (k, len(nm), len(cm)))
            if b[110]:
                if use(b[110], "comment of %d" % k):
                    c = okay(b[110], 64, "comment of %d" % k)
                    if c and c[2] != k:
                        bad.append("comment block %d says it belongs to %d" % (b[110], c[2]))
                    cm = bstr(b[110], 24)
            return dict(key=k, type=t, size=b[81] if t < 0 else 0, prot=b[80], owner=b[79], comment=cm, date=b[113:116], links=b[118], real=b[117], name=nm)
        return dict(key=k, type=t, size=b[81] if t < 0 else 0, prot=b[80], owner=b[79], comment=bstr(k, 328), date=b[105:108], links=b[118], real=b[117], name=bstr(k, 432))

    def file(k, b, who):
        size, blocks, cur, cb = b[81], [], k, b
        while True:
            cnt = cb[2]
            if cnt > 72:
                bad.append("%s: %d entries in block %d" % (who, cnt, cur))
                break
            blocks += [cb[77 - i] for i in range(cnt)]
            if cb[126] and cnt != 72:
                bad.append("%s: list goes on after %d entries" % (who, cnt))
            if any(cb[77 - i] for i in range(cnt, 72)):
                bad.append("%s: entries behind the count in %d" % (who, cur))
            nxt = cb[126]
            if not nxt:
                break
            if not use(nxt, who + " (list)"):
                break
            cb = okay(nxt, 16, who)
            if not cb:
                break
            if cb[125] != k or s32(cb[127]) != -3:
                bad.append("%s: list %d says parent %d type %d" % (who, nxt, cb[125], s32(cb[127])))
            cur = nxt
        per = 512 if ffs else 488
        if len(blocks) != (size + per - 1) // per:
            bad.append("%s: %d bytes in %d blocks" % (who, size, len(blocks)))
        data = []
        for i, q in enumerate(blocks):
            use(q, who + " (data)")
            if ffs:
                data.append(d[q * 512:q * 512 + 512])
            else:
                x = okay(q, 8, who) if False else L(q)
                want = (8, k, i + 1, min(488, size - i * 488), blocks[i + 1] if i + 1 < len(blocks) else 0)
                if x[:5] != want or sum(x) & 0xffffffff:
                    bad.append("%s: data block %d has %s, not %s, sum %x" % (who, q, x[:5], want, sum(x) & 0xffffffff))
                data.append(d[q * 512 + 24:q * 512 + 512])
        if not ffs and blocks and b[4] != blocks[0]:
            bad.append("%s: first data %d, not %d" % (who, b[4], blocks[0]))
        return b"".join(data)[:size]

    links, objs = [], {}
    todo = [(root, "")]
    use(root, "root")
    r = okay(root, 2, "root")
    if not r:
        return bad, tree
    if s32(r[127]) != 1 or r[3] != 72:
        bad.append("root: type %d table %d" % (s32(r[127]), r[3]))
    while todo:
        k, path = todo.pop()
        b, seen = L(k), {}
        for slot in range(72):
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
                if h % 72 != slot:
                    bad.append("%s: in chain %d, not %d" % (p, slot, h % 72))
                if q < last:
                    bad.append("%s: chain not in order" % p)
                last = q
                if e[125] != k:
                    bad.append("%s: parent %d, not %d" % (p, e[125], k))
                key = bytes(up(c, intl) for c in name)
                if key in seen or not name or len(name) > (106 if longn else 30):
                    bad.append("%s: name twice or bad" % p)
                seen[key] = q
                t = s32(e[127])
                x = tree[p] = objs[q] = info(q, e, t)
                x["path"] = p
                if t == 2:
                    todo.append((q, p))
                elif t == -3:
                    x["data"] = file(q, e, p)
                elif t in (-4, 4):
                    links.append(q)
                elif t == 3:
                    x["to"] = d[q * 512 + 24:q * 512 + 312].split(b"\0")[0]
                else:
                    bad.append("%s: type %d" % (p, t))
                q = e[124]
        if cached:
            q, recs = b[126], {}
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
                    z = d[q * 512 + a:q * 512 + 512]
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
            if not b[126]:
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
    free, pages, ext = bytearray(n + 32), [x for x in r[79:104]], r[104]
    need = -(-(n - reserved) // 4064)
    while len(pages) < need and ext:
        use(ext, "bitmap list")
        x = L(ext)
        pages += x[:127]
        ext = x[127]
    for i in range(need):
        use(pages[i], "bitmap")
        x = L(pages[i])
        if sum(x) & 0xffffffff:
            bad.append("bitmap block %d: sum" % pages[i])
        for j in range(127):
            k, w = reserved + i * 4064 + j * 32, x[1 + j]
            if k < n and w == 0xffffffff:
                free[k:k + 32] = b"\1" * 32
            elif k < n and w:
                free[k:k + 32] = bytes(w >> m & 1 for m in range(32))
    if r[78] != 0xffffffff:
        bad.append("bitmap not valid: %x" % r[78])
    both = sorted(k for k in used if free[k])
    lost = sorted(k for k in range(reserved, n) if not free[k] and k not in used)
    if both:
        bad.append("%d used blocks are free in the bitmap: %s %s" % (len(both), both[:6], used[both[0]]))
    if lost:
        bad.append("%d blocks lost: %s" % (len(lost), lost[:6]))
    tree[""] = dict(name=bstr(root, 432), type=1, blocks=len(used))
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
