#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""taskproc.py ROM ROM... - taskproc.c with each of them; the first is the one to compare with. Exit code: how many differ"""
import concurrent.futures as cf
import os
import sys

import boottest as b


def one(rom):
    d = b.boot(rom, "taskproc-" + os.path.basename(os.path.dirname(os.path.abspath(rom))) + "-" + os.path.splitext(os.path.basename(rom))[0], "FailAt 30\nTest:taskproc\n", [os.path.join(b.OUT, "taskproc")], 120, done=("taskproc.txt", "from a task"), limit=70)
    return open(os.path.join(d, "taskproc.txt")).read()


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    with cf.ThreadPoolExecutor(6) as e:
        r = list(e.map(one, sys.argv[1:]))
    for n, x in zip(sys.argv[1:], r):
        print("== %s%s\n%s" % (n, "" if x == r[0] else " DIFFERENT", x), end="")
    sys.exit(sum(x != r[0] for x in r))
