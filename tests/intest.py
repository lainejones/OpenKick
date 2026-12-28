#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""intest.py ORIGINAL.rom [OURS.rom] - tests/incmp.c on two ROMs in Copperline at the same time, with the same keys, mouse and joystick at the same moments.
Logs: out/in/a.txt, b.txt; prints the parts that differ. MODEL, CPU: another machine, FIRST: second of the F10 that starts the schedule (26), ARG=ours: also what 3.1's may not survive."""
import concurrent.futures as cf
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

T = float(os.environ.get("FIRST", "26"))


def schedule():
    a = []
    key = lambda t, c, ms=60: a.append((t, ["--key-after", "%.3f" % (T + t - 12), "0x%02x" % c, str(ms)]))
    but = lambda t, n, ms, port="1": a.append((t, ["--click-after", "%.3f" % (T + t - 12), n, str(ms), port]))
    way = lambda t, x, y, port="1": a.append((t, ["--mouse-after", "%.3f" % (T + t - 12), str(x), str(y), port]))
    key(12, 0x59)
    for i in range(6):
        key(12.6 + i * .15, 0x10 + i)
    key(13.8, 0x20, 1500), key(15.5, 0x60, 400), key(15.6, 0x21)
    key(17, 0x21, 1000), key(17.6, 0x22, 100), key(18.6, 0x23, 700), key(18.8, 0x24, 900)
    key(21, 0x23, 2000)
    key(24.7, 0x60, 1000), key(26, 0x60, 1200), key(26.1, 0x24, 900), key(27.4, 0x62, 100), key(27.6, 0x25, 60), key(27.8, 0x62, 100)
    key(28.0, 0x31), key(28.1, 0x32), key(28.2, 0x33)
    key(30.5, 0x36, 2000)
    but(34.3, "left", 100), but(34.6, "right", 100), but(34.9, "middle", 100)
    way(35.2, 10, 0), way(35.4, 0, -10), way(35.6, -100, 90), way(35.8, 1, 1)
    key(36.2, 0x60, 1200), but(36.5, "left", 300), way(36.6, 5, 5), but(37.1, "left", 100)
    but(38, "left", 500), key(38.2, 0x20, 100)
    but(39.6, "left", 100, "2"), way(40, 20, 7, "2"), but(40.4, "right", 200, "2"), way(40.5, -3, -3, "2"), way(41, 30, 30), but(41.4, "left", 100)
    way(45.7, 9, 9), but(46, "left", 100), way(46.4, 7, 7, "2")
    key(49, 0x60, 600), but(49.1, "left", 400), key(49.8, 0x3d, 300), way(49.9, 4, 4)
    key(50.5, 0x21, 1500), key(51.4, 0x60, 300)
    key(52.4, 0x66, 1500), key(52.6, 0x4e, 100), key(53, 0x64, 700), key(53.2, 0x4e, 100)
    for i, c in enumerate((0x68, 0x6b, 0x70, 0x79, 0x3e, 0x5f, 0x67)):
        key(54.4 + i * .7, c, 600)
    key(59.3, 0x69, 400), key(59.8, 0x6a, 400), key(60.3, 0x77, 500)
    for i in range(6):
        key(61 + i * .6, 0x71 + i, 520)
    key(64.6, 0x47, 520), key(65.2, 0x48, 520)
    return [x for _, y in sorted(a, key=lambda z: z[0]) for x in y]


def run(k, rom):
    k = os.environ.get("NAME", "") + k
    how = {}
    if os.environ.get("MODEL"):
        how = dict(cpu=os.environ.get("CPU"), fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % os.environ["MODEL"]), ('motherboard = "8M"\n', "")])
    t = b.boot(rom, "in-" + k, "Stack 40000\nFailAt 30\nTest:incmp >Test:out.txt %s\n" % os.environ.get("ARG", ""), [os.path.join(b.OUT, "incmp")], 400,
               args=["--port2", "mouse"] + schedule(), done=("out.txt", "\nended"), limit=int(os.environ.get("LIMIT", "%d" % (T + 69))), **how)
    p = os.path.join(t, "out.txt")
    x = open(p, encoding="latin1").read() if os.path.exists(p) else "(no output)\n"
    os.makedirs(os.path.join(b.OUT, "in"), exist_ok=True)
    open(os.path.join(b.OUT, "in", k + ".txt"), "w", encoding="utf-8").write(x)
    return x


if __name__ == "__main__":
    roms = sys.argv[1:]
    with cf.ThreadPoolExecutor(4) as ex:
        res = list(ex.map(lambda i: run("abcd"[i], roms[i]), range(len(roms))))
    for r, x in zip(roms, res):
        print("%s: %d lines, %s" % (os.path.basename(r), x.count("\n"), "finished" if "\nended" in x else "NOT FINISHED"))
    if len(res) == 2:                                            # without the times; one repeat more or less at the edge of a part is only a matter of when the clock was read
        import difflib
        p, q = [[re.sub(r"@\d+ d\d+|after: stamp \w+ next \w+", "", l) for l in x.split("\n")] for x in res]
        print("\n".join(l[:110] for l in difflib.unified_diff(p, q, lineterm="", n=0) if not l.startswith(("---", "+++", "@@"))))
