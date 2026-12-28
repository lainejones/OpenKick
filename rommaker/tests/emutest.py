#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""emutest.py ROM DRAWER REFERENCE [CPU] - the Amiga's RomMaker in Copperline (A4000, 8 MB, OS 3.1 under ROM), all recipes at the same time.
DRAWER: from mkromdrawer.py, with the 3.1 images in its roms/. REFERENCE: what out/rommaker-pc MAKE wrote for the same recipes: the same bytes
are expected. The files made on the Amiga stay in ../out/boot/rm-*/test/made."""
import concurrent.futures as cf
import os
import re
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tests"))
import boottest as b

rom, drawer, ref = map(os.path.abspath, sys.argv[1:4])
cpu = sys.argv[4] if len(sys.argv) > 4 else None
RUN = """FailAt 30
Stack 8192
MakeDir Test:made
Avail FLUSH >Test:before.txt
Date >Test:time.txt
CD SYS:RomMaker
RomMaker recipes/%s.json MAKE Test:made >Test:out.txt
Echo "rc $RC" >>Test:out.txt
Date >>Test:time.txt
Avail FLUSH >Test:after.txt
Echo "finished" >>Test:time.txt
"""


def one(name):
    lane = "rm-%s-%s" % (os.path.splitext(os.path.basename(rom))[0], name)
    t = time.time()
    test = b.boot(rom, lane, RUN % name, [], 1200, lambda s: shutil.copytree(drawer, os.path.join(s, "RomMaker")), cpu=cpu, fpu=False,
                  done=("time.txt", "finished"), limit=170)

    def text(f):
        f = os.path.join(test, f)
        return open(f, encoding="latin1").read() if os.path.exists(f) else ""
    made = os.path.join(test, "made")
    want = sorted(f for f in os.listdir(ref) if re.match(re.escape(name) + r"[.-]", f))
    have = sorted(os.listdir(made)) if os.path.isdir(made) else []
    same = [f for f in want if f in have and open(os.path.join(ref, f), "rb").read() == open(os.path.join(made, f), "rb").read()]
    clock = [int(h) * 3600 + int(m) * 60 + int(s) for h, m, s in re.findall(r"(\d+):(\d\d):(\d\d)", text("time.txt"))]
    free = [re.search(r"total\s+(\d+)", text(f)) for f in ("before.txt", "after.txt")]
    ok = same == want == have and "rc 0" in text("out.txt")
    return ok, "%-6s %s  %d of %d files the same, %s s on the Amiga, memory lost: %s, %d s here%s" % (
        name, "ok   " if ok else "WRONG", len(same), len(want), clock[1] - clock[0] if len(clock) == 2 else "?",
        int(free[0][1]) - int(free[1][1]) if all(free) else "?", time.time() - t, "" if ok else "\n" + text("out.txt")[-1500:] + str(have))


names = sorted(os.path.splitext(f)[0] for f in os.listdir(os.path.join(drawer, "recipes")))
with cf.ThreadPoolExecutor(5) as ex:
    bad = 0
    for ok, line in ex.map(one, names):
        print(line, flush=True)
        bad += not ok
print("%d wrong" % bad)
sys.exit(bool(bad))
