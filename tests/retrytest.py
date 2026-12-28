#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""retrytest.py ROM_WITH_TEST_MODULE ROM - openkick.diskretry in Copperline.

The first ROM has out/diskretry-test.mod, which never finds a disk: it must restart exactly four times, give up,
and boot. The second has the real module, whose driver this machine lacks: it must say nothing and boot.
"""
import concurrent.futures as cf
import os
import re
import sys

import boottest


def run(rom):
    name = "retry-" + os.path.splitext(os.path.basename(rom))[0]
    test = boottest.boot(rom, name, 'Echo "up" >Test:up.txt\n', [], seconds=150, args=("--serial", "stdout"))
    log = open(os.path.join(os.path.dirname(test), "emulator.log"), encoding="latin1").read()
    said = re.findall(r"OpenKick: (no disk[^\n\r]*|restart [0-9A-F]|giving up)", log)
    return said, os.path.exists(os.path.join(test, "up.txt"))


with cf.ThreadPoolExecutor(2) as ex:
    (said, up), (said2, up2) = ex.map(run, sys.argv[1:3])
print("test module:", said[:12], len(said), "booted" if up else "NOT BOOTED")
print("real module:", said2, "booted" if up2 else "NOT BOOTED")
kinds = [s.split(" on ")[0] for s in said]
ok = kinds == ["no disk", "restart 1", "no disk", "restart 2", "no disk", "restart 3", "no disk", "restart 4", "no disk", "giving up"] and up and not said2 and up2
print("PASS" if ok else "FAIL")
sys.exit(not ok)
