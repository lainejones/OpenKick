#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""romtable.py ROM ROM [ROM ...] - work out where the modules of 3.1 ROMs begin, and write it as the table in tools/kickroms.py.

Uses only the images themselves, no other program's tables. The machines' ROMs hold mostly the same modules in another order, and that is enough:

- a module that two ROMs have at different places is followed from its ROMTag backwards and forwards for as long as both agree (an address
  inside the ROM may differ by the distance between the two places). Where they stop agreeing the module has ended;
- a module does not end before the place its ROMTag names (rt_EndSkip);
- borders are on a multiple of 4. Behind a module the next one begins, so one module's end is the next one's start;
- modules that always stand next to each other: the border is at the second one's ROMTag, or, if the ROMTag before ends less than 64 bytes in
  front of it, there;
- a long that looks like an address in its own module but stays the same when the module lies elsewhere is no address ('not').

The names are ours to choose: for a new image the ones printed are a proposal, and modules that differ from machine to machine get the machine
in brackets by hand.
"""
import hashlib
import sys

import okrom

BASE, SIZE, HALF = 0xF80000, 0x80000, 0x40000
SHORT = {"exec.library": "exec", "expansion.library": "expansion", "graphics.library": "graphics.lib", "gameport.device": "input", "ramdrive.device": "ramdrive",
         "FileSystem.resource": "filesystem.resource", "workbench.task": "wbtask", "mathieeesingbas.library": "mathieeesingbas.lib", "A4000 bonus": "bonus"}
MORE = {"alert.hook", "diag init", "strap", "keyboard.device", "input.device", "syscheck"}         # further ROMTags of the module in front of them


def same(x, a, y, b, step):
    """how many bytes from a in x and b in y agree, going up or down, but for addresses that moved along"""
    n, far = 0, b - a
    while True:
        p = a + n if step > 0 else a + n - 2
        if not (2 <= p < len(x) - 5 and 2 <= p + far < len(y) - 5):
            return n
        if x[p:p + 2] != y[p + far:p + far + 2] and not any(
                okrom.be32(y, s + far) - okrom.be32(x, s) == far and BASE <= okrom.be32(x, s) < BASE + SIZE for s in (p, p - 2)):
            return n
        n += 2 * step


def derive(roms):
    """[(name, image)] -> {name: [(start, end, first ROMTag, set of longs that are no addresses)]}"""
    tags = {n: [t for t in okrom.tags(d, BASE) if t["name"] not in MORE] for n, d in roms}
    out = {}
    for n, d in roms:
        reach = []
        for t in tags[n]:
            lo, hi, others = 0, SIZE, []
            for m, e in roms:
                for u in tags[m]:
                    if m != n and (u["name"], u["id"]) == (t["name"], t["id"]) and u["at"] != t["at"]:
                        lo = max(lo, t["at"] + same(d, t["at"], e, u["at"], -1))
                        hi = min(hi, t["at"] + same(d, t["at"], e, u["at"], 1))
                        others.append((e, u["at"] - t["at"]))
            reach.append([t, lo, hi if others else 0, others])
        starts = [0]
        for (t, _, hi, _), (u, lo, _, _) in zip(reach, reach[1:]):
            tag, end = u["at"], (t["end"] + 3) & ~3
            if lo > t["at"]:                                   # this module's own way back stops in front of it
                first = max((lo + 3) & ~3, end)
                last = max(first, hi & ~3) if t["at"] < hi else first
                near = [p for p in range(first, last + 1, 4) if p <= tag]
                at = tag if tag in near else near[-1]
            elif t["at"] < hi <= tag + 8:                      # only the one before is known
                at = min(hi & ~3, tag)
            else:
                at = end if 0 <= tag - end < 64 else tag
            starts.append(at)
        ends = []
        for i, s in enumerate(starts):
            nxt = starts[i + 1] if i + 1 < len(starts) else SIZE
            t, _, hi, _ = reach[i]
            if nxt == SIZE or s < HALF <= nxt:                 # the last one of a half: behind it is filling
                nxt = hi & ~3
            ends.append(nxt)
        mods = []
        for (t, _, _, others), s, e in zip(reach, starts, ends):
            no = set()
            for o in okrom.addresses(d[s:e], BASE + s):
                for y, far in others:
                    if far and okrom.be32(y, s + o + far) == okrom.be32(d, s + o):
                        no.add(o)
            mods.append((s, e, t, no))
        out[n] = mods
    return out


def label(t):
    ver = t["id"].split(" ", 1)[1].split()[0] if " " in t["id"] else str(t["ver"])
    return "%s_%s" % (SHORT.get(t["name"], t["name"]), ver)


def main(paths):
    if len(paths) < 2:
        sys.exit(__doc__)
    import kickroms
    known = {k["sha256"]: k for k in kickroms.ROMS}
    roms = []
    for p in paths:
        d = kickroms.plain(open(p, "rb").read())
        roms.append((p, d))
    bad = 0
    for p, mods in derive(roms).items():
        d = dict(roms)[p]
        k = known.get(hashlib.sha256(d).hexdigest())
        print("# %s, sha256 %s" % (p, hashlib.sha256(d).hexdigest()))
        for i, (s, e, t, no) in enumerate(mods):
            name = k["mods"][i][2] if k and i < len(k["mods"]) else label(t)
            print('        (0x%05x, 0x%05x, "%s"%s),' % (s, e, name, "".join(", 0x%x" % o for o in sorted(no))))
        if k:
            ok = [(s, e, tuple(sorted(no))) for s, e, _, no in mods] == [(m[0], m[1], tuple(m[3:])) for m in k["mods"]]
            print("# %s" % ("the same as in kickroms.py" if ok else "NOT THE SAME AS IN kickroms.py"))
            bad |= not ok
    return bad


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
