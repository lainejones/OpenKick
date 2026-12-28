#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""execcmp.py ORIGINAL.rom OURS.rom [CPU...] - tests/execapi.c under both in Copperline, each group of calls on a machine of its own; prints what is different. CPU: 68000 68020 68030 68040 68060"""
import concurrent.futures as cf, difflib, os, sys
import boottest as b
G = "memory lists format libraries tasks messages rest".split()

def one(a):
    k, rom, cpu, g = a; name = "xc-%d-%s-%s" % (k, cpu, g)
    m = [('profile = "A4000"', 'profile = "A500Plus"'), ('motherboard = "8M"', 'fast = "8M"')] if cpu == "68000" else [("[memory]", 'unimplemented = "native"\n\n[memory]')] if cpu == "68060" else []
    t = b.boot(os.path.abspath(rom), name, "Stack 20000\nTest:execapi >Test:o.txt %s\nEcho >>Test:o.txt done\n" % g, [b.OUT + "/execapi"], seconds=200 if cpu == "68000" else 60, cpu=cpu, fpu=cpu not in ("68000", "68060"), done=("o.txt", "done"), limit=90 if cpu == "68000" else 50, machine=m)
    f = os.path.join(t, "o.txt")
    return k, cpu, g, open(f, encoding="latin1").read().splitlines() if os.path.exists(f) else ["no output"]

if __name__ == "__main__":
    G = os.environ.get("ONLY", " ".join(G)).split(); cpus = sys.argv[3:] or ["68030"]; got = {}
    with cf.ThreadPoolExecutor(10) as ex:
        for k, c, g, t in ex.map(one, [(k, r, c, g) for c in cpus for g in G for k, r in enumerate(sys.argv[1:3])]): got[k, c, g] = t
    for c in cpus:
        for g in G:
            x, y = got[0, c, g], got[1, c, g]
            d = [l for l in difflib.unified_diff(x, y, "3.1", "ours", n=0, lineterm="") if l[:2] not in ("--", "++", "@@")]
            print("%s %-10s %d lines, %s" % (c, g, len(x), "the same" if not d else "%d differ" % len(d)) + ("" if "end" in x and "end" in y else "  NOT TO THE END: 3.1 %s, ours %s" % ("end" in x, "end" in y)))
            for w, z in (("31", x), ("ours", y)): open("%s/exec-%s-%s-%s.txt" % (b.OUT, c, g, w), "w", encoding="latin1").write("\n".join(z))
            for l in d[:30]: print("   ", ascii(l[:230]))
