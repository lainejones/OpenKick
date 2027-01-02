#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""menufrag.py REFERENCE.rom ROM ... - tests/menufrag.c on each, and what differs from the first"""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b


def one(a):
    n, rom = a
    t = b.boot(rom, "menufrag%d" % n, "FailAt 30\nTest:menufrag >Test:out.txt\nEcho done >Test:end\n", [os.path.join(b.OUT, "menufrag")], 90, done=("end", "done"))
    p = os.path.join(t, "out.txt")
    return open(p, encoding="latin1").read().splitlines() if os.path.exists(p) else []


if __name__ == "__main__":
    with cf.ThreadPoolExecutor(4) as ex:
        r = list(ex.map(one, enumerate(sys.argv[1:])))
    print("\n".join(r[0]) if os.environ.get("SHOW") else "%d lines" % len(r[0]))
    bad = not r[0]
    for rom, x in zip(sys.argv[2:], r[1:]):
        d = [(p, q) for p, q in zip(r[0], x) if p.split() != q.split()]
        bad |= bool(d) or len(x) != len(r[0])
        print("%s: %d lines, %d differ" % (rom, len(x), len(d)))
        for p, q in d:
            print("  -", p, "\n  +", q)
    sys.exit(bad)
