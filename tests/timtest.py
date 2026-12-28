#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""timtest.py ORIGINAL.rom OURS.rom [SEED] [odd] - tests/timcmp.c on two ROMs in Copperline at the same time; prints the lines that differ. Logs: out/tim/a.txt, b.txt"""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b


def run(k, rom, arg):
    k = os.environ.get("NAME", "") + k
    how = {}
    if os.environ.get("MODEL"):                 # MODEL=A2000 CPU=68000: another machine, without the A4000's fast RAM
        how = dict(fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % os.environ["MODEL"]), ('motherboard = "8M"\n', "")])
    t = b.boot(rom, "tim-" + k, "Stack 40000\nFailAt 30\nTest:timcmp >Test:out.txt %s\n" % arg, [os.path.join(b.OUT, "timcmp")], 2000, done=("out.txt", "\nended"), limit=int(os.environ.get("LIMIT", "85")), cpu=os.environ.get("CPU"),
               args=("--video", "NTSC") if os.environ.get("NTSC") else (), **how)
    p = os.path.join(t, "out.txt")
    x = open(p, encoding="latin1").read() if os.path.exists(p) else "(no output)\n"
    os.makedirs(os.path.join(b.OUT, "tim"), exist_ok=True)
    open(os.path.join(b.OUT, "tim", k + ".txt"), "w", encoding="utf-8").write(x)
    return x


if __name__ == "__main__":
    roms = [a for a in sys.argv[1:] if a.endswith(".rom")]
    arg = " ".join(a for a in sys.argv[1:] if not a.endswith(".rom")) or "1"
    with cf.ThreadPoolExecutor(2) as ex:
        res = list(ex.map(lambda i: run("ab"[i], roms[i], arg), range(len(roms))))
    for r, x in zip(roms, res):
        print("%s: %d lines, %s; %s" % (os.path.basename(r), x.count("\n"), "finished" if "\nended" in x else "NOT FINISHED", x.split("\n")[-3] if "\nended" in x else x.split("\n")[-2:]))
    if len(res) == 2:
        p, q = [[l for l in x.split("\n") if not l.startswith("~")] for x in res]
        n = sum(x != y for x, y in zip(p, q)) + abs(len(p) - len(q))
        print("%d lines differ" % n)
        for x, y in [(x, y) for x, y in zip(p, q) if x != y][:20]:
            print("A: %s\nB: %s" % (x[:200], y[:200]))
