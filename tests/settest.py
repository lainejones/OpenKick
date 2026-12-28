#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The settings that IPrefs hands to intuition.library, 3.1's against ours: settest.py [ROM of ours] [SCENE...]. Starts Copperline once for each side and scene."""
import concurrent.futures, difflib, hashlib, os, sys
sys.path.insert(0, os.path.dirname(__file__))
import boottest as b
from fstest import plain
ALL = "start mode font overscan colours pens icontrol pointer more oldfont".split()
def run(side, rom, s):
    h = hashlib.md5(open("out/setcmp", "rb").read()).hexdigest()[:8]; keep = "out/set/%s-%s-%s.keep" % (side, s, h)          # 3.1 says the same every time
    if side == "ref" and os.path.exists(keep): return open(keep, encoding="utf8").read()
    n = "set-%s-%s" % (side, s); t = b.boot(rom, n, "Test:setcmp >Test:a.txt %s\nEcho >Test:done x\n" % s, ["out/setcmp"], 45, prepare=plain)
    p = os.path.join(t, "a.txt"); d = open(p, encoding="latin1").read().replace("\r", "") if os.path.exists(p) else "nothing\n"; d += "" if os.path.exists(os.path.join(t, "done")) else "did not end\n"
    os.makedirs("out/set", exist_ok=True); open("out/set/%s-%s.txt" % (side, s), "w", encoding="utf8").write(d); side == "ref" and open(keep, "w", encoding="utf8").write(d); return d
if __name__ == "__main__":
    a = sys.argv[1:]; rom = a.pop(0) if a and a[0].endswith(".rom") else "out/int1.rom"; scenes = a or ALL; bad = 0
    with concurrent.futures.ThreadPoolExecutor(6) as ex:
        ref = {s: ex.submit(run, "ref", "roms/A4000.40.68.rom", s) for s in scenes}; our = {s: ex.submit(run, "our", rom, s) for s in scenes}
        for s in scenes:
            x, y = ref[s].result(), our[s].result(); same = x == y; bad += not same; print("%-10s %s" % (s, "same" if same else "DIFFERENT")); same or print("\n".join(l[:300] for l in list(difflib.unified_diff(x.split("\n"), y.split("\n"), "3.1", "ours", lineterm="", n=0))[:int(os.environ.get("LINES_", 12))]))
    sys.exit(bad != 0)
