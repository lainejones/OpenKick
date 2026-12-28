#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""scrtest.py [scenes | SCENE... | rnd FROM TO] - out/scrcmp in Copperline: the same screens opened by 3.1's intuition.library and by ours, everything that a program can see compared.
PROG=wincmp: the same for windows, with out/wincmp; PROG=gadcmp: gadgets; PROG=inpcmp: input and menus, every scene in a machine of its own (a `.` behind a name: a lores screen, a `,`: 16 colours with a pen of its own for everything); PROG=reqcmp: requesters and alerts. JOBS: machines at once (4). ROM, MODEL, FASTMEM, LIMIT: as in blittest.py"""
import concurrent.futures as cf
import hashlib
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from blittest import one

SCENES = "plain wb old size errors tags list view attach buffer beep calls fonts scroll map penrules oldpens clips full share odds setprefs wbclose prefs pub".split()

WINDOWS = "plain full active sizes gadgets zoom gzz borderless refresh size order chain idcmp limits bord tags scr0 scr1 scr2 scr3 scr4 scr5 pointer damage title public geo0 geo1 geo2 geo3 geo4 geo5 geo6 geo7 geo8 zips grow fit0 fit1 fit2 fit3 late two clip bare".split()
GADGETS = "bool prop str button pgad sgad fr attrs log states lists knobs redraw notify group direct order sniff sniff2 lay inner pinfo sinfo how modify scroll resize both edges bars pale".split()
INPUTS = "bars click bool booldraw close depth zoom drag dragtwo size verify keys rawkeys right moves rel queue ticks screen prop str str2 activate custom button menu multi menukey menuverify help outline menudraw newlook multidraw strctl strkeys strclick accel hold sysright vcancel ghelp tickgad back menupens menuedge menusum cmove cstate keymouse wins third bars, bars. pass words btnhold look look, unread expire outline. drag. size. prop. speed".split()
REQUESTS = "init open sysg stack noisy nokeys dm place fill predrawn rverify strings props closing gzz inactive reqcust relgad easy easy3 aloha alert alertdead alertleft alertright alertsize alerttext easyname easysize easyfont sysreq sysnull wait nowin back2 dmrel dmslow dmkey shrink deep whileact closeg helpreq lines tall texts labels press twice bigscreen reqmem fonts dmtime mouseb rawk dmmove easy. easyname. sysreq. fonts. dm. easy3, rverify, gzz,".split()
PROG = os.environ.get("PROG", "scrcmp")


def run(job):
    """3.1's side is kept in out/cache as long as test program and machine stay the same"""
    side, cmd = job
    if side == "show":
        here = os.path.dirname(os.path.abspath(__file__))
        h = hashlib.sha1("|".join([cmd] + [os.environ.get(k, "") for k in ("ROM", "MODEL", "FASTMEM")]).encode())
        for f in (PROG + ".c", "ourint.h", "blittest.py"):
            h.update(open(os.path.join(here, f), "rb").read())
        keep = os.path.join(here, "..", "out", "cache", h.hexdigest())
        if os.path.exists(keep):
            return open(keep, encoding="latin1").read()
        r = start(side, cmd)
        if "\nended" in r:
            os.makedirs(os.path.dirname(keep), exist_ok=True)
            open(keep, "w", encoding="latin1").write(r)
        return r
    return start(side, cmd)


def start(side, cmd):
    return one(PROG[:3] + side + cmd.replace(" ", "").replace(".", "-lores").replace(",", "-16")[:40], PROG, side + " " + cmd)


odd = set()  # differences in the number of points that are not the usual one of our own gadget pictures


