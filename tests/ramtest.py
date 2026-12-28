#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""ramtest.py [ROUNDS] [SEED,SEED...] [OURS] - tests/ramcmp.c in Copperline (3.1 ROM): our RAM: handler and 3.1's, the same packets to both.
OURS "orig" compares the original with itself. The full output of the fixed cases: out/boot/ramcmp-SEED/test/out.txt"""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

ROM = os.path.join(b.OUT, "..", "roms", "A4000.40.68.rom")
ORIG = os.path.join(b.OUT, "..", "modules", "A4000.40.68", "ram-handler_39.4")
sys.stdout.reconfigure(encoding="utf-8", errors="replace")
rounds = sys.argv[1] if len(sys.argv) > 1 else "20000"
seeds = sys.argv[2].split(",") if len(sys.argv) > 2 else ["1", "2", "3"]
ours = sys.argv[3] if len(sys.argv) > 3 else os.path.join(b.OUT, "ram.mod")
if ours == "orig":
    ours = ORIG
first = ORIG if os.environ.get("FIRST", "orig") == "orig" else os.environ["FIRST"]      # FIRST=out/ram.mod: ours against itself


def prep(seed):
    d = os.path.join(b.OUT, "boot", "ram-" + seed + os.environ.get("TAG", ""))
    os.makedirs(d, exist_ok=True)
    out = []
    for n, f in (("orig.mod", first), ("ours.mod", ours)):
        p = os.path.join(d, n)
        open(p, "wb").write(open(f, "rb").read())
        out.append(p)
    return out


def one(seed):
    t = b.boot(ROM, "ramcmp-" + seed + os.environ.get("TAG", ""), "Echo boot >>Test:boots.txt\nStack 40000\nTest:ramcmp >Test:out.txt Test:orig.mod Test:ours.mod %s %s %s\nEcho \"ended, rc $RC\" >>Test:out.txt\n" % (rounds, seed, os.environ.get("DBG", "")),
               [os.path.join(b.OUT, "ramcmp")] + prep(seed), 900, done=("out.txt", "ended"), limit=int(os.environ.get("LIMIT", "60")))
    p = os.path.join(t, "out.txt")
    try:
        n = open(os.path.join(t, "boots.txt")).read().count("boot")
    except OSError:
        n = 0
    # a machine that went down starts again and the test with it: only what ran since then is in out.txt
    return (open(p, encoding="latin1").read() if os.path.exists(p) else "(no output)\n") + "\n=== %d starts%s\n" % (n, "" if n == 1 else ": THE MACHINE WENT DOWN")


with cf.ThreadPoolExecutor(8) as ex:
    res = list(ex.map(one, seeds))
for s, r in zip(seeds, res):
    print("=== seed", s)
    lines = r.split("\n")
    print("\n".join(x for x in lines if x.startswith(("DIFFERS", "===", "ended", "lock fields", "readlink text", "  orig", "  ours")) or "<--" in x or x.startswith("      ours: type"))[:7000])
sys.exit(0 if all("random" in r and ", 0 differences\nfinished" in r and "=== 1 starts\n" in r for r in res) else 1)
