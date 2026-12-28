#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""dostext.py [GROUP...] - the quick turn for src/dos/text.c: out/dosours (doscmp with our functions linked in) under vamos, against the answers of 3.1 that
tests/dostest.py ref has stored. Ten seconds; run dostest.py afterwards, it asks the calls themselves. VAMOS: the command."""
import concurrent.futures as cf
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dostest as d

VAMOS = os.environ.get("VAMOS", "vamos")


def ask(group):
    with tempfile.TemporaryDirectory() as home:     # the copies must not share vamos's RAM:
        r = subprocess.run([VAMOS, "-s", "64", "-m", "4096", os.path.join("out", "dosours")] + group.split(), cwd=os.path.dirname(d.b.OUT),
                           env=dict(os.environ, HOME=home), stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=100)
    return [l for l in r.stdout.decode("latin1").replace("\r", "").split("\n") if "WARNING:" not in l]


def main():
    groups = sys.argv[1:] or [g for g in d.FIXED + d.RANDOM if g not in ("field", "shell")]
    wrong = 0
    with cf.ThreadPoolExecutor(8) as ex:
        for g, y in zip(groups, ex.map(ask, groups)):
            x = open(os.path.join(d.OUT, ("ref-%s.txt" % g).replace(" ", "_")), encoding="latin1").read().split("\n")
            x, y = x[1:], y[1:]                     # the version of dos.library
            bad = [(p, q) for p, q in zip(x, y) if p != q and not d.known(p)]
            wrong += bool(bad) or len(x) != len(y)
            print("%-14s %5d lines  %s" % (g, len(x), "the same" if not bad and len(x) == len(y) else "%d DIFFERENT, %d lines" % (len(bad), len(y))))
            for p, q in bad[:8]:
                print("   3.1  %s\n   ours %s" % (p[:200], q[:200]))
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
