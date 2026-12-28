#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""dosboot.py ROM [PROFILE CPU] - starts Copperline from the floppy of tests/dosboot.sh although there is a bootable hard disk, and prints what tests/doslib.c finds:
the library, a new file handle, the global vector, the tasks. "nothing": the machine did not start from the floppy. PROFILE CPU: "A1200 68030", "A500Plus 68000" """
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

rom, prof, cpu = (sys.argv[1:] + ["", ""])[:3]
m = [("bootpri = 6", "bootpri = -5"), ("[memory]", '[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = true\n\n[memory]' % os.path.abspath(os.path.join(b.OUT, "bd.adf")).replace("\\", "/"))]
how = dict(cpu=cpu, fpu=False) if prof else {}
if prof:
    m += [('profile = "A4000"', 'profile = "%s"' % prof), ('motherboard = "8M"\n', "")]
t = b.boot(rom, "dosboot-" + os.path.basename(rom), "", [os.path.join(b.OUT, "doslib")], 40, machine=m, limit=80, **how)
p = os.path.join(t, "out.txt")
print(open(p, encoding="latin1").read() if os.path.exists(p) else "nothing")
