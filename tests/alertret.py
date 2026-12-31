#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""alertret.py ROM... - does a recoverable Alert() return to the program, its registers as they were? tests/alertret.c in Copperline, about 30 s; MODEL="A500Plus 68000" works too"""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b


def one(n, rom):
    how = {}
    if os.environ.get("MODEL"):
        m, c = os.environ["MODEL"].split()
        how = dict(cpu=c, fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % m), ('motherboard = "8M"\n', "")])
    t = b.boot(rom, "alertret-%d" % n, "Stack 20000\nTest:alertret\n", [os.path.join(b.OUT, "alertret")], 90, done=("alertret.txt", "done"), **how)
    p = os.path.join(t, "alertret.txt")
    return open(p).read().replace("done\n", "") if os.path.exists(p) else "did not come back\n"


with cf.ThreadPoolExecutor(4) as ex:
    out = list(ex.map(one, range(len(sys.argv) - 1), sys.argv[1:]))
for r, o in zip(sys.argv[1:], out):
    print("%s: %s" % (r, o), end="")
sys.exit(any(" 0 registers" not in o for o in out))
