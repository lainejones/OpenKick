#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""contest.py WHAT ORIGINAL.rom [OURS.rom] - tests/concmp.c on one or two ROMs in Copperline; prints the parts that differ, shortest first.
WHAT: fixed, keys, "rand SEED COUNT", several with commas (each its own emulator, at the same time), or the sets all, output, colours. The original runs again only for a new concmp. Logs: out/con/a-WHAT.txt, b-... SHOW: how many parts are shown (12). MODEL, CPU: another machine.
PROG=hancmp: tests/hancmp.c, the console handler; sets handler, hraw, and "rand SEED COUNT"."""
import concurrent.futures as cf
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

PROG = os.environ.get("PROG", "concmp")
LOGS = PROG[:3]


def run(k, rom, what):
    k = os.environ.get("NAME", "") + k + "-" + what.replace(" ", "_")
    how = {}
    if os.environ.get("MODEL"):
        how = dict(cpu=os.environ.get("CPU"), fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % os.environ["MODEL"]), ('motherboard = "8M"\n', "")])
    t = b.boot(rom, LOGS + "-" + k, "Stack 40000\nFailAt 30\nTest:%s >Test:out.txt %s\n" % (PROG, what), [os.path.join(b.OUT, PROG)], 900, done=("out.txt", "\nended"), limit=int(os.environ.get("LIMIT", "100")), **how)
    p = os.path.join(t, "out.txt")
    x = open(p, encoding="latin1").read() if os.path.exists(p) else "(no output)\n"
    os.makedirs(os.path.join(b.OUT, LOGS), exist_ok=True)
    open(os.path.join(b.OUT, LOGS, k + ".txt"), "w", encoding="utf-8").write(x)
    return x


def parts(x):
    return {("== " + p).split("\n")[0]: p.rstrip().removesuffix("\nended") for p in x.split("== ")[1:]}


if __name__ == "__main__":
    F = ["fixed 0 50", "fixed 50 100", "fixed 100 150", "fixed 150 999"]
    E = ["edit %d %d" % (i, i + 14) for i in range(0, 189, 14)]
    SETS = {"handler": E + ["open 0 24", "open 24 48", "open 48 72", "open 72 96", "open 96 999", "packets", "rest", "clip", "who"], "hraw": [e.replace("edit", "raw") for e in E], "all": F + ["calls", "keys", "resize", "rest", "snip", "noclip"], "output": F + ["rand 1 70", "rand 2 70", "rand 3 70", "split 0 90", "split 90 170", "split 170 999"], "colours": [f.replace("fixed", "fixed4") for f in F]}
    whats, roms = [y for x in sys.argv[1].split(",") for y in SETS.get(x, [x])], sys.argv[2:]
    kept = lambda w: os.path.join(b.OUT, LOGS, os.environ.get("NAME", "") + "a-" + w.replace(" ", "_") + ".txt")          # the original's answers stay the same for the same test program
    old = {w: open(kept(w), encoding="utf-8").read() for w in whats if len(roms) == 2 and os.path.exists(kept(w)) and os.path.getmtime(kept(w)) > os.path.getmtime(os.path.join(b.OUT, PROG))}
    old = {w: x for w, x in old.items() if "\nended" in x}
    jobs = [("ab"[i], r, w) for w in whats for i, r in enumerate(roms) if i or w not in old]
    with cf.ThreadPoolExecutor(12) as ex:
        res = dict(zip([(j[2], j[0]) for j in jobs], ex.map(lambda j: run(*j), jobs)))
    res.update({(w, "a"): x for w, x in old.items()})
    diff = []
    for w in whats:
        for i, r in enumerate(roms):
            x = res[w, "ab"[i]]
            print("%s, %s: %d parts, %s" % (w, os.path.basename(r), len(parts(x)), "finished" if "\nended" in x else "NOT FINISHED"))
        if len(roms) == 2:
            p, q = parts(res[w, "a"]), parts(res[w, "b"])
            if w.startswith("rand") and not os.environ.get("MARGINS"):                 # the cells only: beside them 3.1 leaves bits of shifted characters
                p, q = [{n: re.sub(r" window \w+| margins .*\n", "", x) for n, x in z.items()} for z in (p, q)]
            bad = [n for n in p if q.get(n) != p[n]]
            print("   %d of %d parts differ" % (len(bad), len(p)))
            diff += [(p[n], q.get(n, "(missing)")) for n in bad]
    diff.sort(key=lambda d: len(d[0]))
    for x, y in diff[:int(os.environ.get("SHOW", "12"))]:
        x, y = x.split("\n"), y.split("\n")
        print("-- " + x[0])
        for l in x[1:]:
            if l not in y:
                print("  A" + l[:190])
        for l in y[1:]:
            if l not in x:
                print("  B" + l[:190])