def known(p, q):
    """both sides of a requester scene without the differences that are meant to be (docs/intuition.md, part 6)"""
    out = []
    for t in p, q:
        lines, pic, points = [], 0, []
        for l in t.rstrip().split("\n"):
            l = re.sub(r" fl ([0-9a-f]+) ", lambda m: " fl %x " % (int(m[1], 16) & ~0x600), l)  # the layer's refresh flags
            l = re.sub(r"(class (?:1000|80) code \d) qual \w+", r"\1", l)  # of a message that the program caused itself
            l = re.sub(r"(code ffff .*) addr other", r"\1 addr 0", l)
            l = re.sub(r"(class 20000 code \d) qual \w+ len \d+", r"\1", l)  # 3.1 leaves these as they were in memory
            if re.match("   colours 0 f00 for 1$", l):  # the first picture of an alert, before its colours are there
                continue
            l = re.sub(r"(alert .*), \d+ frames", r"\1", l)
            m = re.match(r"(   pixels \S+ to \S+): \w+ (\d+)", l)
            if m:
                points.append(int(m[2]))
                l = m[1]
            if re.match(r"   x\d+$", l) and pic:  # the same line again
                lines += [lines[-1]] * int(l[4:])
                pic += int(l[4:])
                continue
            if re.match(r" [0-9a-f]{20,}$", l):  # a picture; the depth gadget is in the first lines
                pic += 1
                l = l[:-27] if pic <= 12 else l
            else:
                pic = 0
            lines.append(l)
        out.append((lines, points))
    odd.update(d for d in (x - y for x, y in zip(out[0][1], out[1][1])) if d not in (0, 31, 32, 33))
    return "\n".join(out[0][0]), "\n".join(out[1][0])


if __name__ == "__main__":
    a = sys.argv[1:] or ["scenes"]
    jobs = int(os.environ.get("JOBS", 4))
    if a[0] == "rnd":
        lo, hi, k = int(a[1]), int(a[2]), max(1, jobs // 2)
        n = min(int(os.environ.get("STEP", 100)), max(1, (hi - lo + k - 1) // k))  # one machine has time for 100
        cmds = ["rnd %d %d" % (i, min(hi, i + n)) for i in range(lo, hi, n)]
    else:
        names = {"wincmp": WINDOWS, "gadcmp": GADGETS, "inpcmp": INPUTS[:-1], "reqcmp": REQUESTS}.get(PROG, SCENES) if a[0] == "scenes" else a
        k = max(1, jobs // 2) if len(names) > 3 and PROG not in ("inpcmp", "reqcmp") else len(names)
        cmds = [" ".join(names[i::k]) for i in range(k)]
    work = [(s, c) for c in cmds for s in ("show", "ours")]
    with cf.ThreadPoolExecutor(jobs) as ex:
        res = list(ex.map(run, work))
    if os.environ.get("KEEP"):  # both outputs, to look at
        for (side, c), r in zip(work, res):
            open(os.path.join(os.environ["KEEP"], side + c.replace(" ", "")), "w").write(r)
    wrong = total = 0
    for i, c in enumerate(cmds):
        x, y = (("\n" + r).replace("\ncase ", "\n== case ").split("\n== ") for r in res[2 * i:2 * i + 2])
        for r, side in ((res[2 * i], "3.1"), (res[2 * i + 1], "ours")):
            if "\nended" not in r:
                print("%s (%s) did not finish: %s" % (c, side, r[-200:].strip().split("\n")[-1]))
                wrong += 1
        if len(x) != len(y):
            print("%s: %d parts and %d" % (c, len(x) - 1, len(y) - 1))
            wrong += 1
        for p, q in zip(x[1:], y[1:]):
            total += 1
            if PROG == "reqcmp":
                p, q = known(p, q)
            if p.strip() != q.strip():
                wrong += 1
                if wrong <= int(os.environ.get("SHOW", 5)):
                    print("==", p.split("\n")[0])
                    tags = ""
                    for l, m in zip(p.split("\n"), q.split("\n")):
                        tags = l if l.startswith(" tags") else tags
                        if l != m:
                            print(tags) if tags else None
                            print(" 3.1 ", l[:280]); print(" ours", m[:280]); break
    print("%d compared, %d differ%s" % (total, wrong, ", points of pictures: %s" % sorted(odd) if odd else ""))
    sys.exit(wrong != 0)
