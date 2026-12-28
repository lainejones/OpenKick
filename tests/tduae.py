#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""tduae.py ROM - writes the WinUAE machine "OpenKick td NAME": tests/tdcmp.c with an HD pattern disk in DF0: and a DD one in DF1:. Run it with run_gui_test (settle 60 s), then
tduae.py show ROM. GROUPS (environment): which of tdcmp's groups, "write time" otherwise"""
import os
import shutil
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mkuae as m

show = sys.argv[1] == "show"
rom = sys.argv[2 if show else 1]
n = os.path.splitext(os.path.basename(rom))[0]
test = m.testdir("td", n)
if show:
    for f in ("hd.txt", "dd.txt"):
        p = os.path.join(test, f)
        print("---- " + f + "\n" + (open(p, encoding="latin1").read() if os.path.exists(p) else "(none)"))
    sys.exit()
g = os.environ.get("GROUPS", "write time")
auto = "FailAt 30\nStack 40000\nTest:tdcmp >Test:%s.txt u%d %s\n" % (("dd", 1, g) if os.environ.get("DD") else ("hd", 0, g))
disks = []
for i, size in enumerate((1802240, 901120)):
    d = os.path.join(m.ROOT, "out", "exe", "tduae-%s-df%d.adf" % (n, i))
    open(d, "wb").write(b"".join(struct.pack(">I", (k * 0x10204081 ^ k >> 3) & 0xffffffff) for k in range(size // 4)))
    disks += ["floppy%d=%s" % (i, d), "floppy%dtype=1" % i, "floppy%dwp=false" % i]
m.config("OpenKick td " + n, "030", os.path.relpath(os.path.abspath(rom), m.ROOT), test, "trackdisk.device", disks + ["nr_floppies=2", "floppy_speed=100"], autorun=auto)
shutil.copy(os.path.join(m.ROOT, "out", "tdcmp"), test)
