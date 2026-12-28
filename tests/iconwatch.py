#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""iconwatch.py ROM [emulator arguments] - which of icon.library's vectors does Workbench call? Counts from before LoadWB until 60 s after (tests/iconlog.c).
Output: out/boot/iconwatch/test/log.txt, screen: out/boot/iconwatch.png"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

script = os.path.join(b.OUT, "iconwatch.s")
open(script, "w", newline="\n").write("FailAt 30\nC:Wait 45\nTest:iconlog show >Test:log.txt\n")
t = b.boot(sys.argv[1], "iconwatch" + os.environ.get("TAG", ""), "C:Run >NIL: <NIL: Test:iconlog\nC:Wait 1\nC:Run >NIL: <NIL: C:Execute Test:iconwatch.s\n", [os.path.join(b.OUT, "iconlog"), script], 62, args=tuple(sys.argv[2:]))
p = os.path.join(t, "log.txt")
print(open(p, encoding="latin1").read() if os.path.exists(p) else "no log")
