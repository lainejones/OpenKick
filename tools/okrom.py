#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""okrom.py - take a Kickstart ROM apart and build one from modules.

  okrom.py split   IN.rom DIR              modules + layout.txt (3.1 ROMs in tools/kickroms.py)
  okrom.py build   LAYOUT OUT.rom [options]
  okrom.py check   IN.rom                  header, footer, checksum, ROMTags
  okrom.py scan    LAYOUT                  references that would break if a module moved
  okrom.py diff    A.rom B.rom

build options:
  --swap NAME=FILE   use FILE (one-hunk Amiga executable) for module NAME
  --add NAME=FILE    one more module, in the 256 KB half with more room (implies --pack)
  --drop NAME        leave module NAME out
  --pack             close the gaps instead of using the offsets in the layout
  --up NAME          move module NAME to the upper 256 KB half (implies --pack)
  --shuffle SEED     mix the module order inside each 256 KB half (implies --pack)

NAME is the module's name in layout.txt; the part before the first _ is enough
if only one module has it.

A layout is plain text: 'rom BASE SIZE' and 'mod OFFSET FILE' lines, in hex.
Input ROMs are only ever read. Module files taken out of a ROM are somebody
else's copyright: keep them out of the repository.
"""
import argparse
import os
import random
import struct
import sys

HALF = 0x40000
FOOTER = 24
SPLIT_HDR = 8                       # $1111 / JMP at the 256 KB border


def die(msg):
    sys.exit("okrom: " + msg)


def be32(d, o):
    return struct.unpack_from(">I", d, o)[0]


# ---------------------------------------------------------------- hunk files

def hunk_write(path, data, relocs):
    data = bytes(data) + b"\0" * (-len(data) % 4)
    n = len(data) // 4
    out = [0x3F3, 0, 1, 0, 0, n, 0x3E9, n]
    b = struct.pack(">8I", *out) + data
    if relocs:
        b += struct.pack(">3I", 0x3EC, len(relocs), 0)
        b += struct.pack(">%dI" % len(relocs), *sorted(relocs)) + struct.pack(">I", 0)
    b += struct.pack(">I", 0x3F2)
    with open(path, "wb") as f:
        f.write(b)


def hunk_read(path):
    """-> (data, relocs) of a linked file with exactly one hunk"""
    d = open(path, "rb").read()
    if len(d) < 24 or be32(d, 0) != 0x3F3:
        die("%s: not an Amiga executable" % path)
    if be32(d, 4) != 0:
        die("%s: resident library names in the header" % path)
    if be32(d, 8) != 1:
        die("%s: %d hunks - a ROM module must be one CODE hunk without BSS" % (path, be32(d, 8)))
    size = (be32(d, 20) & 0x3FFFFFFF) * 4
    p, data, relocs = 24, None, []
    while p < len(d):
        t = be32(d, p) & 0x3FFFFFFF
        p += 4
        if t in (0x3E9, 0x3EA):                     # CODE, DATA
            n = be32(d, p) * 4
            data = d[p + 4:p + 4 + n]
            p += 4 + n
        elif t == 0x3EC:                            # RELOC32
            while True:
                n = be32(d, p)
                p += 4
                if not n:
                    break
                if be32(d, p) != 0:
                    die("%s: relocation to another hunk" % path)
                relocs += struct.unpack_from(">%dI" % n, d, p + 4)
                p += 4 + 4 * n
        elif t in (0x3F7, 0x3FC):                   # DREL32 / RELOC32SHORT
            start = p
            while True:
                n = struct.unpack_from(">H", d, p)[0]
                p += 2
                if not n:
                    break
                if struct.unpack_from(">H", d, p)[0] != 0:
                    die("%s: relocation to another hunk" % path)
                relocs += struct.unpack_from(">%dH" % n, d, p + 2)
                p += 2 + 2 * n
            p += (p - start) % 4
        elif t == 0x3F0:                            # SYMBOL
            while be32(d, p):
                p += 4 * (be32(d, p) & 0xFFFFFF) + 8
            p += 4
        elif t == 0x3F1:                            # DEBUG
            p += 4 + 4 * be32(d, p)
        elif t == 0x3F2:
            break
        else:
            die("%s: hunk type $%x is not supported" % (path, t))
    if data is None:
        die("%s: no code" % path)
    if size > len(data):
        die("%s: has %d bytes of BSS - a ROM module cannot have any" % (path, size - len(data)))
    for r in relocs:
        if r + 4 > len(data) or be32(data, r) > len(data):
            die("%s: bad relocation at $%x" % (path, r))
    return data, sorted(relocs)


# ---------------------------------------------------------------- ROM images

def checksum(d):
    """the long at size-24 that makes the whole image sum to $FFFFFFFF"""
    total = 0
    skip = (len(d) - FOOTER) // 4
    for i, v in enumerate(struct.unpack(">%dI" % (len(d) // 4), d)):
        if i != skip:
            total += v
            if total > 0xFFFFFFFF:
                total -= 0xFFFFFFFF
    return 0xFFFFFFFF - total


def footer(d):
    n = len(d)
    struct.pack_into(">I", d, n - 20, n)
    for i in range(8):
        struct.pack_into(">H", d, n - 16 + 2 * i, 0x18 + i)
    struct.pack_into(">I", d, n - 24, 0)
    struct.pack_into(">I", d, n - 24, checksum(d))


def cstr(d, o):
    if not 0 <= o < len(d):
        return None
    return d[o:d.index(b"\0", o)].decode("latin1").strip()


def tags(d, base):
    """ROMTags, found the way exec does it: match word, own address, skip to rt_EndSkip"""
    o = 0
    while o < len(d) - 26:
        if d[o] == 0x4A and d[o + 1] == 0xFC and be32(d, o + 2) == base + o:
            end, fl, ver, typ, pri, name, ids, init = struct.unpack_from(">IBBBbIII", d, o + 6)
            yield dict(at=o, end=end - base, flags=fl, ver=ver, pri=pri,
                       name=cstr(d, name - base), id=cstr(d, ids - base), init=init)
            if o < end - base <= len(d):
                o = (end - base) & ~1
                continue
        o += 2


def problems(d, base):
    out = []
    if len(d) not in (0x40000, 0x80000):
        out.append("size is %d" % len(d))
    if d[:2] not in (b"\x11\x11", b"\x11\x14") or d[2:4] != b"\x4e\xf9":
        out.append("no ROM header")
    if be32(d, len(d) - 20) != len(d):
        out.append("size field")
    if be32(d, len(d) - 24) != checksum(d):
        out.append("checksum is $%08x, should be $%08x" % (be32(d, len(d) - 24), checksum(d)))
    if len(d) == 0x80000 and d[HALF:HALF + 4] != b"\x11\x11\x4e\xf9":
        out.append("no header at the 256 KB border")
    for t in tags(d, base):
        if not t["at"] < t["end"] <= len(d):
            out.append("ROMTag $%06x: rt_EndSkip" % t["at"])
        if not t["name"]:
            out.append("ROMTag $%06x: no name" % t["at"])
    return out


# ---------------------------------------------------------------- layouts

def layout_read(path):
    base = size = None
    mods = []
    for no, line in enumerate(open(path, encoding="latin1"), 1):
        w = line.split("#", 1)[0].split(None, 2)
        if not w:
            continue
        if w[0] == "rom" and len(w) == 3:
            base, size = int(w[1], 16), int(w[2], 16)
        elif w[0] == "mod" and len(w) == 3:
            f = w[2].strip()
            mods.append([int(w[1], 16), f, os.path.join(os.path.dirname(path), f)])
        else:
            die("%s:%d: cannot read this line" % (path, no))
    if base is None or not mods:
        die("%s: no 'rom' line or no modules" % path)
    return base, size, mods


def pick(mods, name):
    hit = [m for m in mods if m[1] == name] or [m for m in mods if m[1].split("_", 1)[0] == name]
    if len(hit) != 1:
        die("%d modules match '%s'" % (len(hit), name))
    return hit[0]


# ---------------------------------------------------------------- commands

def addresses(code, at):
    """places in a module's code (which lies at the address 'at') that hold an address inside the module itself. The start of the ROM as a
    plain number is none: exec asks for it"""
    end = at + len(code)
    return [o for o in range(0, len(code) - 3, 2) if at <= be32(code, o) <= end and be32(code, o) != 0x1000000 - 0x80000]


def split_rom(d):
    """a 3.1 image -> (its entry in kickroms.py, [[offset, name, data, relocations]])"""
    import kickroms
    k = kickroms.find(d)
    items = []
    for off, end, name, *no in k["mods"]:
        data = bytearray(d[off:end])
        rel = [o for o in addresses(data, k["base"] + off) if o not in no]
        for o in rel:
            struct.pack_into(">I", data, o, be32(data, o) - k["base"] - off)
        items.append([off, name, bytes(data), rel])
    return k, items


def cmd_split(a):
    import kickroms
    d = kickroms.plain(open(a.rom, "rb").read())
    k, items = split_rom(d)
    os.makedirs(a.dir, exist_ok=True)
    lines = ["# %s, taken apart by okrom.py" % k["title"], "rom %06x %06x" % (k["base"], len(d))]
    for off, name, data, rel in items:
        hunk_write(os.path.join(a.dir, name), data, rel)
        lines.append("mod %06x %s" % (off, name))
    with open(os.path.join(a.dir, "layout.txt"), "w", encoding="latin1", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("%s: %d modules, %d relocations -> %s" % (k["title"], len(items), sum(len(i[3]) for i in items), a.dir))


def room(items, up=(), down=(), size=0x80000):
    """bytes left in each 256 KB half (one number for a 256 KB image)"""
    if size != 0x80000:
        return [size - FOOTER - sum((len(i[2]) + 3) & ~3 for i in items)]
    left = [HALF, size - FOOTER - HALF - SPLIT_HDR]
    for i in items:
        left[i[1] in up or i[0] >= HALF and i[1] not in down] -= (len(i[2]) + 3) & ~3
    return left


NEAR = 256              # the 68060 fetches ahead: past the end of the ROM nobody answers, each time a bus timeout


def place_new(items, new, size, up=(), down=()):
    """modules that no 3.1 ROM has: into the half with more room, one after the other (gives them their offsets)"""
    new = list(new)
    for n in list(new):
        it = next(i for i in items if i[1] == n)
        left = [HALF, size - FOOTER - HALF]
        for i in items:
            if i[1] not in new:
                left[i[1] in up or i[0] >= HALF and i[1] not in down] -= (len(i[2]) + 3) & ~3
        it[0] = HALF - 1 if size == 0x80000 and left[0] > left[1] else size - FOOTER
        new.remove(n)


def assemble(base, size, items, up=(), down=(), pack=False, shuffle=None):
    """[[offset, name, data, relocations]] -> (image, [(offset, end, name)] as they lie). Stops with a message if something does not fit."""
    limit, two = size - FOOTER, size == 0x80000

    def upper(i):
        return i[1] in up or i[0] >= HALF and i[1] not in down

    items = [list(i) for i in items]
    if pack or up or down or shuffle is not None:
        halves = [[i for i in items if not upper(i)], [i for i in items if upper(i)]]
        if shuffle is not None:
            rnd = random.Random(shuffle)
            first = halves[0][:1]                   # exec brings the ROM header: it stays at 0
            for h in (0, 1):
                rest = halves[h][len(first) if h == 0 else 0:]
                rnd.shuffle(rest)
                halves[h] = (first if h == 0 else []) + rest
        pos = 0
        for h in halves:
            if h is halves[1] and two:
                pos = HALF + SPLIT_HDR
            for i in h:
                i[0] = pos
                pos += (len(i[2]) + 3) & ~3

    d = bytearray(b"\xff" * size)
    if two:
        struct.pack_into(">HHI", d, HALF, 0x1111, 0x4EF9, base + 2)
    end, last, where = 0, "start", []
    for off, name, data, rel in sorted(items, key=lambda i: i[:2]):
        if off < end:
            die("%s at $%06x overlaps %s, which ends at $%06x" % (name, off, last, end))
        if two and off < HALF + SPLIT_HDR and off + len(data) > HALF:
            die("%s at $%06x runs over the 256 KB border" % (name, off))
        if off + len(data) > limit:
            die("%s ends at $%06x, %d bytes too far" % (name, off + len(data), off + len(data) - limit))
        b = bytearray(data)
        for r in rel:
            struct.pack_into(">I", b, r, be32(b, r) + base + off)
        d[off:off + len(b)] = b
        end, last = off + len(b), name
        where.append((off, end, name))
    footer(d)
    bad = problems(d, base)
    if bad:
        die("the image is not right: " + "; ".join(bad))
    return d, where


def cmd_build(a):
    base, size, mods = layout_read(a.layout)
    for n in a.drop:
        mods.remove(pick(mods, n))
    swapped = set()
    for s in a.swap:
        n, _, f = s.partition("=")
        m = pick(mods, n)
        m[2] = f
        swapped.add(m[1])
    for s in a.add:
        n, _, f = s.partition("=")
        mods.append([mods[-1][0] + 1, n, f])        # behind the last one
        swapped.add(n)
    items = [[off, name, *hunk_read(path)] for off, name, path in mods]
    up = {pick(mods, n)[1] for n in a.up}
    down = {pick(mods, n)[1] for n in a.down}
    if (up or down) and size != 0x80000:
        die("--up, --down: this ROM has only one half")
    place_new(items, [x.partition("=")[0] for x in a.add], size, up, down)
    d, where = assemble(base, size, items, up, down, a.pack or bool(a.add), a.shuffle)
    for off, end, name in where:
        if a.verbose or name in swapped:
            print("  %06x-%06x %s%s" % (off, end, name, "  (ours)" if name in swapped else ""))
    with open(a.out, "wb") as f:
        f.write(d)
    if base + size == 0x1000000 and size - where[-1][1] < NEAR and where[-1][2] in swapped:
        print("  note: %s ends %d bytes before $1000000. Code there that runs often is very slow on a 68060 until the MMU is on (docs/input.md): let another module be the last"
              % (where[-1][2], size - where[-1][1]))
    used = sum(end - off for off, end, _ in where)
    print("%s: %d modules, %d bytes used, %d free, checksum $%08x"
          % (a.out, len(items), used, size - FOOTER - used - (SPLIT_HDR if size == 0x80000 else 0), be32(d, size - 24)))


def cmd_check(a):
    d = open(a.rom, "rb").read()
    base = 0x1000000 - len(d)
    for t in tags(d, base):
        print("%06x-%06x pri %4d v%-3d fl %02x  %-24s %s"
              % (t["at"], t["end"], t["pri"], t["ver"], t["flags"], t["name"], t["id"]))
    bad = problems(d, base)
    print("OK" if not bad else "BAD: " + "; ".join(bad))
    return 10 if bad else 0


def cmd_scan(a):
    base, size, mods = layout_read(a.layout)
    n = 0
    for off, name, path in mods:
        for text in suspicious(name, *hunk_read(path), base + off):
            print(text)
            n += 1
    print("%d suspicious places" % n)


def suspicious(name, data, rel, at, starts=None, ours=False):
    """longs that look like an address inside their own module (it lies at the address 'at') but have no relocation, and jumps that leave it.
    starts: where instructions begin, if that is known; else every word may be one
    ours: the linker said where all the addresses are; half of one instruction and the start of the next is none"""
    covered = set()
    for r in rel:
        covered.update(range(r - 3, r + 4))
    def distance(o):
        """is this word how far a bcc.w jumps? Then the long is not an address: it is half of one instruction and the start of the next"""
        w = struct.unpack_from(">H", data, o - 2)[0] if o >= 2 else 0
        return starts is not None and w & 0xF0FF == 0x6000 and o - 2 in starts and o + 2 in starts and o + struct.unpack_from(">h", data, o)[0] in starts

    for o in range(0, len(data) - 3, 2):
        v = be32(data, o)
        if o not in covered and not distance(o) and not (ours and o not in starts and o + 2 in starts) and at <= v <= at + len(data):
            yield "%-30s +%05x  $%08x  %s" % (name, o, v, data[max(0, o - 6):o + 8].hex())
    for o in range(0, len(data) - 3, 2):            # bsr.w bra.w jsr/jmp/lea/pea (d16,pc) that leave the module
        w = struct.unpack_from(">H", data, o)[0]
        if (w in (0x6100, 0x6000, 0x4EBA, 0x4EFA, 0x487A) or w & 0xF1FF == 0x41FA) and (starts is None or o in starts):
            t = o + 2 + struct.unpack_from(">h", data, o + 2)[0]
            if not 0 <= t <= len(data):
                yield ("%-30s +%05x  %04x to %+06x, module is %05x long  %s"
                       % (name, o, w, t, len(data), data[max(0, o - 6):o + 6].hex()))


def cmd_diff(a):
    x, y = open(a.a, "rb").read(), open(a.b, "rb").read()
    if x == y:
        print("identical (%d bytes)" % len(x))
        return 0
    if len(x) != len(y):
        print("sizes differ: %d and %d" % (len(x), len(y)))
        return 5
    o = [i for i in range(len(x)) if x[i] != y[i]]
    print("%d bytes differ, first at $%06x, last at $%06x" % (len(o), o[0], o[-1]))
    return 5


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = p.add_subparsers(dest="cmd", required=True)
    q = s.add_parser("split"); q.add_argument("rom"); q.add_argument("dir")
    q = s.add_parser("build"); q.add_argument("layout"); q.add_argument("out")
    q.add_argument("--swap", action="append", default=[]); q.add_argument("--drop", action="append", default=[])
    q.add_argument("--add", action="append", default=[])
    q.add_argument("--pack", action="store_true"); q.add_argument("--shuffle", type=int)
    q.add_argument("--up", action="append", default=[])
    q.add_argument("--down", action="append", default=[], metavar="NAME", help="the other way: from the second half to the first")
    q.add_argument("-v", "--verbose", action="store_true")
    q = s.add_parser("check"); q.add_argument("rom")
    q = s.add_parser("scan"); q.add_argument("layout")
    q = s.add_parser("diff"); q.add_argument("a"); q.add_argument("b")
    a = p.parse_args()
    return globals()["cmd_" + a.cmd](a) or 0


if __name__ == "__main__":
    sys.exit(main())
