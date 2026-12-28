#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""timagain.py ORIGINAL.rom OURS.rom [CASE ... | look] - tests/timagain.c on two ROMs in Copperline; prints the lines that differ. SHOW=1: all lines.
APART=1: every case in a machine of its own (a case may leave the device in disorder for the next). MODEL=, CPU= as in timtest.py. Logs: out/tim/again-a.txt, -b.txt"""
import concurrent.futures as cf
import os
import sys

import boottest as b


def run(tag, rom, cases):
    how = {}
    if os.environ.get("MODEL"):
        how = dict(fpu=False, cpu=os.environ.get("CPU"), machine=[('profile = "A4000"', 'profile = "%s"' % os.environ["MODEL"]), ('motherboard = "8M"\n', "")])
    t = b.boot(rom, "again-" + tag, "Stack 40000\nFailAt 30\nTest:timagain >Test:out.txt %s\n" % " ".join(cases), [os.path.join(b.OUT, "timagain")], 2000, done=("out.txt", "\nended"),
               limit=int(os.environ.get("LIMIT", "85")), **how)
    p = os.path.join(t, "out.txt")
    return open(p, encoding="latin1").read() if os.path.exists(p) else "(no output)\n"


def main():
    roms = [a for a in sys.argv[1:] if a.endswith(".rom")]
    cases = [a for a in sys.argv[1:] if not a.endswith(".rom")]
    apart = [cases]
    if os.environ.get("APART"):
        apart = [["look", str(c)] for c in range(65)] if cases == ["look"] else [[c] for c in cases or map(str, range(48))]
    todo = [(k, i, c) for k in range(len(roms)) for i, c in enumerate(apart)]
    with cf.ThreadPoolExecutor(8) as ex:
        got = list(ex.map(lambda x: run("%s%s" % ("ab"[x[0]], "-".join(x[2]) if len(apart) > 1 else ""), roms[x[0]], x[2]), todo))
    os.makedirs(os.path.join(b.OUT, "tim"), exist_ok=True)
    res = []
    for k, rom in enumerate(roms):
        x = [g for t, g in zip(todo, got) if t[0] == k]
        open(os.path.join(b.OUT, "tim", "again-%s.txt" % "ab"[k]), "w").write("".join(x))
        res.append([l for g in x for l in g.split("\n") if l and l[0] != "~" and l != "ended"])
        good = sum(" B 1 C 1 D 1 | E 1 F 1" in l for l in res[k])
        print("%s: %d lines, in %d nobody else's request was lost, late or doubled; %d machines did not finish" % (os.path.basename(rom), len(res[k]), good, sum("\nended" not in g for g in x)))
        if os.environ.get("SHOW"):
            print("\n".join(res[k]))
    if len(res) == 2:
        bad = [(x, y) for x, y in zip(*res) if x != y]
        print("%d lines differ" % (len(bad) + abs(len(res[0]) - len(res[1]))))
        for x, y in bad:
            print("A: %s\nB: %s" % (x, y))
        return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
