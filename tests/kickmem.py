#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""kickmem.py ROM NAME MEMORY CPU - Copperline: does a KickTag survive a software reset when it lies in this kind of memory? (tests/kicktag.c)
MEMORY: z2, z3 (boards), mb (motherboard), z8 (motherboard and Zorro III), none (chip RAM). NAME with "A4000" in it: that machine, else A500 Plus.
CPU: 68020 or 68030; with 68040 Copperline does not come back from the reset, with 3.1 neither."""
import os
import sys

import boottest as b

rom,tag,mem,cpu=sys.argv[1:5]
A="""FailAt 30
If EXISTS Test:first.txt
  Test:kicktag >>Test:log.txt
  Echo >>Test:log.txt "all done"
Else
  Echo >Test:first.txt yes
  Test:kicktag >>Test:log.txt SET
  Test:reboot
EndIf
"""
m=[('profile = "A4000"','profile = "A500Plus"' if 'A4000' not in tag else 'profile = "A4000"')]
if mem!='mb': m.append(('motherboard = "8M"',{'z3':'z3 = "16M"','z2':'fast = "8M"','none':'','z8':'motherboard = "8M"\nz3 = "16M"'}[mem]))
t=b.boot(os.path.abspath(rom),"kt-" + tag,A,[b.OUT+"/kicktag",b.OUT+"/reboot"],cpu=cpu,done=("log.txt","all done"),machine=m)
print(tag,mem,cpu,[l for l in open(t+"/log.txt").read().splitlines() if "kick" in l] if os.path.exists(t+"/log.txt") else open(t+"/../emulator.log").read()[-300:])
