#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""oldloadwb.py LOADWB ROM ... - starts the Workbench with the LoadWB of Workbench 1.2/1.3 (not ours to pass on), which looks for the resident
"workbench.task", in Copperline on each ROM. Compare the pictures out/boot/oldwb-N.png and the lists of processes"""
import sys, os, shutil, concurrent.futures as cf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

def go(x):
    n, rom = x
    pre = lambda d: shutil.copy(sys.argv[1], os.path.join(d, "C", "LoadWB"))
    t = b.boot(rom, "oldwb-%s-%d" % (os.environ.get("TAG", ""), n), "FailAt 30\nC:Copy C:Status RAM:\nC:Run >NIL: <NIL: C:Execute Test:late\n", [os.path.join(b.OUT, "tmp", "late")], 60, pre)
    p = os.path.join(t, "st.txt")
    return rom, open(p, encoding="latin1").read() if os.path.exists(p) else "no list"

os.makedirs(os.path.join(b.OUT, "tmp"), exist_ok=True)
open(os.path.join(b.OUT, "tmp", "late"), "w", newline="\n").write("C:Wait 25\nC:Status >Test:st.txt\n")
with cf.ThreadPoolExecutor(4) as ex:
    for rom, t in ex.map(go, enumerate(sys.argv[2:])):
        print("==", rom); print(t)
