#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""reqtest.py ROM... - which lines of a start-up bring "Please insert volume ENV:" while there is no ENV: yet: the line behind it is never reached.
Each ROM is started once for each line. OS39=DIR: a system with AmigaOS 3.9, which restarts with the modules of its SetPatch; the line comes before that. JOBS=8 machines"""
import os
import sys
from concurrent.futures import ThreadPoolExecutor

import boottest

LINES = {"dollar": 'Echo >Test:x "$nothing"', "if": 'If "$nothing" EQ "1"\nEndIf', "getenv": "GetEnv >NIL: nothing", "setenv": "SetEnv nothing 1", "lock": "If EXISTS ENV:nothing\nEndIf"}
OS39 = os.environ.get("OS39")
if OS39:
    boottest.DISK = os.path.abspath(OS39).replace("\\", "/")


def run(job):
    rom, line = job

    def prepare(d):
        with open(os.path.join(d, "S", "Startup-Sequence"), "w", newline="\n") as f:
            f.write('FailAt 30\nEcho >Test:a "a"\n%s\n%sEcho >Test:b "b"\nEndCLI >NIL:\n' % (LINES[line], "C:SetPatch QUIET\n" if OS39 else ""))
    d = boottest.boot(rom, "req-%s-%s" % (os.path.splitext(os.path.basename(rom))[0], line), "", [], 45 if OS39 else 22, prepare=prepare, limit=70)
    return "not started" if not os.path.exists(os.path.join(d, "a")) else "goes on" if os.path.exists(os.path.join(d, "b")) else "asks"


if __name__ == "__main__":
    if len(sys.argv) < 2 or sys.argv[1].startswith("-"):
        sys.exit(__doc__)
    jobs = [(r, n) for n in os.environ.get("SETS", " ".join(LINES)).split() for r in sys.argv[1:]]
    with ThreadPoolExecutor(int(os.environ.get("JOBS", 8))) as e:
        for (r, n), x in zip(jobs, e.map(run, jobs)):
            print("%-8s %-32s %s" % (n, os.path.basename(r), x))
