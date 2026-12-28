#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""ramseeds.py [FIRST [PER [STEPS]]] - our RAM: handler against 3.1's in Copperline with many short random runs, 8 emulators with PER seeds each.
3.1's handler brings the machine down when a file that is there is opened as new often enough: SKIP=35 leaves that out, SKIP=99 nothing. Then the emulator starts again and goes on with the next seed, and what was compared before that counts."""
import concurrent.futures as cf
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

first, per, steps = (int(x) for x in (sys.argv[1:] + ["100", "24", "750"][len(sys.argv) - 1:]))
ROM = os.path.join(b.OUT, "..", "roms", "A4000.40.68.rom")
ORIG = os.path.join(b.OUT, "..", "modules", "A4000.40.68", "ram-handler_39.4")
OURS = ORIG if os.environ.get("OURS") == "orig" else os.path.join(b.OUT, "ram.mod")

SKIP = os.environ.get("SKIP", "35").split("/")          # SKIP=25/26/7,8,9,10: every emulator leaves out another kind of step (to find what brings 3.1's down)


def skip(k):
    return SKIP[k % len(SKIP)]


def one(k):
    seeds = range(first + k * per, first + (k + 1) * per)
    d = os.path.join(b.OUT, "boot", "ram-s%d" % k)
    os.makedirs(d, exist_ok=True)
    for n, f in (("orig.mod", ORIG), ("ours.mod", OURS)):
        open(os.path.join(d, n), "wb").write(open(f, "rb").read())
    t = b.boot(ROM, "ramseeds-%d" % k, "FailAt 30\nStack 40000\n" + "".join(
        "If NOT EXISTS Test:o.%d\nTest:ramcmp >Test:o.%d Test:orig.mod Test:ours.mod %d %d x %s %s\nEndIf\n" % (n, n, steps, n, os.environ.get("MODE", "quick"), skip(k)) for n in seeds)
        + "Echo ended >Test:out.txt\n", [os.path.join(b.OUT, "ramcmp"), os.path.join(d, "orig.mod"), os.path.join(d, "ours.mod")],
        900, done=("out.txt", "ended"), limit=int(os.environ.get("LIMIT", "75")))
    res = []
    for n in seeds:
        p = os.path.join(t, "o.%d" % n)
        if os.path.exists(p):
            x = open(p, encoding="latin1").read()
            m = re.search(r"random: (\d+) of", x)
            res.append((n, bool(m), int(m.group(1)) if m else max(0, x.count("--- steps") - 1) * 250, x))
    return res


with cf.ThreadPoolExecutor(8) as ex:
    all_ = list(ex.map(one, range(8)))
if len(SKIP) > 1:
    for k, r in enumerate(all_):
        print("without %-12s %2d seeds, %2d to the end, %5d steps" % (skip(k), len(r), sum(x[1] for x in r), sum(x[2] for x in r)))
res = sum(all_, [])
bad = [r for r in res if "DIFFERS" in r[3] or "DAMAGED" in r[3]]
for n, whole, k, x in bad:
    print("--- seed %d%s" % (n, "" if whole else ", went down after about %d" % k))
    print("\n".join(l[:150] for l in x.split("\n") if l.startswith(("DIFFERS", "=== MEM", "      ours", "      orig")))[:400])
print("%d of %d seeds run, %d to the end, %d ended with the machine down; at least %d steps compared; %d seeds with differences"
      % (len(res), 8 * per, sum(r[1] for r in res), sum(not r[1] for r in res), sum(r[2] for r in res), len(bad)))
sys.exit(1 if bad else 0)
