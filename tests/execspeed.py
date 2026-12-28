#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""execspeed.py ORIGINAL.rom OURS.rom CPU... - tests/execspeed.c under both in Copperline, side by side in microseconds; with CPU = alert: pictures of an alert under both (out/boot/xa-*.png)"""
import concurrent.futures as cf, os, sys
import boottest as b
def one(a):
    k, rom, c = a; al = c.startswith("alert"); cpu = "68030" if al else c
    m = [('profile = "A4000"', 'profile = "A500Plus"'), ('motherboard = "8M"', 'fast = "8M"')] if cpu == "68000" else []
    t = b.boot(os.path.abspath(rom), "%s-%d-%s" % ("xa" if al else "xs", k, c.replace(":", "")), "Test:execspeed >Test:o.txt %s\nEcho >>Test:o.txt done\n" % c[6:], [b.OUT + "/execspeed"], seconds=25 if al else 90, cpu=cpu, fpu=False, done=None if al else ("o.txt", "done"), limit=60, machine=m)
    f = t + "/o.txt"; return k, c, open(f).read().splitlines() if os.path.exists(f) else []
if __name__ == "__main__":
    R = {}
    with cf.ThreadPoolExecutor(6) as ex:
        for k, c, t in ex.map(one, [(k, r, c) for c in sys.argv[3:] for k, r in enumerate(sys.argv[1:3])]): R[k, c] = t
    for c in sys.argv[3:]:
        if c.startswith("alert"): print(c, R[0, c], R[1, c]); continue
        print("%-28s %10s %10s" % (c, "3.1", "ours"))
        for x, y in zip(R[0, c], R[1, c]):
            if x != "done": p, q = float(x[28:]) / 100, float(y[28:]) / 100; print("%-28s %10.2f %10.2f %6d %%" % (x[:28], p, q, 100 * q / p))
