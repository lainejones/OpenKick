#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""toolsys.py - DiskRepair and DiskDefrag must refuse the disk with the running system, and the one they come from themselves, before they stop the drive; and take it again when that is over."""
import os

import boottest as b
import fsvol as v

vols = ["pfs-a", "pfs-b", "pfs-c"]
data = {x: open(os.path.join(v.D, x + ".vol"), "rb").read() for x in vols}
s = """MakeDir V0:Fonts2
Assign LIBS: V0:Fonts2 ADD
Echo >>Test:o "A"
Test:DiskRepair >>Test:o V0:
Test:DiskDefrag >>Test:o V0: START
Assign LIBS: V0:Fonts2 REMOVE
Echo >>Test:o "B"
Test:DiskRepair >>Test:o V0:
Copy Test:DiskRepair V1:
Echo >>Test:o "C"
V1:DiskRepair >>Test:o V1:
V1:DiskRepair >>Test:o V2:
"""
get, after, _ = v.boot("sys", vols, s, [os.path.join(b.OUT, x) for x in ("DiskRepair", "DiskDefrag")], data=data)
o = get("o")
print(o)
a, r = o.split("B\n", 1)
r, c = r.split("C\n", 1)
print("right" if a.count("in use by the running system (LIBS:)") == 2 and "in order" in r and "in use by the running system (this program)" in c and "V2: PFS3" in c else "WRONG")
