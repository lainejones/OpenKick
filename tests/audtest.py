#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""audtest.py [FROM TO [LANES]] [show N] [only orig|ours] - tests/audcmp.c in Copperline (3.1 ROM): 3.1's audio.device and ours, each in LANES machines at the same time;
prints the cases that differ. Logs: out/aud/orig.txt, ours.txt"""
import concurrent.futures as cf
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

O = os.path.join(b.OUT, "aud")
ROM = os.path.join(b.OUT, "..", "roms", "A4000.40.68.rom")


def run(kind, a, z):
    f = [os.path.join(b.OUT, "audcmp")] + ([os.path.join(b.OUT, "audio.raw")] if kind == "ours" else [])
    t = b.boot(ROM, "aud-%s-%d" % (kind, a), "Stack 40000\nFailAt 30\nTest:audcmp >Test:out.txt %s %d %d%s\n" % ("Test:audio.raw" if kind == "ours" else "orig", a, z, " " + os.environ["LIVE"] if "LIVE" in os.environ else ""), f, 2000,
               done=("out.txt", "\nended"), limit=int(os.environ.get("LIMIT", "85")))
    p = os.path.join(t, "out.txt")
    return open(p, encoding="latin1").read() if os.path.exists(p) else "(no output)"


def lost(p, q):
    """is the first difference a request that 3.1 never gives back, and ours does? From there on the two cannot be compared"""
    gone = set(re.findall(r"(r\d+) NEVER", "\n".join(p)))
    for x, y in zip(p, q):
        if x != y:
            extra = re.findall(r" <(r\d+) [^>]*>", y)
            return any(e in gone and "<%s " % e not in x for e in extra)
    return False


def cases(x):
    return {int(re.match(r"\d+", c).group()): c for c in x.split("--- case ")[1:]}


if __name__ == "__main__":
    arg = sys.argv[1:]
    show = int(arg[arg.index("show") + 1]) if "show" in arg else 3
    kinds = [arg[arg.index("only") + 1]] if "only" in arg else ["orig", "ours"]
    n = [int(x) for x in arg[:3] if x.isdigit()]
    a, z, lanes = (n + [0, 40, 1][len(n):])[:3]
    if sys.platform == "win32":
        import ctypes
        ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)
    os.makedirs(O, exist_ok=True)
    step = (z - a + lanes - 1) // lanes
    with cf.ThreadPoolExecutor(8) as ex:
        jobs = {k: [ex.submit(run, k, s, min(z, s + step)) for s in range(a, z, step)] for k in kinds}
        res = {k: "".join(j.result() for j in v) for k, v in jobs.items()}
    for k, x in res.items():
        open(os.path.join(O, k + ".txt"), "w", encoding="utf-8").write(x)
        c = cases(x)
        print("%s: %d of %d cases, %d finished, %d never came back; %s" % (k, len(c), z - a, x.count("\nended"), x.count("NEVER"), " ".join(x.split("\n")[:2])[:160]))
    if len(res) == 2:
        A, B = cases(res["orig"]), cases(res["ours"])
        bad = [k for k in sorted(set(A) | set(B)) if A.get(k, "").split("open count")[0] != B.get(k, "").split("open count")[0]]
        gone = [k for k in bad if lost(A.get(k, "").split("\n"), B.get(k, "").split("\n"))]
        bad = [k for k in bad if k not in gone]
        print("%d the same, %d up to a request that 3.1 loses, %d differences %s" % (len(A) - len(gone) - len(bad), len(gone), len(bad), bad[:30]))
        for k in bad[:show]:
            p, q = A.get(k, "").split("\n"), B.get(k, "").split("\n")
            i = next((i for i, (x, y) in enumerate(zip(p, q)) if x != y), min(len(p), len(q)))
            print("--- case %s\n   %s" % (k, "\n   ".join(x[:230] for x in p[1:i])))
            print("\n".join("A: " + x[:230] for x in p[i:i + 2]) + "\n" + "\n".join("B: " + x[:230] for x in q[i:i + 2]))
