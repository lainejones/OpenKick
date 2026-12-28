#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""gadtools.library beside 3.1's: the same scenes (gtcmp.c) with both, everything that the program prints is compared.

  python tests/gttest.py run TAG ROM LIBRARY [lores] [two]     one library's results, in out/gt/TAG.txt (eight emulators at once)
  python tests/gttest.py diff TAG1 TAG2 [-v] [SCENE...]          what differs, scene by scene

LIBRARY: gadtools.library is the one in the ROM; Test:oktools.library is our test build (out/oktools.library)."""
import concurrent.futures, difflib, os, re, sys, time
sys.path.insert(0, os.path.dirname(__file__))
import boottest

LANES = os.environ["SCENES"].split(",") if "SCENES" in os.environ else ["context button checkbox text number string cycle mx", "slider scroller listview palette generic bevel menu", "nogt attrs", "click drag vals", "hold", "menupick lvhook lvclick lvshow", "lvmore palgrid odd", "tall menu2 menu3 plain hits", "knob"]
OUT = "out/gt"


def one(tag, rom, lib, mode, i):
    name = "gt-%s-%d" % (tag, i)
    files = ["out/gtcmp"] + (["out/" + lib[5:]] if lib.startswith("Test:") else [])
    t = boottest.boot(rom, name, "Stack 40000\nTest:gtcmp %s %s >Test:a.txt\n" % (lib, " ".join(mode + [LANES[i]])), files, 400, done=("a.txt", "\nended"), limit=int(os.environ.get("LIMIT", "110")))
    p = os.path.join(t, "a.txt")
    return open(p, encoding="latin-1").read() if os.path.exists(p) else ""


def masked(block):
    """pictures without the insides of arrow and cycle buttons (their signs are our own drawings), and lines written out"""
    out, rects, at, y, last, origin = [], [], None, 0, None, (0, 0)
    for l in block:
        m = re.match(r"\s+\d+: (-?\d+),(-?\d+) (\d+)x(\d+) ", l)
        if l.startswith("made"):
            rects = []
        if m:
            at = tuple(map(int, m.groups()))
        elif re.match(r"\s+render image .* pick 0 .* data 1$", l) and at:
            x, y0, w, h = at
            rects.append((x + 3, y0 + 1, (x + w - 3 if w < 40 else x + 19), y0 + h - 1))
        m = re.match(r"\s+picture (-?\d+),(-?\d+) to ", l)
        if m:
            origin = int(m.group(1)), int(m.group(2))
            y = 0
        if l.endswith("style 1 ''"):
            continue
        if l.startswith("  |") or re.match(r"   =\d+$", l):
            n = 1
            if l.startswith("  |"):
                last = l
            else:
                n = int(l[4:])
            for _ in range(n):
                r = list(last[3:])
                for a, b, c, d in rects:
                    if b <= origin[1] + y < d:
                        for x in range(max(a - origin[0], 0), min(c - origin[0], len(r))):
                            r[x] = "?"
                out.append("  |" + "".join(r))
                y += 1
        else:
            out.append(l)
    return out


def short(d):
    """of two picture lines of the same length only the columns that differ"""
    out, i = [], 0
    while i < len(d):
        m = i
        while m < len(d) and d[m].startswith("-  |"):
            m += 1
        n = m - i
        new = d[m:m + n]
        if n and len(new) == n and all(l.startswith("+  |") for l in new) and all(len(a) == len(b) for a, b in zip(d[i:m], new)):
            for a, b in zip(d[i:m], new):
                c = [k for k in range(len(a)) if a[k] != b[k]][1:]
                if c:
                    out.append("  columns %d to %d: %s | %s" % (c[0] - 4, c[-1] - 4, a[c[0]:c[-1] + 1][:70], b[c[0]:c[-1] + 1][:70]))
            i = m + n
        else:
            if n:
                out += d[i:m]
                i = m
            else:
                if not d[i].startswith("   |"):
                    out.append(d[i])
                i += 1
    return out


def scenes(tag):
    d, s = {}, None
    for l in open("%s/%s.txt" % (OUT, tag), encoding="utf8"):
        l = l.rstrip("\n")
        if l.startswith("== "):
            s = d.setdefault(l[3:], [])
        elif s is not None and l != "ended":
            s.append(l)
    return {k: masked(v) for k, v in d.items()}


def main():
    if sys.argv[1] == "run":
        tag, rom, lib, mode = sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5:]
        t = time.time()
        with concurrent.futures.ThreadPoolExecutor(8) as ex:
            r = list(ex.map(lambda i: one(tag, rom, lib, mode, i), range(len(LANES))))
        os.makedirs(OUT, exist_ok=True)
        open("%s/%s.txt" % (OUT, tag), "w", encoding="utf8", newline="\n").write("".join(r))
        bad = [LANES[i] for i, x in enumerate(r) if "\nended" not in x]
        print("%s: %.0f s, not finished: %s" % (tag, time.time() - t, bad or "none"))
        return
    a, b = scenes(sys.argv[2]), scenes(sys.argv[3])
    verbose, want = "-v" in sys.argv, [x for x in sys.argv[4:] if x != "-v"]
    same = 0
    for s in a:
        if want and s not in want:
            continue
        d = [l for l in difflib.unified_diff(a[s], b.get(s, []), lineterm="", n=2 if verbose else 0) if not l.startswith(("---", "+++"))]
        n = sum(l[0] in "+-" for l in d)
        same += not n
        if n:
            print("%-10s %d of %d lines differ" % (s, n, len(a[s])))
            if verbose:
                print("\n".join(short(d)))
    print("%d scenes the same" % same)


main()
