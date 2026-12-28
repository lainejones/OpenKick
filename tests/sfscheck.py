#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""sfscheck.py VOLUME... - goes through an SFS volume and says what is wrong. check(bytes) -> (faults, {path: entry}). Judge for the tests of DiskRepair and DiskDefrag: shares no code with them.
Written from the format's description (fs/*.h in SFS.lha)."""
import struct
import sys

LINK, HLINK, DIRB = 64, 32, 128
ADM = (b"ADMC", b"OBJC", b"HTAB", b"NDC ", b"BNDC", b"TROK", b"SLNK", b"TRFA")


def up(c):
    return c - 32 if 97 <= c <= 122 or 224 <= c <= 254 and c != 247 else c


def hash16(n, case):
    h = len(n)
    for c in n:
        h = (h * 13 + (c if case else up(c))) & 0xffff
    return h


class Vol:
    def __init__(s, d):
        s.d, s.f, s.used, s.adm = d, [], {}, {}
        s.r = d[:128]
        s.bs = struct.unpack(">I", s.r[52:56])[0]
        s.total = struct.unpack(">I", s.r[48:52])[0]
        s.bits = s.r[20]
        s.bm, s.ad, s.oc, s.ex, s.on = struct.unpack(">5I", s.r[96:116])

    def bad(s, *a):
        s.f.append(" ".join(str(x) for x in a))

    def block(s, k, ident, what, admin=True):
        if not 0 < k < s.total:
            s.bad(what, "outside:", k)
            return None
        b = s.d[k * s.bs:(k + 1) * s.bs]
        if b[:4] != ident or struct.unpack(">I", b[8:12])[0] != k:
            s.bad(what, k, "is", b[:4])
            return None
        if sum(struct.unpack(">%dI" % (s.bs // 4), b)) + 1 & 0xffffffff:
            s.bad(what, k, "has a wrong checksum")
        if admin:
            if k in s.adm:
                s.bad(what, k, "is also", s.adm[k])
                return None
            s.adm[k] = what
        return b

    def mark(s, a, n, what):
        for k in range(a, a + n):
            if k in s.used or not 0 <= k < s.total:
                s.bad(what, "block", k, "is outside or also of", s.used.get(k))
                return
            s.used[k] = what

    def nodes(s, k, first, per):
        b = s.block(k, b"NDC ", "node block")
        if b is None:
            return
        n, w = struct.unpack(">2I", b[12:20])
        if n != first or per and w != per:
            s.bad("node block", k, "begins with", n, w, "expected", first, per)
        if w == 1:
            for i in range((s.bs - 20) // 10):
                data, nx, h = struct.unpack(">2IH", b[20 + i * 10:30 + i * 10])
                if data:
                    s.node[first + i] = (data, nx, h)
        else:
            m = (s.bs - 20) // 4
            leaf = (s.bs - 20) // 10
            sub = 1 if w == leaf else w // m
            for i, q in enumerate(struct.unpack(">%dI" % m, b[20:20 + m * 4])):
                if q:
                    s.nodes(q >> s.shift, first + i * w, sub)

    def tree(s, k, low):
        b = s.block(k, b"BNDC", "extent block")
        if b is None:
            return
        n, leaf, size = struct.unpack(">HBB", b[12:16])
        last = -1
        for i in range(n):
            e = b[16 + i * size:16 + (i + 1) * size]
            key = struct.unpack(">I", e[:4])[0]
            if key <= last or i == 0 and leaf and key < low:
                s.bad("extent block", k, "is not in order")
            last = key
            if leaf:
                s.ext[key] = struct.unpack(">2IH", e[4:14])
            else:
                s.tree(struct.unpack(">I", e[4:8])[0], key)

    def drawer(s, k, me, path, out):
        prev, names, real = 0, {}, {}
        while k:
            b = s.block(k, b"OBJC", "directory " + path)
            if b is None:
                break
            parent, nx, pv = struct.unpack(">3I", b[12:24])
            if parent != me or pv != prev:
                s.bad(path, "directory block", k, "belongs to", parent, "after", pv, "expected", me, prev)
            at = 24
            while at < s.bs - 27 and b[at + 25]:
                e = at + 25
                z = b.index(b"\0", e)
                y = b.index(b"\0", z + 1)
                nm, bits = b[e:z], b[at + 24]
                node, prot, a1, a2, date = struct.unpack(">5I", b[at + 4:at + 24])
                o = dict(name=nm, note=b[z + 1:y], node=node, prot=prot, date=date, bits=bits, type=3 if bits & LINK else 2 if bits & DIRB else -3)
                full = path + nm.decode("latin1") if me else ""
                if s.node.get(node, (0,))[0] != k:
                    s.bad(full, "node", node, "leads to", s.node.get(node), "not to", k)
                if node in s.seen:
                    s.bad(full, "node", node, "is there twice")
                s.seen.add(node)
                if nm.upper() in names:
                    s.bad(full, "is there twice")
                names[nm.upper()] = node
                real[node] = nm
                out[full] = o
                if bits & DIRB and not bits & LINK:
                    sub = s.drawer(a2, node, full + "/" if me else "", out) if a2 else {}
                    if a1:
                        s.hashes(a1, node, sub, full)
                elif bits & LINK:
                    s.block(a1, b"SLNK", "soft link " + full)
                else:
                    o["size"], data, q, last, n, end = a2, [], a1, node | 1 << 31, 0, None
                    while q:
                        if q not in s.ext or q in s.taken:
                            s.bad(full, "extent", q, "missing or taken")
                            break
                        s.taken.add(q)
                        nxt, pv2, ln = s.ext[q]
                        if pv2 != last or not ln:
                            s.bad(full, "extent", q, "comes after %x, expected %x" % (pv2, last))
                        s.mark(q, ln, full)
                        n += q != end
                        end = q + ln
                        data.append(s.d[q * s.bs:(q + ln) * s.bs])
                        last, q = q, nxt
                    data = b"".join(data)
                    if (a2 + s.bs - 1) // s.bs != len(data) // s.bs:
                        s.bad(full, a2, "bytes in", len(data) // s.bs, "blocks")
                    o["data"], o["pieces"] = data[:a2], n
                at = y + 1 + (y + 1 & 1)
            prev, k = k, nx
        return real

    def hashes(s, k, me, names, path):
        b = s.block(k, b"HTAB", "hash table of " + path)
        if b is None:
            return
        if struct.unpack(">I", b[12:16])[0] != me:
            s.bad("hash table of", path, "belongs to another drawer")
        t, found = struct.unpack(">%dI" % ((s.bs - 16) // 4), b[16:]), set()
        want = names
        for i, n in enumerate(t):
            c = 0
            while n and c < 100000:
                c += 1
                if n not in want or n in found:
                    s.bad(path, "hash chain", i, "leads to node", n)
                    break
                found.add(n)
                h = s.node[n][2]
                if h != hash16(want[n], s.bits & 128):
                    s.bad(path, "node", n, "has another hash number")
                if h % len(t) != i:
                    s.bad(path, "node", n, "in the wrong hash chain")
                n = s.node[n][1]
        if len(found) != len(want):
            s.bad(path, len(want) - len(found), "entries cannot be found by name")

    def run(s):
        out = {}
        if s.d[:4] not in (b"SFS\0", b"SFS\2") or s.bs not in (512, 1024, 2048, 4096, 8192, 16384, 32768):
            return ["no SFS volume"], out
        s.shift = s.bs.bit_length() - 1 - 5
        s.node, s.ext, s.seen, s.taken = {}, {}, set(), set()
        for k in (0, s.total - 1):
            b = s.d[k * s.bs:(k + 1) * s.bs]
            if b[:4] != s.d[:4] or struct.unpack(">I", b[8:12])[0] != k or sum(struct.unpack(">%dI" % (s.bs // 4), b)) + 1 & 0xffffffff or b[96:116] != s.r[96:116]:
                s.bad("root block", k, "is damaged")
        per = (s.bs - 12) * 8
        nmap = (s.total + per - 1) // per
        s.mark(0, 2, "start")
        s.mark(s.total - 1, 1, "end")
        s.mark(s.bm, nmap, "map")
        k, prev, inuse = s.ad, 0, set()
        while k:
            b = s.block(k, b"ADMC", "admin space list")
            if b is None:
                break
            nx, pv, bits = struct.unpack(">2IB", b[12:21])
            if pv != prev:
                s.bad("admin space list", k, "after", pv)
            for i in range((s.bs - 24) // 8):
                sp, m = struct.unpack(">2I", b[24 + i * 8:32 + i * 8])
                if not sp:
                    break
                s.mark(sp, 32, "admin space")
                inuse |= {sp + j for j in range(32) if m >> (31 - j) & 1}
            prev, k = k, nx
        s.nodes(s.on, 1, 0)
        s.tree(s.ex, 0)
        s.drawer(s.oc, 0, "", out)
        b = s.d[(s.oc + 0) * s.bs:(s.oc + 1) * s.bs]
        root = s.d[(s.oc + 1) * s.bs - 36:(s.oc + 1) * s.bs]
        s.dels, s.delb, s.free = struct.unpack(">3I", root[:12])
        for k in range(s.total):
            if k in inuse and k not in s.adm and s.d[k * s.bs:k * s.bs + 4] in (b"TROK", b"TRFA"):
                s.adm[k] = "transaction"
                if s.d[k * s.bs:k * s.bs + 4] == b"TRFA":
                    s.bad("a transaction is not finished")
        if x := inuse - set(s.adm):
            s.bad(len(x), "admin blocks in use that belong to nothing", sorted(x)[:5])
        if x := set(s.adm) - inuse:
            s.bad(len(x), "admin blocks are marked as free", [(k, s.adm[k]) for k in sorted(x)[:5]])
        if x := set(s.ext) - s.taken:
            s.bad(len(x), "extents of no file")
        if x := set(s.node) - s.seen:
            x = {q for q in x if s.node[q][0] != 0xffffffff}
            if x:
                s.bad(len(x), "nodes of nothing", sorted(x)[:5])
        free = wrong = lost = 0
        for i in range(nmap):
            b = s.block(s.bm + i, b"BTMP", "map block", False)
            if b is None:
                continue
            for j in range(per):
                k = i * per + j
                bit = b[12 + (j >> 3)] >> (7 - (j & 7)) & 1
                if k >= s.total:
                    if bit:
                        s.bad("the map goes over the end")
                        break
                    continue
                free += bit
                wrong += bit and k in s.used
                lost += not bit and k not in s.used
        if wrong:
            s.bad(wrong, "blocks in use are marked as free")
        if lost:
            s.bad(lost, "free blocks are marked as in use")
        if free != s.free:
            s.bad("free blocks: %d, counted %d" % (s.free, free))
        out.pop("", None)
        return s.f, out


def check(d):
    v = Vol(d)
    try:
        f, out = v.run()
    except (IndexError, ValueError, struct.error, RecursionError, KeyError) as e:
        f, out = v.f + ["damaged: %r" % e], {}
    return f, out


if __name__ == "__main__":
    for p in sys.argv[1:]:
        v = Vol(open(p, "rb").read())
        f, out = v.run()
        fl = [o for o in out.values() if "data" in o]
        print("%s: blocks of %d, bits %x, %d entries, %d files in %d pieces; %s" % (p, v.bs, v.bits, len(out), len(fl), sum(o["pieces"] for o in fl), f[:8] or "whole"))
