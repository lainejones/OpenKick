#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""mkmodtable.py DRAWER [DRAWER ...] - make modtable.json, the modules romsplit.py knows, from all the ROM images in these drawers.

Nothing of a ROM gets into the table: only name, version, length, place of the ROMTag, a check sum, and which longs are addresses although they do not
look it, or the other way round. All of it is worked out here from the images, by comparing them: a module that lies at one place in one ROM and
at another place in the next, between other neighbours, ends where the two stop agreeing. What was not seen at two addresses does not get in.

  --blind     how well romsplit.py does without the table, on everything whose borders are certain (needs numpy, as all of this)
"""
import collections
import json
import os
import sys

import numpy as np

import romsplit as rs

WINDOW = 0x30000
ENDINGS = (".rom", ".bin", ".143")


class Part:
    def __init__(self, title, p):
        self.title, self.d, self.base = title, p["data"], p["base"]
        self.tags = rs.tags(self.d, self.base)
        a = np.frombuffer(self.d[:len(self.d) & ~3], np.uint8).astype(np.uint32)
        self.w = a[0::2] << 8 | a[1::2]
        self.l = self.w[:-1] << 16 | self.w[1:]


def key(t):
    return (t["name"], t["id"]) if t else None


def collect(drawers):
    seen, out, no = set(), [], 0
    for top in drawers:
        for folder, _, files in os.walk(top):
            for f in sorted(files):
                p = os.path.join(folder, f)
                if not f.lower().endswith(ENDINGS) or not 8192 <= os.path.getsize(p) <= 4 << 20:
                    continue
                try:
                    rom = rs.Rom(p, known=False)
                except rs.RomError:
                    no += 1
                    continue
                for q in rom.parts:
                    if q["data"] not in seen:
                        seen.add(q["data"])
                        out.append(Part(f, q))
    print("%d different ROMs, %d files without modules" % (len(out), no))
    return out


def follow(x, a, y, b):
    """how far x and y agree around their ROMTags at a and b -> (back, forward) in bytes; an address may differ by the distance"""
    far = (y.base + b - x.base - a) & 0xFFFFFFFF
    n = min(a, b, WINDOW) // 2
    m = min(len(x.w) - a // 2, len(y.w) - b // 2, WINDOW // 2) - 1
    i, j = a // 2, b // 2
    ok = x.w[i - n:i + m] == y.w[j - n:j + m]
    if far:
        mv = (y.l[j - n:j + m] - x.l[i - n:i + m]) == np.uint32(far)
        ok = ok | mv
        ok[1:] |= mv[:-1]
    bad = np.flatnonzero(~ok)
    k = np.searchsorted(bad, n)
    fwd = 2 * (int(bad[k]) - n) if k < len(bad) else 2 * m
    back = 2 * (n - int(bad[k - 1]) - 1) if k else 2 * n
    return back, fwd, far


def borders(parts):
    """for each part: {index of a ROMTag: (place where its module begins, certain)} from the comparison, and the partners of each"""
    where = collections.defaultdict(list)
    for x in parts:
        for i, t in enumerate(x.tags):
            where[key(t)].append((x, i))
    out = []
    for x in parts:
        reach = []
        for i, t in enumerate(x.tags):
            prev, nxt = key(x.tags[i - 1]) if i else None, key(x.tags[i + 1]) if i + 1 < len(x.tags) else None
            lo = hi = None
            mates, kinds = [], collections.Counter()
            for y, j in where[key(t)]:
                if y is x:
                    continue
                p2, n2 = key(y.tags[j - 1]) if j else None, key(y.tags[j + 1]) if j + 1 < len(y.tags) else None
                kind = p2 != prev, n2 != nxt, y.base + y.tags[j]["at"] != x.base + t["at"]
                if not any(kind) or kinds[kind, p2, n2] >= 2:
                    continue
                kinds[kind, p2, n2] += 1
                back, fwd, far = follow(x, t["at"], y, y.tags[j]["at"])
                if kind[0]:
                    lo = min(t["at"] - back, lo if lo is not None else 1 << 30)
                if kind[1]:
                    hi = max(t["at"] + fwd, hi or 0)
                if far:
                    mates.append((y, y.tags[j]["at"] - t["at"], t["at"] - back, t["at"] + fwd))
            reach.append((lo, hi, mates))
        cuts = {}
        for i in range(1, len(x.tags)):
            t, u, hi, lo = x.tags[i - 1], x.tags[i], reach[i - 1][1], reach[i][0]
            if lo is None or hi is None or hi - lo > 64 or hi < lo or hi < t["at"] + 26:
                continue                                        # not certain
            can = [p for p in range((lo + 3) & ~3, hi + 1, 4) if t["at"] + 26 <= p <= u["at"]]
            end = (t["end"] + 3) & ~3
            zero = [p for p in can if p > end and not any(x.d[end:p])]
            # the next module has an address of its own first byte
            named = [p for p in can if p != u["at"] and np.any(x.l[p // 2:min(p + 0x10000, len(x.d)) // 2 - 1] == np.uint32(x.base + p))]
            stub = [p for p in can if p + 4 == u["at"] and x.d[p:p + 4] == b"\x70\xff\x4e\x75"]
            if stub:
                cuts[i] = (stub[0], len(can))
            elif can:
                cuts[i] = (zero[-1] if zero and end in can else end if end in can else can[-1], len(can))
            if named and i in cuts and named[0] < cuts[i][0]:
                cuts[i] = named[0], len(can)
        out.append((x, reach, cuts))
    return out


def main(a):
    parts = collect([p for p in a if not p.startswith("--")])
    found = borders(parts)
    if "--blind" in a:
        n = collections.Counter()
        for x, reach, cuts in found:
            got = {}
            for m in rs.modules(x.d, x.base, known=False):
                for t in m["tags"]:
                    got[t["at"]] = m
            for i, (p, ways) in cuts.items():
                m = got[x.tags[i]["at"]]
                if m.get("group") is not None:
                    continue                                    # linked with others: no border to find
                right = abs(m["start"] - p) <= 4 * (ways - 1)
                n[m["sure"], right] += 1
                if not right and "-v" in a:
                    print("%-34s %-20s begins %06x, taken %06x %s" % (x.title[:34], x.tags[i]["name"][:20], p, m["start"], m["sure"]))
        print("borders that are certain: %d" % sum(n.values()))
        for (sure, right), c in sorted(n.items()):
            print("  %-11s %s %d" % (sure, "right" if right else "WRONG", c))
        return
    rows = {}
    for x, reach, cuts in found:
        foot = len(x.d) - 24
        first = {i: p for i, (p, _) in cuts.items()}
        first[0] = 0
        order = sorted(first)
        one = {t["at"]: m["start"] for m in rs.modules(x.d, x.base, known=False) for t in m["tags"]}
        for q, i in enumerate(order):
            if i and first[i] == 0:
                continue
            j = i + 1
            # the module goes on until the next ROMTag that certainly begins another one; all between must be its own
            if q + 1 < len(order):
                nxt = order[q + 1]
            else:
                continue
            s, e = first[i], first[nxt]
            inner = [x.tags[k] for k in range(j, nxt)]
            if any(t["at"] > x.tags[i]["end"] for t in inner) and nxt - i > 1 and not chained(x.tags[i:nxt]):
                continue
            if len({one[x.tags[k]["at"]] for k in range(i, nxt)}) > 1:
                continue                                        # several modules by all signs, only nobody has seen them apart
            if any(one[x.tags[k]["at"]] == one[x.tags[i]["at"]] for k in range(len(x.tags)) if not i <= k < nxt):
                continue                                        # a part of something larger
            data = x.d[s:e]
            mates = [m for k in range(i, nxt) for m in reach[k][2] if m[2] <= s and m[3] >= e]
            if not mates and s:
                continue                                        # nobody has all of it at another address
            no, yes = set(), set()
            for y, far, _, _ in mates:
                move = (y.base + far - x.base) & 0xFFFFFFFF
                u, v = x.l[s // 2:e // 2 - 1], y.l[(s + far) // 2:(e + far) // 2 - 1]
                moved = {int(o) * 2 for o in np.flatnonzero((v - u) == np.uint32(move))}
                look = set(rs.relocations(data, x.base + s))
                no |= {o for o in look if o not in moved}
                for o in moved - look:
                    if x.base < rs.be32(data, o) < x.base + len(x.d):
                        yes.add(o)
            rel = rs.relocations(data, x.base + s, no, yes)
            t = x.tags[i]
            rows[t["name"], t["id"], len(data), t["at"] - s, rs.digest(data, rel, x.base + s), tuple(sorted(no)), tuple(sorted(yes))] = x.title
    out = sorted(rows)
    with open(os.path.join(rs.HERE, "modtable.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write('{"modules": [\n' + ",\n".join(json.dumps([*r[:5], list(r[5]), list(r[6])], ensure_ascii=False) for r in out) + "\n]}\n")
    print("%d modules in the table" % len(out))


def chained(tags):
    return all(u["at"] - 2 <= t["end"] <= u["at"] or u["at"] - t["at"] <= 28 for t, u in zip(tags, tags[1:]))


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    main(sys.argv[1:])
