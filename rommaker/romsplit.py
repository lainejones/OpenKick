#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""romsplit.py - open any Amiga ROM image and take it apart into modules, also one that nobody has seen before.

  romsplit.py show  FILE [FILE2]           what it is, and its modules
  romsplit.py compare FILE FILE            which modules differ
  romsplit.py split FILE [FILE2] DRAWER    every module as a file, and layout.txt to build it again (tools/okrom.py build)

FILE may be plain, byte-swapped, twice in one file, one of the two chips' files (the other is looked for, or give both), 1 MB with two ROMs in it,
or encrypted by Amiga Forever if your rom.key lies next to it.

How the modules are found:
- the ROMTags say by themselves at which address the image lies: each holds its own address;
- a module that is in modtable.json (no part of it, only its name, length and a check sum of it) is taken as that says;
- else the border between two modules is where the fewest jumps and addresses cross it. That is worked out, not known: 'sure' says so.
Bytes between modules are kept as they are, so the parts together are always the whole image.
"""
import bisect
import json
import os
import re
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "tools")]
import okrom

be32 = okrom.be32
KB = 1024
KNOWN, WORKED_OUT, UNSURE = "known", "worked out", "unsure"


class RomError(Exception):
    pass


# ---------------------------------------------------------------- the image as the CPU sees it

def swab(d):
    b = bytearray(d)
    b[0::2], b[1::2] = d[1::2], d[0::2]
    return bytes(b)


def once(d):
    """a file with the same thing twice (or four times) in it"""
    while len(d) >= 16 * KB and len(d) % 2 == 0 and d[:len(d) // 2] == d[len(d) // 2:]:
        d = d[:len(d) // 2]
    return d


def interleave(hi, lo):
    b = bytearray(2 * len(hi))
    b[0::4], b[1::4], b[2::4], b[3::4] = hi[0::2], hi[1::2], lo[0::2], lo[1::2]
    return bytes(b)


def find_tags(d, start=0, end=None):
    """[(offset, address it says it has)] of everything that can be a ROMTag"""
    out, end = [], len(d) if end is None else end
    i = d.find(b"\x4a\xfc", start, end)
    while i >= 0:
        if not i & 1 and i + 26 <= end:
            a = be32(d, i + 2)
            if not a & 1 and i <= a < 0x1000000:
                out.append((i, a))
        i = d.find(b"\x4a\xfc", i + 1, end)
    return out


def score(d):
    """how many ROMTags agree with each other about the address"""
    votes = {}
    for i, a in find_tags(d):
        votes[a - i] = votes.get(a - i, 0) + 1
    good = sum(n for b, n in votes.items() if n > 1 or b & 0xFFFF == 0)
    head = d[:4] in (b"\x11\x11\x4e\xf9", b"\x11\x14\x4e\xf9", b"\x11\x16\x4e\xf9")
    return 2 * good + head


def decrypt(d, path):
    key = None
    folder = os.path.dirname(os.path.abspath(path))
    for f in os.listdir(folder):
        if f.lower() == "rom.key":
            key = open(os.path.join(folder, f), "rb").read()
    if not key:
        raise RomError("this ROM file is encrypted (Amiga Forever). Put your rom.key into the same folder")
    d = d[11:]
    return bytes((int.from_bytes(d, "big") ^ int.from_bytes((key * (len(d) // len(key) + 1))[:len(d)], "big")).to_bytes(len(d), "big"))


def read_file(path):
    n = os.path.getsize(path)
    if not 8 * KB <= n <= 4096 * KB:
        raise RomError("%s: %d bytes, that is no ROM image" % (os.path.basename(path), n))
    d = open(path, "rb").read()
    if d[:11] == b"AMIROMTYPE1":
        return decrypt(d, path), ["decrypted with rom.key"]
    return d, []


def chips(a, b):
    """two chips' contents -> (the best way to put them together, its score, what was done)"""
    a, b = once(a), once(b)
    if len(a) != len(b) or len(a) % 2:
        return b"", 0, []
    best = (b"", 0, [])
    for hi, lo, order in ((a, b, "the first file is the high chip"), (b, a, "the second file is the high chip")):
        for swap in (0, 1):
            d = interleave(swab(hi) if swap else hi, swab(lo) if swap else lo)
            s = score(d)
            if s > best[1]:
                best = d, s, ["two chips put together", order] + ["bytes exchanged"] * swap
    return best


PAIRS = [("hi", "lo"), ("high", "low"), ("u6a", "u6b"), ("u175", "u176"), ("u181", "u180"), ("rom0", "rom1"), ("even", "odd"), ("391773", "391774")]


def partner(path):
    """the other chip's file next to this one"""
    folder, name = os.path.split(os.path.abspath(path))
    here = {f.lower(): f for f in os.listdir(folder)}
    for x, y in PAIRS:
        for p, q in ((x, y), (y, x)):
            for m in re.finditer(r"(?<![a-z0-9])%s(?![a-z0-9])" % p, name.lower()):
                f = here.get(name.lower()[:m.start()] + q + name.lower()[m.end():])
                if f and f.lower() != name.lower():
                    return os.path.join(folder, f)
    return None


