#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""gptest.py ORIGINAL.rom [OURS.rom] - tests/gpcmp.c on two ROMs in Copperline at the same time, with the same moves; prints the lines that differ.
Logs: out/gp/am.txt, as.txt (3.1's, mouse and stick), bm.txt, bs.txt. A model of the device works out from what the hardware showed in each
picture what has to be reported; gptest.py judge LOG... does that again. MODEL, CPU, FIRST=26 GAP=3.4 for a 68000: another machine, as in timtest.py."""
import concurrent.futures as cf
import difflib
import itertools
import os
import random
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b



GAP = float(os.environ.get("GAP", "2.4"))              # from one part to the next; 3.4 for a 68000
PICTURE = 313 * 227 / 3546895                   # PAL, seconds


def at(t):
    """in the middle of a picture: both machines see it in the same one"""
    return "%.4f" % ((round(t / PICTURE) + float(os.environ.get("PHASE", "0"))) * PICTURE)


def moves(stick):
    """a part of 2.4 seconds each, a click in port 1 between them; the same moves in every part"""
    a, rnd = [], random.Random(5)
    n, first = (10 if stick else 14), int(os.environ.get("FIRST", "12"))
    for k in range(n):
        for u in (first + k * GAP, first + k * GAP + 2.25):
            a += ["--click-after", at(u), "left", "80"]
    for k in range(n):
        t = first + k * GAP + .3
        rnd.seed(5)
        for i in range(16):
            u = at(t + i * .11)
            if stick:
                m = rnd.choice((["up"], ["right"], ["down", "right"], ["left"], ["up", "left"], ["fire"], ["blue"], ["fire", "down"]))
                for d in m:
                    a += ["--joy-after", u, d, "%d" % (4000 * PICTURE), "2"]
            elif i % 4 == 3:
                for d in (["left"], ["right"], ["middle"], ["left", "right"])[i // 4]:
                    a += ["--click-after", u, d, "%d" % (3000 * PICTURE), "2"]
            else:
                a += ["--mouse-after", u, *map(str, (rnd.choice(((3, 0), (0, -5), (-9, 4), (40, -30), (1, 1), (-120, 100), (8, 8))))), "2"]
    return a


def run(k, rom, what):
    k = os.environ.get("NAME", "") + k + what[0]
    how = {}
    if os.environ.get("MODEL"):
        how = dict(cpu=os.environ.get("CPU"), fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % os.environ["MODEL"]), ('motherboard = "8M"\n', "")])
    t = b.boot(rom, "gp-" + k, "Stack 40000\nFailAt 30\nTest:gpcmp >Test:out.txt %s %s\n" % (what, os.environ.get("ARG", "")), [os.path.join(b.OUT, "gpcmp")], 6 + int(os.environ.get("FIRST", "12")) + int(14 * GAP), args=moves(what == "stick") + ["--port2", "joystick" if what == "stick" else "mouse"], done=("out.txt", "\nended"),
               limit=int(os.environ.get("LIMIT", "85")), **how)
    p = os.path.join(t, "out.txt")
    x = open(p, encoding="latin1").read() if os.path.exists(p) else "(no output)\n"
    os.makedirs(os.path.join(b.OUT, "gp"), exist_ok=True)
    open(os.path.join(b.OUT, "gp", k + ".txt"), "w", encoding="utf-8").write(x)
    return x


def plain(l):
    """without what 3.1 leaves behind: its own bits in io_Flags, io_Error after CLEAR, STOP and START, what AbortIO returns"""
    l = re.sub(r"fl (\w+)", lambda m: "fl %d" % (int(m.group(1), 16) & 1), l)
    l = re.sub(r"^(command [567] .* err) \d+", r"\1 0", l)
    return re.sub(r"^abort -?\d+", "abort", l)


def rest(x):
    """the log up to the parts with moves"""
    return [plain(l) for l in x.split("\n-- ")[0].split("\n") if not re.match(r"~|count", l)]


def model(head, data):
    """what has to be reported, from what the hardware showed: [(code, qualifier, x, y, picture)]"""
    ctype, keys, limit, ldx, ldy, atype, atrig, aclear = map(int, head.split()[2:])
    data = [int(x, 16) for x in data]
    s8 = lambda v: (v & 255 ^ 128) - 128
    out, x, y, rx, ry, last, down, was = [], 0, 0, 0, 0, atype, 0, None
    for n in range(atype, len(data)):
        joy, pins = data[n] >> 16, data[n] & 0xffff
        if ctype == 1:
            if was is None:
                was = data[n - 1] >> 16 if n else joy
            dx, dy, was = s8(joy - was), s8((joy >> 8) - (was >> 8)), joy
        else:
            right, left = joy >> 1 & 1, joy >> 9 & 1
            dx, dy = right - left, (joy & 1 ^ right) - (joy >> 8 & 1 ^ left)
        x, y = (dx, dy) if ctype == 3 else (x + dx, y + dy)
        go, code, trig = False, 0xff, n >= atrig
        for bit, pin, c in ((0x4000, 0x80, 0x68), (0x2000, 0x4000, 0x69), (0x1000, 0x1000, 0x6a)):
            now = 0 if pins & pin else bit
            if not go and now != down & bit:
                down ^= bit
                if trig and keys & (1 if now else 2):
                    go, code = True, c | (0 if now else 0x80)
        wx, wy = (x - rx, y - ry) if ctype == 3 else (x, y)
        if trig and (go or ldx and abs(wx) >= ldx or ldy and abs(wy) >= ldy or limit and n - last >= limit):
            out.append((code, down | (0 if ctype == 3 else 0x8000), x, y, n - last, n))
            last, rx, ry = n, x, y
            if ctype != 3:
                x = y = 0
    return [e[:5] for e in out if e[5] >= aclear]


def judge(x):
    """every part against the model: (parts right, parts, what is wrong)"""
    good, wrong, name, ev = 0, [], None, []
    for l in x.split("\n"):
        m = re.match(r"-- (.*)", l)
        e = re.match(r"  c2.1 (\w+) q(\w+) x(-?\d+) y(-?\d+) t(\d+)\.0 n\d", l)
        if m:
            name, ev = m.group(1), []
        elif e:
            ev.append((int(e.group(1), 16), int(e.group(2), 16), int(e.group(3)), int(e.group(4)), int(e.group(5))))
        elif l.startswith("~ seen"):
            late = name in ("mouse 11", "stick 9")              # nobody reads: 3.1 keeps 7 events, ours 15, compared as far as that
            if late:
                ev = ev[:7]
            head, data = l.split(":")
            # two values: it changed while the device looked; either will do, or the stick's from one and the buttons' from the other
            data = [d.split("/") for d in data.split()]
            data = [d if len(d) == 1 else ["%x" % (int(a, 16) & 0xffff0000 | int(b, 16) & 0xffff) for a in d for b in d] for d in data]
            late1 = head[:-len(head.split()[-1])] + str(int(head.split()[-1]) + 1)          # a picture between the note and CLEAR
            for h, choice in itertools.islice(itertools.product((head, late1), itertools.product(*data)), 4096):
                want = model(h, choice)[:7 if late else None]
                if ev == want or ev == want[:len(ev)] and len(want) - len(ev) == 1:
                    break
            k = next((i for i, (p, q) in enumerate(zip(ev, want)) if p != q), min(len(ev), len(want)))
            if len(want) > 0 and ev == want or name == "mouse 9" and not ev and not want or ev == want[:len(ev)] and len(want) - len(ev) == 1 and not late:
                good += 1               # one event may still be on its way when the part ends
            else:
                wrong.append("%s: %d events, should be %d; no %d is %s, should be %s" % (name, len(ev), len(want), k, ev[k:k + 1], want[k:k + 1]))
    return good, wrong


if __name__ == "__main__":
    roms = sys.argv[1:]
    if roms[:1] == ["judge"]:                   # logs that are there already
        for f in roms[1:]:
            print(f, *judge(open(f, encoding="utf-8").read()))
        sys.exit()
    with cf.ThreadPoolExecutor(4) as ex:
        jobs = {(i, w): ex.submit(run, "ab"[i], roms[i], w) for i in range(len(roms)) for w in ("mouse", "stick")}
    for w in ("mouse", "stick"):
        res = [jobs[i, w].result() for i in range(len(roms))]
        for r, x in zip(roms, res):
            print("%s, %s: %d lines, %s" % (w, os.path.basename(r), x.count("\n"), "finished" if "\nended" in x else "NOT FINISHED"))
            good, wrong = judge(x)
            print("  %d of %d parts exactly right%s" % (good, 14 if w == "mouse" else 10, "".join("\n    " + y[:200] for y in wrong)))
        if len(res) == 2:
            pr, qr = [rest(x) for x in res]
            d = list(difflib.unified_diff(pr, qr, "", "", "", "", 0))[2:]
            print("the rest: %d lines differ" % sum(l[0] in "+-" for l in d))
            print("\n".join(l[:120] for l in d[:20]))
