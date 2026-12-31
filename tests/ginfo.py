#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""ginfo.py ROM31 ROM... - out/ginfo in Copperline: the GadgetInfo that classes get and the RastPort of ObtainGIRPort(), compared with 3.1's line by line. Nothing may differ."""
import concurrent.futures as cf, difflib, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b


def go(j):
    d = b.boot(j[1], "ginfo-%d" % j[0], "Stack 40000\nTest:ginfo\n", [os.path.join(b.OUT, "ginfo")], 45, limit=60, done=("gi", "\nend"))
    p = os.path.join(d, "gi")
    return open(p, encoding="latin1").read().splitlines() if os.path.exists(p) else ["nothing"]


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    with cf.ThreadPoolExecutor(4) as e:
        r = list(e.map(go, enumerate(sys.argv[1:])))
    bad = r[0][-1:] != ["end"]
    for rom, x in zip(sys.argv[2:], r[1:]):
        diff = [l for l in difflib.unified_diff(r[0], x, "3.1", "ours", n=0, lineterm="")]
        bad |= bool(diff)
        print("%s: %d and %d lines, %d differ" % (rom, len(r[0]), len(x), len(diff)))
        print("\n".join(diff[:20]))
    sys.exit(bad)
