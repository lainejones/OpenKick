#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""extrom.py ROM EXTENDED - an A1200 with another Kickstart's extended ROM at $E00000: its modules must be added, and none of ours replaced by one"""
import os, re, sys
import boottest as b
ext = os.path.abspath(sys.argv[2]).replace("\\", "/")
name = "ext-" + os.path.splitext(os.path.basename(sys.argv[1]))[0]
t = b.boot(sys.argv[1], name, "Test:resdump >Test:r.txt\nEcho done >>Test:r.txt\n", [os.path.join(b.OUT, "resdump")], 60, cpu="68EC020", fpu=False, done=("r.txt", "\ndone"), limit=80,
           machine=[('profile = "A4000"', 'profile = "A1200"'), ('motherboard = "8M"\n', ""), ("\n[machine]", '\nextended_rom = "%s"\n\n[machine]' % ext)])
f = os.path.join(t, "r.txt"); r = open(f, encoding="latin1").read() if os.path.exists(f) else ""
low = re.findall(r"^\$00e(\w{5}) pri +-?\d+ v(\d+) +(\S+)", r, re.M); wb = re.findall(r"^(\$\w{8}) .*v(\d+) +workbench\.library", r, re.M)
print("extended:", low); print("workbench.library:", wb)
sys.exit(not (low and wb and wb[0][0].startswith("$00f")))