def load(path, second=None):
    """-> (image, [what was done to the file])"""
    d, did = read_file(path)
    if second:
        e, _ = read_file(second)
        d, s, how = chips(d, e)
        if s < 2:
            raise RomError("these two files do not make a ROM together")
        return d, did + how
    best = (score(d), d, [])
    if len(d) % 2 == 0 and score(swab(d)) > best[0]:
        best = (score(swab(d)), swab(d), ["bytes exchanged"])
    if best[0] < 2:
        other = partner(path)
        if other:
            e, s, how = chips(d, read_file(other)[0])
            if s >= 2:
                return e, did + ["with " + os.path.basename(other)] + how
        raise RomError("no Amiga ROM modules in this file." + (
            " It looks like one of two chips: open both files together" if d[:4] in (b"\x11\x14\x00\xf8", b"\x14\x11\xf8\x00", b"\x11\x11\x00\xfc", b"\x11\x11\xfc\x00")
            or d[:2] in (b"\x4e\xf9", b"\xf9\x4e") and d[2:4] in (b"\x00\xd2", b"\xd2\x00") else ""))
    _, d, how = best
    votes = [b - i for i, b in find_tags(d)]
    at = max(set(votes), key=votes.count)
    if at & 0xFFFF == 0xFFF8:                                   # a file for KickIt and the like
        d, how = d[8:], how + ["8 bytes in front of the image left out"]
    one = once(d)
    if len(one) < len(d):
        how.append("%d times the same in the file, one taken" % (len(d) // len(one)))
    return one, did + how


def parts(d):
    """[(start, end, address)]: a file can hold more than one ROM (Kickstart and extended ROM)"""
    step = 256 * KB if len(d) > 256 * KB else len(d)
    out = []
    for s in range(0, len(d), step):
        e = min(s + step, len(d))
        votes = {}
        for i, a in find_tags(d, s, e):
            votes[a - i] = votes.get(a - i, 0) + 1
        base = max(votes, key=lambda b: (votes[b], b & 0xFFFF == 0)) + s if votes else None
        if out and (base is None or out[-1][2] is not None and base - s == out[-1][2] - out[-1][0]):
            out[-1][1] = e
        elif out and out[-1][2] is None:
            out[-1][1:] = [e, base - (s - out[-1][0])]
        else:
            out.append([s, e, base])
    return [(s, e, b) for s, e, b in out if b is not None]


# ---------------------------------------------------------------- modules

def clean(s):
    return re.sub(r"\s+", " ", "".join(c if 32 <= ord(c) < 127 or ord(c) > 160 else " " for c in s or "")).strip()


def tags(d, base):
    """the ROMTags as exec finds them, but not stopping at a wrong rt_EndSkip"""
    out = []
    for i, a in find_tags(d):
        if a != base + i:
            continue
        end, fl, ver, typ, pri, name, ids, init = struct.unpack_from(">IBBBbIII", d, i + 6)
        text = [clean(okrom.cstr(d, p - base)[:120]) if 0 <= p - base < len(d) and d.find(b"\0", p - base) >= 0 else "" for p in (name, ids)]
        if out and i < out[-1]["at"] + 26:
            continue
        out.append(dict(at=i, end=end - base, flags=fl, ver=ver, type=typ, pri=pri, name=text[0], id=text[1], init=init - base, text=name - base))
    return out


def digest(data, rel, at):
    """of a module, the same wherever it lies"""
    b = bytearray(data)
    for o in rel:
        struct.pack_into(">I", b, o, (be32(b, o) - at) & 0xFFFFFFFF)
    return "%08x" % zlib.crc32(b)


def number(data, o, at):
    """is the long at o, that looks like an address in this module, the middle of an instruction and what follows it?"""
    if o < 2 or o >= 4 and at <= be32(data, o - 4) <= at + len(data):       # in a table of addresses
        return False
    w = data[o - 2] << 8 | data[o - 1]
    top, ea, to = w >> 12, w & 0x3F, w >> 6 & 7
    return (top == 6 and not w & 0xFF                                       # bcc.w
            or top == 1 and ea == 0x3C and to in (0, 2, 3, 4)               # move.b #x
            or top == 1 and to == 5                                         # move.b x,d(An)
            or top in (1, 2, 3) and 0x28 <= ea <= 0x2F and to < 5           # move d(An),x
            or top in (2, 3) and to == 5 and ea < 0x28                      # move Rn,d(An)
            or w & 0xF1F8 == 0x41E8 or w & 0xF1FF == 0x41FA)                # lea


def relocations(data, at, no=(), yes=()):
    if at < 0x10000:                                            # a card's ROM without an address of its own: any small number would look like one
        return sorted(yes)
    return sorted({o for o in okrom.addresses(data, at) if o not in no} | set(yes))


_table = None


def table():
    """{(name, id): [(length, place of the ROMTag, digest, no, yes)]}"""
    global _table
    if _table is None:
        _table = {}
        p = os.path.join(HERE, "modtable.json")
        if os.path.exists(p):
            for name, ids, *rest in json.load(open(p, encoding="utf-8"))["modules"]:
                _table.setdefault((name, ids), []).append(rest)
    return _table


def references(d, base):
    """[(place, target, weight)] of what looks like an address or a jump, in the order of the places"""
    n = len(d) & ~3
    words = struct.unpack(">%dH" % (n // 2), d[:n])
    tops = range(base >> 16, ((base + n - 1) >> 16) + 1)
    out = []
    for i in range(len(words) - 1):
        w = words[i]
        if w in tops:
            t = (w << 16 | words[i + 1]) - base
            b = words[i - 1] if i else 0                        # move.b #x,d(An) and the like: the $00xx is a number
            if 0 < t < n and b & 0xF03F != 0x103C and b & 0xF1C0 not in (0x1140, 0x1080, 0x10C0) and not (b & 0xC0 == 0 and b >> 8 in (2, 4, 6, 10, 12)):
                out.append((2 * i, t, 6))
        elif w in (0x4EBA, 0x4EFA, 0x487A, 0x6100, 0x6000) or w & 0xF1FF == 0x41FA or w & 0xF0FF == 0x6000:
            v = words[i + 1]
            t = 2 * i + 2 + (v - 0x10000 if v & 0x8000 else v)
            if 0 <= t < n and v and (not v & 1 or w == 0x487A or w & 0xF1FF == 0x41FA):
                out.append((2 * i, t, 1 if w & 0xF000 == 0x6000 and w != 0x6100 else 2))
    return out


def crossings(refs, lo, hi, first, last):
    """for every multiple of 4 from first to last: the weight of the references that cross it, only those from lo..hi to lo..hi.
    Farther ones between two modules are nearly always chance"""
    n = (last - first) // 4 + 1
    diff = [0] * (n + 1)
    for i in range(bisect.bisect_left(refs, (lo,)), bisect.bisect_left(refs, (hi,))):
        a, t, w = refs[i]
        if lo <= t < hi:
            if t < a:
                a, t = t, a + 2
            x, y = max((a - first) // 4 + 1, 0), min((t - first - 1) // 4, n - 1)       # an address right at the border does not cross it
            if x <= y:
                diff[x] += w
                diff[y + 1] -= w
    out, c = [], 0
    for x in diff[:n]:
        c += x
        out.append(c)
    return out


def filling(d, a, b):
    """is a..b nothing but one byte repeated"""
    return b > a and d.count(d[a:a + 1], a, b) == b - a and d[a] in (0, 0xFF)


def border(d, refs, t, u, far):
    """where the module of ROMTag t ends and that of the next one, u, begins -> (place, sure), or None: they are one module.
    far: how far to look behind u. Two rules hold in every ROM looked at: no module ends before the place its ROMTag names (rt_EndSkip), and
    between two modules there are hardly any jumps and addresses from one to the other"""
    top = u["at"] & ~3
    end = t["end"] if t["at"] + 26 <= t["end"] <= u["at"] + 2 else t["at"] + 26
    lo = min((end + 3) & ~3, top)
    if u["at"] - t["at"] <= 28:
        return None                                             # one behind the other: two ROMTags of one module
    c = crossings(refs, t["at"], far, lo, top)
    least = min(c)
    if t["end"] in (u["at"], u["at"] - 1, u["at"] - 2) and (max(t["init"], t["text"]) > u["at"] and t["init"] < len(d) or t["at"] <= u["init"] < u["at"] or t["at"] <= u["text"] < u["at"]):
        return None                                             # the first one ends where the second begins, but one points across the other
    # what the next module has an address of is its own
    named = {b for a, b, w in refs[bisect.bisect_left(refs, (lo,)):bisect.bisect_left(refs, (far,))] if w == 6 and lo <= b <= top and a >= b}
    if c[0] <= least + 1 and t["end"] == end:
        p = lo
        while p < top and p not in named and d[p:p + 4] == b"\0\0\0\0" and c[(p + 4 - lo) // 4] <= least + 1:
            p += 4
        if top - p <= 16 or c[-1] > least + 1:
            return p, top - p <= 16 or min(c[(p + 16 - lo) // 4:]) > least + 5
        # a piece nobody jumps to between the two: it is the first one's
    usual = sorted(crossings(refs, t["at"], far, (t["at"] + 29) & ~3, top))
    limit = least + max(1, usual[len(usual) // 2] // 16)
    j = len(c) - 1
    while c[j] > limit:                                         # the last quiet stretch
        j -= 1
    i = j
    while i and c[i - 1] <= limit:
        i -= 1
    quiet = min(c[i:j + 1])
    while c[j] > quiet + 1:
        j -= 1
    p = lo + 4 * j
    sure = quiet <= 2 and p == top
    if p == top and p - 4 >= lo and d[p - 4:p] == b"\x70\xff\x4e\x75":
        p -= 4                                                  # "return -1" for who starts the file from a shell: the next one's
    return p, sure


ENDS = {0x4E75, 0x4E73, 0x4E77, 0x4ED0, 0x4ED1, 0x4ED4, 0x4ED5, 0x4ED6}


def ended(d, p):
    """does the code before p end there: a return or a jump, so that p can only be reached by a jump of its own"""
    if p < 8:
        return False
    a, b, c = struct.unpack_from(">3H", d, p - 6)
    return c in ENDS or b in (0x6000, 0x4EFA, 0x4EED, 0x4EEE) or a == 0x4EF9 or c >> 8 == 0x60 and c & 255 not in (0, 255) or b == 0x4E75 and not c


def linked(d, mods):
    """[(i, j)]: modules that were linked as one piece, because one jumps into the other. Chance makes such jumps too, wherever data looks like code. A jump
    or call that lands right behind an end is hardly ever chance: never between modules known to be apart. One JMP or JSR is enough, of BRA and BSR it takes two"""
    first = [m["start"] for m in mods]
    n = {}
    for i, m in enumerate(mods):
        if not m["tags"]:
            continue
        for o in range(m["start"], m["end"] - 3, 2):
            if d[o] not in (0x4E, 0x60, 0x61):
                continue
            w, x = struct.unpack_from(">Hh", d, o)
            if w not in (0x4EFA, 0x4EBA, 0x6000, 0x6100) or x & 1:
                continue
            t = o + 2 + x
            if m["start"] <= t < m["end"] or not 0 < t < len(d) or not ended(d, t):
                continue
            j = bisect.bisect_right(first, t) - 1
            if mods[j]["tags"]:
                k = min(i, j), max(i, j)
                n[k] = n.get(k, 0) + (2 if d[o] == 0x4E else 1)
    return sorted(k for k, v in n.items() if v >= 2)


def join(mods, pairs):
    """linked modules become one with all between them. If too much lies between, or something that cannot move, they stay two that keep their places"""
    for i, j in pairs:
        between = mods[i + 1:j]
        if mods[i]["sure"] == mods[j]["sure"] == KNOWN:
            continue
        if any(m["tags"] == [] and m.get("group") is None for m in between) or sum(m["end"] - m["start"] for m in between) > 4 * KB:
            for a, b in ((i, j), (j, i)):
                mods[a].setdefault("pinned", []).append(mods[b]["tags"][0]["name"])
        else:
            group = min(m.get("group", k) for k, m in enumerate(mods[i:j + 1], i))
            for m in mods[i:j + 1]:
                m["group"] = group
    out = []
    for m in mods:
        if out and m.get("group") is not None and out[-1].get("group") == m["group"]:
            a = out[-1]
            if "sub" not in a:
                a["sub"] = [(a["start"], a["end"], a["no"], a["yes"])] if a["sure"] == KNOWN else []
            if m["sure"] == KNOWN:
                a["sub"].append((m["start"], m["end"], m["no"], m["yes"]))
            a["tags"] = a["tags"] + m["tags"]
            a["end"] = m["end"]
            a["sure"] = UNSURE if UNSURE in (a["sure"], m["sure"]) else WORKED_OUT
        else:
            out.append(m)
    return out


def modules(d, base, known=True):
    """-> [{start, end, name, id, tags, sure, rel}] of one ROM; what no module claims is an entry without a name's ROMTag"""
    tg = tags(d, base)
    size = len(d)
    found = []                                                  # known ones: (start, end, no, yes)
    if known:
        tab = table()
        for t in tg:
            if found and t["at"] < found[-1][1]:
                continue
            for length, tag, dig, no, yes in tab.get((t["name"], t["id"]), ()):
                s = t["at"] - tag
                if s < (found[-1][1] if found else 0) or s + length > size:
                    continue
                data = d[s:s + length]
                if digest(data, relocations(data, base + s, no, yes), base + s) == dig:
                    found.append((s, s + length, no, yes))
                    break
    refs = references(d, base)
    pre = [f[0] for f in found]

    def owner(p):
        i = bisect.bisect_right(pre, p) - 1
        return found[i] if i >= 0 and p < found[i][1] else None

    out = []
    for t in tg:
        f = owner(t["at"])
        if not f and out and out[-1]["sure"] != KNOWN and out[-1]["tags"][-1]["end"] > t["at"] and out[-1]["tags"][-1]["end"] <= size:
            out[-1]["tags"].append(dict(t, end=out[-1]["tags"][-1]["end"]))     # inside the one before: exec does not see it either
        elif f:
            if out and out[-1]["start"] == f[0]:
                out[-1]["tags"].append(t)
            else:
                out.append(dict(start=f[0], end=f[1], tags=[t], sure=KNOWN, no=f[2], yes=f[3]))
        else:
            out.append(dict(start=None, end=None, tags=[t], sure=WORKED_OUT, no=(), yes=()))
    # the borders of the others
    half = size // 2 if size == 512 * KB and d[size // 2:size // 2 + 4] == b"\x11\x11\x4e\xf9" else None
    foot = size - 24 if be32(d, size - 20) == size else size
    i = 0
    while i < len(out):
        m = out[i]
        prev = out[i - 1] if i else None
        if m["start"] is None:
            if prev is None:
                m["start"] = 0
            elif prev["sure"] == KNOWN:
                m["start"] = half if half and prev["end"] <= half <= m["tags"][0]["at"] else prev["end"]
            else:
                t, u = prev["tags"][-1], m["tags"][0]
                if half and t["at"] < half <= u["at"]:
                    where = half, True
                else:
                    where = border(d, refs, t, u, out[i + 1]["tags"][0]["at"] if i + 1 < len(out) else foot)
                if where is None:
                    prev["tags"].append(u)
                    del out[i]
                    continue
                p, sure = where
                prev["end"] = m["start"] = p
                if not sure:
                    prev["sure"] = m["sure"] = UNSURE
        elif prev and prev["end"] is None:
            prev["end"] = m["start"]
        i += 1
    if out and out[-1]["end"] is None:
        out[-1]["end"] = foot
    done, pos = [], 0
    for m in out:
        s, e = m["start"], min(m["end"], foot) if m["end"] else foot
        if half and s < half < e:
            e = half
        if half and s == half and m["tags"][0]["at"] >= half + 8:
            s = half + 8                                        # the jump at the middle of the ROM belongs to no module
        if m["sure"] != KNOWN and e in (foot, half):            # the filling at the end of the ROM is not the module's
            last = e
            while last - 4 > m["tags"][-1]["at"] + 26 and d[last - 4:last] == b"\xff" * 4:
                last -= 4
            e = last if e - last >= 16 else e
        m["start"], m["end"] = s, e
        if s > pos:
            done.append(dict(start=pos, end=s, tags=[], sure=KNOWN, no=(), yes=()))
        done.append(m)
        pos = e
    if pos < foot < size:
        done.append(dict(start=pos, end=foot, tags=[], sure=KNOWN, no=(), yes=()))
        pos = foot
    if pos < size:
        done.append(dict(start=pos, end=size, tags=[], sure=KNOWN, no=(), yes=()))
    done = join(done, linked(d, done))
    names = {}
    for m in done:
        s, e = m["start"], m["end"]
        data = d[s:e]
        if m["tags"]:
            t = m["tags"][0]
            m["name"], m["id"], m["ver"] = t["name"] or "module_%06x" % s, t["id"], t["ver"]
            if m["sure"] != KNOWN:
                sub = m.get("sub", ())                          # what is known in it stays as the table says
                m["yes"] = [o + a - s for a, b, no, yes in sub for o in yes]
                m["no"] = [o + a - s for a, b, no, yes in sub for o in no] + [
                    o for o in relocations(data, base + s) if number(data, o, base + s) and not any(a <= o + s < b for a, b, _, _ in sub)]
                last = -4
                for o in relocations(data, base + s, m["no"], m["yes"]):
                    if o < last + 4:                            # two cannot overlap
                        m["no"].append(o)
                    else:
                        last = o
            m["rel"] = relocations(data, base + s, m["no"], m["yes"])
        else:
            m["name"] = "filling" if filling(d, s, e) else "footer" if s >= foot else "header" if s == half else "data"
            m["id"], m["ver"], m["rel"] = "", None, []
        n = names[m["name"]] = names.get(m["name"], 0) + 1
        m["file"] = file_name(m) + ("" if n == 1 or m["tags"] and m["id"] else "_%d" % n)
    seen = {}
    for m in done:
        n = seen[m["file"].lower()] = seen.get(m["file"].lower(), 0) + 1
        if n > 1:
            m["file"] += "_%d" % n
    return done


def version(m):
    x = re.search(r"\b(\d{1,3}\.\d{1,4})\b", m["id"] or "", re.A)
    return x.group(1) if x else str(m["ver"]) if m["ver"] is not None else ""


def file_name(m):
    """28 letters at most and a number behind it: an Amiga's disk may cut what is longer than 30"""
    end = "_" + version(m) if m["tags"] else ""
    return re.sub(r"[^A-Za-z0-9._+-]", "_", m["name"])[:28 - len(end)] + end


class Rom:
    """a file taken apart: .image, .did, .parts = [{base, start, end, data, modules, version, problems}]"""

    def __init__(self, path, second=None, known=True):
        self.path = path
        self.image, self.did = load(path, second)
        self.parts = []
        for s, e, base in parts(self.image):
            d = self.image[s:e]
            p = dict(start=s, end=e, base=base, data=d, modules=modules(d, base, known))
            p["title"], p["problems"] = about(d, base, p["modules"])
            self.parts.append(p)
        if not self.parts:
            raise RomError("no Amiga ROM modules in this file")


def about(d, base, mods):
    """what kind of ROM, and what is wrong with its header and check sum"""
    names = {t["name"]: t for m in mods for t in m["tags"]}
    ver, rev = struct.unpack_from(">HH", d, 12)
    if b"AROS" in d and "exec.library" in names:
        title = "AROS"
    elif "exec.library" in names and base not in (0xE00000, 0xF00000):
        rel = {30: "1.0", 31: "1.1", 32: "1.1", 33: "1.2", 34: "1.3", 36: "2.0", 37: "2.04 / 2.05", 39: "3.0", 40: "3.1", 45: "3.X", 46: "3.1.4", 47: "3.2"}.get(ver)
        title = "Kickstart" + (" %d.%d" % (ver, rev) if 27 <= ver < 100 else ", no version in it") + (" (AmigaOS %s)" % rel if rel else "")
    elif base in (0xE00000, 0xF00000) and len(d) >= 256 * KB:
        title = "Extended ROM"
    else:
        title = "A card's ROM"
    title += ", %d KB " % (len(d) // KB) + ("at $%06X" % base if base else "without a fixed address")
    bad = []
    if len(d) in (256 * KB, 512 * KB) and d[2:4] == b"\x4e\xf9":
        if be32(d, len(d) - 20) != len(d):
            bad.append("no size at the end of the image")
        elif be32(d, len(d) - 24) != okrom.checksum(d):
            bad.append("the check sum is wrong ($%08X, it should be $%08X): damaged or changed" % (be32(d, len(d) - 24), okrom.checksum(d)))
    return title, bad


def loose(p, m):
    """a module as it would be at address 0"""
    b = bytearray(p["data"][m["start"]:m["end"]])
    for o in m["rel"]:
        struct.pack_into(">I", b, o, (be32(b, o) - p["base"] - m["start"]) & 0xFFFFFFFF)
    return bytes(b)


def save_module(p, m, path):
    """as an Amiga executable with one hunk, that LoadSeg() can load and every ROM builder can take"""
    okrom.hunk_write(path, loose(p, m), m["rel"])


def write(rom, drawer):
    """every module as a file with its relocations, a layout.txt for each ROM in the image"""
    done = []
    for i, p in enumerate(rom.parts):
        dest = os.path.join(drawer, "%06X" % p["base"]) if len(rom.parts) > 1 else drawer
        os.makedirs(dest, exist_ok=True)
        lines = ["# " + p["title"], "rom %06x %06x" % (p["base"], len(p["data"]))]
        for m in p["modules"]:
            if not m["tags"] and m["name"] != "data" and not (m["name"] == "filling" and p["data"][m["start"]] == 0):
                continue
            save_module(p, m, os.path.join(dest, m["file"]))
            lines.append("mod %06x %s" % (m["start"], m["file"]))
            done.append(m["file"])
        with open(os.path.join(dest, "layout.txt"), "w", encoding="latin1", newline="\n") as f:
            f.write("\n".join(lines) + "\n")
    return done


# ---------------------------------------------------------------- changing a ROM

def load_module(path):
    """an Amiga executable -> (data, places of the addresses), its hunks one behind the other"""
    d = open(path, "rb").read()
    name = os.path.basename(path)
    try:
        if be32(d, 0) != 0x3F3:
            raise RomError("%s is not an Amiga executable" % name)
        if be32(d, 4):
            raise RomError("%s: resident library names in the header" % name)
        count, first, last = be32(d, 8), be32(d, 12), be32(d, 16)
        if first or last + 1 != count or not 0 < count < 200:
            raise RomError("%s: an overlay file or damaged" % name)
        at, pos, sizes = [], 0, []
        for i in range(count):
            n = (be32(d, 20 + 4 * i) & 0x3FFFFFFF) * 4
            at.append(pos)
            sizes.append(n)
            pos += n
        if pos > 1 << 20:
            raise RomError("%s: too large for a ROM" % name)
        out, rel, p, h = bytearray(pos), [], 20 + 4 * count, 0
        while p < len(d) and h < count:
            t = be32(d, p) & 0x3FFFFFFF
            p += 4
            if t in (0x3E9, 0x3EA):
                n = be32(d, p) * 4
                if n > sizes[h]:
                    raise RomError("%s: damaged" % name)
                if n < sizes[h]:
                    raise RomError("%s: needs %d bytes of memory of its own (BSS), a ROM has none" % (name, sizes[h] - n))
                out[at[h]:at[h] + n] = d[p + 4:p + 4 + n]
                p += 4 + n
            elif t == 0x3EB:
                if be32(d, p):
                    raise RomError("%s: needs %d bytes of memory of its own (BSS), a ROM has none" % (name, be32(d, p) * 4))
                p += 4
            elif t in (0x3EC, 0x3F7, 0x3FC):
                w, f = (4, ">I") if t == 0x3EC else (2, ">H")
                start = p
                while True:
                    n = struct.unpack_from(f, d, p)[0]
                    p += w
                    if not n:
                        break
                    to = struct.unpack_from(f, d, p)[0]
                    p += w
                    for o in struct.unpack_from(">%d%s" % (n, f[1]), d, p):
                        q = at[h] + o
                        if to >= count or o + 4 > sizes[h]:
                            raise RomError("%s: damaged" % name)
                        struct.pack_into(">I", out, q, (be32(out, q) + at[to]) & 0xFFFFFFFF)
                        rel.append(q)
                    p += w * n
                p += (p - start) % 4
            elif t == 0x3F0:
                while be32(d, p):
                    p += 4 * (be32(d, p) & 0xFFFFFF) + 8
                p += 4
            elif t in (0x3F1, 0x3E8):
                p += 4 + 4 * be32(d, p)
            elif t == 0x3F2:
                h += 1
            else:
                raise RomError("%s: hunk type $%X cannot go into a ROM" % (name, t))
        if h < count:
            raise RomError("%s: the end is missing" % name)
    except struct.error:
        raise RomError("%s: damaged, or not an Amiga executable" % name)
    return bytes(out), sorted(set(rel))


def place(b, rel, at):
    b = bytearray(b)
    for o in rel:
        struct.pack_into(">I", b, o, (be32(b, o) + at) & 0xFFFFFFFF)
    return bytes(b)


class NoRoom(RomError):
    def __init__(self, spots, left, text):
        super().__init__(text)
        self.spots, self.left = spots, left                     # what has its place, and what has none


def no_ide(tg):
    """the A3000's Kickstart, by its ROMTags: its own disk port is SCSI. 2.04 to 3.2 have its bonus; before 37 no Amiga had IDE"""
    return any(t["name"].lower() == "a3000 bonus" or t["name"].lower() == "scsi.device" and t["id"].startswith("scsidisk 36.") for t in tg)


class Edit:
    """one ROM of the image with changes. What is not changed stays where it is, to the byte; only 'close' moves the others together"""

    def __init__(self, part):
        self.p = part
        self.reset()

    def reset(self):
        self.items = []
        for m in self.p["modules"]:
            keep = bool(m["tags"]) or m["name"] in ("data", "header", "footer") or m["name"] == "filling" and self.p["data"][m["start"]] == 0
            if keep:
                self.items.append(dict(m, code=loose(self.p, m), at=m["start"], state="", fixed=not m["tags"] or "pinned" in m))
        self.whole = len(self.items)

    @property
    def changed(self):
        return len(self.items) != self.whole or any(i["state"] for i in self.items)

    def take(self, path):
        code, rel = load_module(path)
        code += b"\0" * (-len(code) % 4)
        there = place(code, rel, 0x100000)                      # to see its ROMTags: they hold their own address
        tg = [t for t in tags(there, 0x100000)]
        if not tg:
            raise RomError("%s has no ROMTag: Kickstart would never start it" % os.path.basename(path))
        t = tg[0]
        if t["name"].lower() == "scsi.device" and t["id"].startswith("IDE") and no_ide([x for m in self.p["modules"] for x in m["tags"]]):
            raise RomError("%s is a driver for IDE, this ROM is for an Amiga with SCSI (A3000): it would lose its disks" % os.path.basename(path))
        return dict(code=code, rel=rel, tags=tg, name=t["name"] or os.path.basename(path), id=t["id"], ver=t["ver"], sure=KNOWN, start=None, at=None, fixed=False)

    def replace(self, item, path):
        new = self.take(path)
        new.update(state="replaced", old=item, want=item["at"])
        self.items[self.items.index(item)] = new
        return new

    def remove(self, item):
        self.items.remove(item)

    def add(self, path):
        new = self.take(path)
        new.update(state="added", want=None)
        self.items.append(new)
        return new

    def limits(self):
        """the stretches a module may lie in: up to the end of the image, not across its middle if there is a jump"""
        size = len(self.p["data"])
        top = size - 24 if any(i["name"] == "footer" for i in self.items) else size
        half = next((i["at"] for i in self.items if i["name"] == "header"), None)
        return [(0, half), (half + 8, top)] if half else [(0, top)]

    def room(self):
        """free bytes in each stretch"""
        out = []
        for a, b in self.limits():
            used = sum(len(i["code"]) for i in self.items if i["name"] not in ("header", "footer") and a <= (i["at"] if i["at"] is not None else i["want"] if i.get("want") is not None else -1) < b)
            out.append(b - a - used)
        return out

    def build(self, close=False):
        """-> (image, [(start, end, item)], [warnings]). close: move the modules together so that the free space is in one piece"""
        p, size = self.p, len(self.p["data"])
        base, warn = p["base"], []
        limits = self.limits()
        spots, new = [], []                                     # (start, end, item)
        for i in self.items:
            if i["at"] is None:
                new.append(i)
            else:
                spots.append((i["at"], i["at"] + len(i["code"]), i))
        if close:
            if not base:
                raise RomError("this ROM has no fixed address: its modules cannot be moved")
            moved = []
            for a, b in limits:
                pos = a
                for s, e, i in sorted((x for x in spots if a <= x[0] < b), key=lambda x: x[0]):
                    if i["fixed"]:
                        if s < pos:
                            raise RomError("no room in front of the data at $%06X" % (base + s))
                        pos = s
                    if pos != s and i["sure"] == UNSURE:
                        warn.append("%s was moved, and where it begins or ends is not sure" % i["name"])
                    moved.append((pos, pos + e - s, i))
                    pos += (e - s + 3) & ~3
            moved += [x for x in spots if x[2]["name"] in ("header", "footer")]
            spots = moved
        for i in sorted(new, key=lambda i: (i["want"] is None, -len(i["code"]))):       # replacements first, where the old one was if it fits there; then the largest
            n = len(i["code"])
            holes = []
            for a, b in limits:
                pos = a
                for s, e, _ in sorted((x for x in spots if a <= x[0] < b), key=lambda x: x[0]) + [(b, b, None)]:
                    if s - pos >= n:
                        holes.append((pos, s))
                    pos = max(pos, (e + 3) & ~3)
            if not holes:
                raise NoRoom(sorted(spots, key=lambda x: x[0]), [x for x in new if not any(x is y[2] for y in spots)], "no room for %s, %d bytes in one piece. Take another module out%s" % (i["name"], n, "" if close else ", or let the others move together"))
            old = i.get("want")
            hole = next((h for h in holes if old is not None and h[0] <= old and old + n <= h[1]), None)
            at = old if hole else min(holes, key=lambda h: h[1] - h[0])[0]
            spots.append((at, at + n, i))
        d = bytearray(b"\xff" * size)
        spots.sort(key=lambda x: x[0])
        for s, e, i in spots:
            d[s:e] = place(i["code"], i["rel"], base + s) if base else i["code"]
        if self.changed or close:
            if spots and spots[0][2]["tags"] and spots[0][2]["name"] != p["modules"][0]["name"] and p["modules"][0]["tags"]:
                raise RomError("%s must stay the first module: the ROM's start is in it" % p["modules"][0]["name"])
            names = {t["name"] for _, _, i in spots for t in i["tags"]}
            for i in self.items:
                for t in i.get("pinned", ()):
                    if not any(t == u["tags"][0]["name"] and "pinned" in u for u in self.items if u["tags"]):
                        warn.append("%s jumps straight into the old %s, which is not there any more" % (i["name"], t))
            for t in ("exec.library", "expansion.library", "dos.library", "graphics.library", "intuition.library"):
                if t in {u["name"] for m in p["modules"] for u in m["tags"]} and t not in names:
                    warn.append("without %s this Kickstart will hardly start" % t)
            if be32(p["data"], size - 20) == size:
                struct.pack_into(">I", d, size - 24, okrom.checksum(d))
            got = {t["at"] for t in tags(bytes(d), base)}
            for s, _, i in spots:
                for t in i["tags"]:
                    first = i["tags"][0]["at"] - (i["start"] or 0) if i["start"] is not None else i["tags"][0]["at"]
                    if s + first + t["at"] - i["tags"][0]["at"] not in got:
                        raise RomError("%s: its ROMTag got lost, nothing written" % i["name"])
        return bytes(d), spots, warn


WAYS = {"plain": "For an emulator, a KickSmash or SoftKick (.rom)", "eprom": "For one EPROM: A500, A600, A2000 (bytes exchanged)",
        "eproms": "For two EPROMs: A1200, A3000, A4000 (high and low, bytes exchanged)"}


def save_image(d, path, way, twice=False):
    """write it, read it back. -> the files' names"""
    stem, ext = os.path.splitext(path)
    if way == "eproms":
        hi, lo = bytearray(len(d) // 2), bytearray(len(d) // 2)
        hi[0::2], hi[1::2], lo[0::2], lo[1::2] = d[0::4], d[1::4], d[2::4], d[3::4]
        files = [(stem + "-hi" + (ext or ".bin"), swab(hi)), (stem + "-lo" + (ext or ".bin"), swab(lo))]
    else:
        files = [(path, swab(d) if way == "eprom" else bytes(d))]
    for f, b in files:
        with open(f, "wb") as out:
            out.write(b * 2 if twice else b)
    back = [open(f, "rb").read() for f, _ in files]
    back = [b[:len(b) // 2] if twice and b[:len(b) // 2] == b[len(b) // 2:] else b for b in back]
    again = interleave(swab(back[0]), swab(back[1])) if way == "eproms" else swab(back[0]) if way == "eprom" else back[0]
    if again != bytes(d):
        for f, _ in files:
            os.remove(f)
        raise RomError("reading it back gave something else, files deleted")
    return [f for f, _ in files]


def compare(a, b):
    """what is different between two ROMs' modules -> [(name, version there, version here, text)]"""
    def all_of(r):
        out = {}
        for p in r.parts:
            for m in p["modules"]:
                if m["tags"]:
                    out.setdefault(m["name"], []).append((version(m), digest(p["data"][m["start"]:m["end"]], m["rel"], p["base"] + m["start"]), m["end"] - m["start"]))
        return out
    x, y = all_of(a), all_of(b)
    out = []
    for n in list(x) + [n for n in y if n not in x]:
        p, q = x.get(n, []), y.get(n, [])
        if sorted(i[1] for i in p) == sorted(i[1] for i in q):
            text = "the same"
        elif not q:
            text = "only in the first"
        elif not p:
            text = "only in the second"
        else:
            text = "different"
        out.append((n, ", ".join(i[0] for i in p), ", ".join(i[0] for i in q), text))
    return out


def rebuild(p):
    """the parts of one ROM put together again: must be the image"""
    return b"".join(p["data"][m["start"]:m["end"]] for m in p["modules"])


def show(rom):
    for x in rom.did:
        print("  " + x)
    for p in rom.parts:
        print(p["title"])
        for x in p["problems"]:
            print("  " + x)
        for m in p["modules"]:
            print("  %06x-%06x %7d  %-28s %-8s %-10s %4d addresses" % (m["start"], m["end"], m["end"] - m["start"], m["name"][:28], version(m) if m["tags"] else "",
                  m["sure"] if m["tags"] else "", len(m["rel"])))


def main(a):
    if len(a) < 2 or a[0] not in ("show", "split", "compare") or a[0] != "show" and len(a) < 3:
        sys.exit(__doc__)
    try:
        if a[0] == "compare":
            for n, x, y, text in compare(Rom(a[1]), Rom(a[2])):
                print("  %-28s %-8s %-8s %s" % (n[:28], x, y, text))
            return
        files = a[1:] if a[0] == "show" else a[1:-1]
        rom = Rom(*files[:2])
        show(rom)
        if a[0] == "split":
            print("%d files -> %s" % (len(write(rom, a[-1])), a[-1]))
    except RomError as e:
        sys.exit("romsplit: %s" % e)


if __name__ == "__main__":
    main(sys.argv[1:])
