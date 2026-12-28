#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""pfscheck.py VOLUME... - goes through a PFS3 volume and says what is wrong. check(bytes) -> (faults, {path: entry}). Judge for the tests of DiskRepair and DiskDefrag: shares no code with them.
Written from the format's description (pfs3disk.h of pfs3aio)."""
import struct
import sys

FILE, LFILE, DIR, LDIR, SOFT, ROLL = -3, -4, 2, 4, 3, -16
HARD, SPLIT, DIREXT, DELDIR, SIZEF, EXT, SUPER, SUPERDEL, EXTROV, LONGFN, LARGE = 1, 2, 4, 8, 16, 32, 128, 256, 512, 1024, 2048


class Vol:
    def __init__(s, d):
        s.d, s.f = d, []
        r = d[1024:1536]
        s.type, s.opt, s.stamp = struct.unpack(">3I", r[:12])
        s.name = r[21:21 + r[20]]
        s.last, s.first, s.rfree, s.rbs, s.cluster, s.free = struct.unpack(">3I2HI", r[52:72])
        s.deldir, s.size, s.ext = struct.unpack(">3I", r[80:92])
        s.idx = struct.unpack(">104I", r[96:512])
        s.rc = s.rbs // 512
        s.res, s.main, s.anodes = {}, {}, {}
        s.ab, s.nper = {}, (s.rbs - 16) // 12
        s.iper = s.rbs // 4 - 3

    def bad(s, *a):
        s.f.append(" ".join(str(x) for x in a))

    def rblock(s, k, ident, seq, what):
        if not s.first <= k <= s.last or (k - s.first) % s.rc:
            s.bad(what, "outside the reserved area:", k)
            return None
        if k in s.res:
            s.bad(what, k, "is also", s.res[k])
            return None
        s.res[k] = what
        b = s.d[k * 512:k * 512 + s.rbs]
        if b[:2] != ident:
            s.bad(what, k, "has the id", b[:2])
            return None
        if seq is not None and struct.unpack(">I", b[8:12])[0] != seq:
            s.bad(what, k, "has another number")
        return b

    def index(s):
        """anode blocks and bitmap blocks"""
        ibs = []
        if s.opt & SUPER:
            for i, k in enumerate(struct.unpack(">16I", s.x[64:128])):
                if k and (b := s.rblock(k, b"SB", i, "super index")):
                    ibs += [(i * s.iper + j, q) for j, q in enumerate(struct.unpack(">%dI" % s.iper, b[12:])) if q]
            maps = s.idx
        else:
            ibs, maps = [(i, q) for i, q in enumerate(s.idx[5:]) if q], s.idx[:5]
        for i, k in ibs:
            if b := s.rblock(k, b"IB", i, "anode index"):
                for j, q in enumerate(struct.unpack(">%dI" % s.iper, b[12:])):
                    if q and (a := s.rblock(q, b"AB", i * s.iper + j, "anode block")):
                        s.ab[i * s.iper + j] = a
        s.map = b""
        n = (s.size - s.last - 1 + s.iper * 32 - 1) // (s.iper * 32)
        for i, k in enumerate(maps):
            if k and (b := s.rblock(k, b"MI", i, "map index")):
                for j, q in enumerate(struct.unpack(">%dI" % s.iper, b[12:])):
                    if i * s.iper + j < n:
                        m = q and s.rblock(q, b"BM", i * s.iper + j, "map block")
                        s.map += m[12:] if m else bytes(s.rbs - 12)
                        if not q:
                            s.bad("map block", i * s.iper + j, "is missing")
        if len(s.map) != n * (s.rbs - 12):
            s.bad("the map is incomplete")

    def anode(s, n):
        q, o = (n >> 16, n & 0xffff) if s.opt & SPLIT else divmod(n, s.nper)
        if q not in s.ab or o >= s.nper:
            return None
        return struct.unpack(">3I", s.ab[q][16 + o * 12:28 + o * 12])

    def chain(s, n, what, take=True):
        out, seen = [], set()
        while n:
            a = s.anode(n)
            if a is None or n in seen or a == (0, 0, 0):
                s.bad(what, "anode", n, "missing, empty or a loop")
                break
            seen.add(n)
            if take:
                if n in s.anodes:
                    s.bad(what, "anode", n, "is also of", s.anodes[n])
                s.anodes[n] = what
            out.append(a)
            n = a[2]
        return out

    def entries(s, n, path, parent, out):
        ch = s.chain(n, path or "root")
        for a in ch:
            if a[0] != 1:
                s.bad(path, "directory anode of", a[0], "blocks")
            b = s.rblock(a[1], b"DB", None, "directory " + path)
            if b is None:
                continue
            own, me, up = struct.unpack(">3I", b[8:20])
            if me != n or up != parent:
                s.bad(path, "directory block of", me, "in", up, "expected", n, parent)
            at = 20
            while at < s.rbs and b[at]:
                e = b[at:at + b[at]]
                if at + b[at] > s.rbs or b[at] < 22 or b[at] & 1 or 18 + e[17] + 1 + e[18 + e[17]] > b[at]:
                    s.bad(path, "damaged entry at", a[1], at)
                    break
                x, flags, p = [0] * 11, struct.unpack(">H", e[-2:])[0] if s.opt & DIREXT else 0, b[at] - 2
                for i in range(11):
                    if flags >> i & 1:
                        p -= 2
                        x[i] = struct.unpack(">H", e[p:p + 2])[0]
                nm = e[18:18 + e[17]]
                c = 18 + e[17]
                o = dict(name=nm, type=struct.unpack("b", e[1:2])[0], anode=struct.unpack(">I", e[2:6])[0], size=struct.unpack(">I", e[6:10])[0] + (x[10] << 32 if s.opt & LARGE else 0),
                         date=struct.unpack(">3H", e[10:16]), prot=x[4] << 16 | x[5] | e[16], note=e[c + 1:c + 1 + e[c]], link=x[0] << 16 | x[1], dir=n)
                full = path + nm.decode("latin1")
                if any(q.lower() == full.lower() for q in out):
                    s.bad(full, "is there twice")
                if not nm or b"/" in nm or b":" in nm:
                    s.bad(full, "is no name")
                out[full] = o
                if o["type"] == DIR:
                    s.entries(o["anode"], full + "/", n, out)
                elif o["type"] in (FILE, SOFT, ROLL):
                    data = b""
                    for q in (ch2 := s.chain(o["anode"], full)):
                        if q[0] and not (s.last < q[1] and q[1] + q[0] <= s.size):
                            s.bad(full, "blocks outside", q)
                            continue
                        for z in range(q[1], q[1] + q[0]):
                            if z in s.main:
                                s.bad(full, "block", z, "is also of", s.main[z])
                                break
                            s.main[z] = full
                        data += s.d[q[1] * 512:(q[1] + q[0]) * 512]
                    if sum(q[0] for q in ch2) != (o["size"] + 511) // 512:
                        s.bad(full, "size", o["size"], "in", sum(q[0] for q in ch2), "blocks")
                    o["data"], o["pieces"] = data[:o["size"]], pieces(ch2)
                at += b[at]

    def links(s, out):
        """a link's anode: directory of the target, directory of the link, next link of the target"""
        for p, o in out.items():
            if o["type"] in (LFILE, LDIR):
                a = s.anode(o["anode"])
                t = [q for q, v in out.items() if v["anode"] == o["link"] and v["dir"] == (a or (0,))[0] and v["type"] not in (LFILE, LDIR)]
                if not a or not t or a[1] != o["dir"]:
                    s.bad(p, "hard link to nothing")
                    continue
                if o["anode"] in s.anodes:
                    s.bad(p, "link anode is also of", s.anodes[o["anode"]])
                s.anodes[o["anode"]] = p
                n, k = out[t[0]]["link"], 0
                while n and n != o["anode"] and k < 1000:
                    n, k = (s.anode(n) or (0, 0, 0))[2], k + 1
                if n != o["anode"]:
                    s.bad(p, "is not in the list of links of", t[0])
            elif o["link"]:
                n, k = o["link"], 0
                while n and k < 1000:
                    if not any(v["anode"] == n and v["type"] in (LFILE, LDIR) and v["link"] == o["anode"] for v in out.values()):
                        s.bad(p, "has a link that is not there")
                        break
                    n, k = (s.anode(n) or (0, 0, 0))[2], k + 1

    def bits(s):
        rb = s.d[1536:1024 + s.cluster * 512]
        if rb[:2] != b"BM":
            s.bad("no map of the reserved area")
            return
        free, wrong = 0, [0, 0]
        for i, k in enumerate(range(s.first, s.last + 1, s.rc)):
            bit = rb[12 + (i >> 3)] >> (7 - (i & 7)) & 1
            free += bit
            if bit == (k in s.res):
                wrong[bit] += 1
        if wrong[1]:
            s.bad(wrong[1], "reserved blocks in use are marked as free")
        s.lostres = wrong[0]
        if free != s.rfree:
            s.bad("free reserved blocks: %d, counted %d" % (s.rfree, free))
        free, wrong = 0, [0, 0]
        for i, k in enumerate(range(s.last + 1, s.size)):
            if i >> 3 >= len(s.map):
                break
            bit = s.map[i >> 3] >> (7 - (i & 7)) & 1
            free += bit
            if bit == (k in s.main):
                wrong[bit] += 1
        if wrong[1]:
            s.bad(wrong[1], "blocks in use are marked as free")
        s.lost = wrong[0]
        if free != s.free:
            s.bad("free blocks: %d, counted %d" % (s.free, free))

    def run(s):
        out = {}
        if s.d[:3] != b"PFS" or s.type >> 8 != 0x504653:
            return ["no PFS volume"], out
        s.x = s.rblock(s.ext, b"EX", None, "extension") if s.opt & EXT else bytes(s.rbs)
        if s.x is None:
            return s.f, out
        for i in range(s.cluster // s.rc):
            s.res[s.first + i * s.rc] = "root"
        s.index()
        s.entries(5, "", 0, out)
        s.links(out)
        if s.opt & SUPERDEL:
            n = struct.unpack(">H", s.x[54:56])[0]
            for i, k in enumerate(struct.unpack(">32I", s.x[144:272])[:n]):
                b = s.rblock(k, b"DD", i, "deleted files")
                for j in range(31) if b else ():
                    e = b[32 + j * 32:64 + j * 32]
                    a = struct.unpack(">I", e[:4])[0]
                    while a and a not in s.anodes and s.anode(a):
                        s.anodes[a] = "deleted"
                        a = s.anode(a)[2]
        s.bits()
        loose = sum(1 for q in s.ab for o in range(s.nper) if s.anode(n := q << 16 | o if s.opt & SPLIT else q * s.nper + o) != (0, 0, 0) and n not in s.anodes and n > 4)
        s.loose = loose
        return s.f, out


def pieces(ch):
    n, end = 0, None
    for c, b, _ in ch:
        if c:
            n += b != end
            end = b + c
    return n


def check(d):
    v = Vol(d)
    try:
        f, out = v.run()
    except (IndexError, struct.error) as e:
        f, out = v.f + ["damaged: %r" % e], {}
    return f, out


if __name__ == "__main__":
    for p in sys.argv[1:]:
        d = open(p, "rb").read()
        v = Vol(d)
        f, out = v.run()
        fl = [o for o in out.values() if "data" in o]
        print("%s: %r options %x, %d entries, %d files in %d pieces, lost blocks %d, reserved %d, anodes %d; %s" % (p, v.name, v.opt, len(out), len(fl), sum(o["pieces"] for o in fl), v.lost, v.lostres, v.loose, f[:8] or "whole"))
