#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""dos4k.py PROGRAM GROUP... - groups of the dos.library tests on the A4000 with OpenKick, against the answers of tests/dostest.py ref. Restarts the machine first: the programs' own
file system stays behind when they end, so only one of them a start. The groups of dosproc and `flags` differ by names, process numbers and what lies in RAM:; date by locale.library"""
import difflib
import os
import re
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import a4000
import boottest as b
import dostest as d


def alike(l):
    return d.alike(l)


prog, groups = sys.argv[1], sys.argv[2:]
print(subprocess.run([sys.executable, os.path.join(b.HERE, "a4000.py"), "boot", "45"], capture_output=True, text=True).stdout.strip())
script = os.path.join(b.OUT, "dos4k.scr")
open(script, "w", newline="\n").write("Stack 30000\nFailAt 30\nRAM:%s >RAM:o.txt %s\n" % (prog, " ".join(groups)))
a4000.nh("PUTFILE", script, "RAM:dos4k.scr")
a4000.nh("PUTFILE", os.path.join(b.OUT, prog), "RAM:" + prog)
a4000.nh("EXEC", "Run >NIL: Execute RAM:dos4k.scr")
time.sleep(int(os.environ.get("T", "4")))
for m in re.finditer(r"Process +(\d+): Loaded as command: RAM:dos", a4000.nh("EXEC", "Status")):
    a4000.nh("EXEC", "Break %s" % m.group(1))
time.sleep(1)
f = os.path.join(d.OUT, "a4000-%s.txt" % prog)
if os.path.exists(f):
    os.remove(f)
a4000.nh("GETFILE", "RAM:o.txt", f)
got, g = {}, None
for l in (open(f, encoding="latin1").read() if os.path.exists(f) else "").split("\n"):
    if l[:3] == "== " and l[3:] in groups:
        g = l[3:]
        got[g] = []
    elif g and l and l != "ended":
        got[g].append(alike(l))
for g in groups:
    keep = [os.path.join(d.OUT, "%s-%s.txt" % (s, g)) for s in ("fast", "ref")]
    x = [alike(l) for l in open(next(k for k in keep if os.path.exists(k)), encoding="latin1").read().split("\n")[2:] if l and l != "ended"]
    q = [l for l in difflib.unified_diff(x, got.get(g, []), lineterm="", n=0) if l[:1] in "+-" and l[:3] not in ("+++", "---")]
    print("%-8s %4d of %4d lines, %d differ" % (g, len(got.get(g, [])), len(x), len(q)))
    for l in q[:6]:
        print("    " + l[:200])
