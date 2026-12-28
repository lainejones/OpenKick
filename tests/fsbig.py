#!/usr/bin/env python3
"""A partition of 300 MB (148 blocks of bitmap, so the list of them goes on behind the root) in memory: the same work done by 3.1 and by ours; fscheck.py goes through both.   fsbig.py [TYPE...]"""
import concurrent.futures as cf
import os
import re
import struct
import sys

import fscheck
import fstest as f


def run(j):
    side, n = j
    t, o = f.one(side, "DOSBIG" + n, ["w", "big", "save"], "big")
    p = os.path.join(t, "after.big")
    if "\nended" not in o or not os.path.exists(p):
        return o, ["did not finish"], {}
    d = open(p, "rb").read()
    disk = bytearray(struct.unpack(">I", d[:4])[0])
    for i in range(4, len(d), 2052):
        a = struct.unpack(">I", d[i:i + 4])[0] << 11
        disk[a:a + 2048] = d[i + 4:i + 2052]
    return (o,) + fscheck.check(bytes(disk[:600000 * 512]))


def main():
    bad = 0
    types = sys.argv[1:] or ["1", "5"]
    with cf.ThreadPoolExecutor(4) as ex:
        r = dict(zip([(s, n) for n in types for s in ("ref", "ours")], ex.map(run, [(s, n) for n in types for s in ("ref", "ours")])))
    for n in types:
        (p, pf, pt), (q, qf, qt) = r["ref", n], r["ours", n]
        cut = lambda t: {k: (v["size"], v.get("data")) for k, v in t.items() if k and k != "/reserved"}
        same = cut(pt) == cut(qt)
        bad += bool(qf) or not same
        print("DOS%s: 3.1 %d entries %s; ours %d entries %s; contents %s" % (n, len(pt), pf[:4] or "whole", len(qt), qf[:4] or "whole", "the same" if same else "DIFFERENT"))
        for x, y in zip(p.split("\n"), q.split("\n")):
            u = [re.search(r" used (\d+)", z) for z in (x, y)]
            if all(u) and 0 <= int(u[0][1]) - int(u[1][1]) <= 2:
                continue        # the count of 3.1: docs/filesystem.md
            if x != y and "volume \"" not in x:
                print("   -%s\n   +%s" % (x[:200], y[:200]))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
