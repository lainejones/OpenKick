#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""kbdtest.py ORIGINAL.rom [OURS.rom] - tests/kbdcmp.c on two ROMs in Copperline at the same time, with the same keys at the same moments; prints the lines that differ.
Logs: out/kbd/a.txt, b.txt. MODEL, CPU: another machine, as in timtest.py."""
import concurrent.futures as cf
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

T = 20.0
F10 = 0x59


def keys():
    k = []                                                       # (second, key, milliseconds)
    add = lambda t, c, ms=60: k.append((T + t, c, ms))
    add(-1.5, 0x0d), add(-1, 0x0d)                               # input.device still has a read or two of its own out: under 3.1 it takes these
    # one by one: plain, with every qualifier, overlapping, keypad, caps lock
    for i, q in enumerate((None, 0x60, 0x61, 0x63, 0x64, 0x65)):
        if q is not None:
            add(i * .6, q, 400)
        add(i * .6 + .1, 0x20 + i)
        add(i * .6 + .25, 0x0f)
    add(4, 0x21, 500), add(4.1, 0x22, 500), add(4.2, 0x23, 500), add(4.3, 0x24, 100)
    for i, c in enumerate((0x5a, 0x5b, 0x5c, 0x5d, 0x5e, 0x4a, 0x43, 0x3c, 0x1d, 0x2f, 0x4c, 0x5f, 0x45, 0x44, 0x41, 0x46)):
        add(5 + i * .12, c)
    add(7, 0x62, 600), add(7.2, 0x20)
    add(8, F10)
    # three at a time
    for i in range(7):
        add(12 + i * .1, 0x31 + i, 50)
    add(13.2, F10)
    # many that nobody reads
    for i in range(110 if os.environ.get("ARG") else 14):        # 3.1 keeps 30, ours 127
        add(14 + i * .1, 0x10 + i % 9, 50)
    # held, for the matrix; the many are read at about 27.5
    add(27.8, 0x30, 1500), add(28.2, 0x60, 1500), add(28.6, 0x64, 700), add(28.8, 0x5f, 1000), add(29, 0x00, 900)
    # odd codes
    for i, c in enumerate(list(range(0x68, 0x78)) + [0x79, 0x7a, 0x7c, 0x7f]):
        add(34 + i * .15, c, 50)
    add(38, F10)
    # reset warning
    add(42, 0x78, 300), add(42.1, 0x78, 300), add(45, F10)
    a = []
    for t, c, ms in sorted(k):
        a += ["--key-after", "%.3f" % t, "0x%02x" % c, str(ms)]
    return a


def run(k, rom):
    k = os.environ.get("NAME", "") + k
    how = {}
    if os.environ.get("MODEL"):
        how = dict(cpu=os.environ.get("CPU"), fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % os.environ["MODEL"]), ('motherboard = "8M"\n', "")])
    t = b.boot(rom, "kbd-" + k, "Stack 40000\nFailAt 30\nTest:kbdcmp >Test:out.txt %s\n" % os.environ.get("ARG", ""), [os.path.join(b.OUT, "kbdcmp")], 400, args=keys(), done=("out.txt", "\nended"),
               limit=int(os.environ.get("LIMIT", "85")), **how)
    p = os.path.join(t, "out.txt")
    x = open(p, encoding="latin1").read() if os.path.exists(p) else "(no output)\n"
    os.makedirs(os.path.join(b.OUT, "kbd"), exist_ok=True)
    open(os.path.join(b.OUT, "kbd", k + ".txt"), "w", encoding="utf-8").write(x)
    return x


if __name__ == "__main__":
    roms = sys.argv[1:]
    with cf.ThreadPoolExecutor(2) as ex:
        res = list(ex.map(lambda i: run("ab"[i], roms[i]), range(len(roms))))
    for r, x in zip(roms, res):
        print("%s: %d lines, %s" % (os.path.basename(r), x.count("\n"), "finished" if "\nended" in x else "NOT FINISHED"))
    if len(res) == 2:
        # not the same on purpose: 3.1 leaves the time stamp as it was and has one queue for all
        p, q = [[l.replace("teeee.eeeeeeee", "t0.0") for l in x.split("\n") if not l.startswith("~") and not re.match(r"  c1.0 [08]d |lib type", l)] for x in res]
        print("%d lines differ" % (sum(x != y for x, y in zip(p, q)) + abs(len(p) - len(q))))
        for x, y in [(x, y) for x, y in zip(p, q) if x != y][:20]:
            print("A: %s\nB: %s" % (x[:200], y[:200]))
