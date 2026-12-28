#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""cardcmp.py ORIGINAL.rom OURS.rom [none cf wait watch cis covered] - tests/cardapi.c in an emulated A1200 (Copperline) under both ROMs: without a card, with a memory card, with a CompactFlash
card, while cards come and go, and with fast RAM where the card's memory would be. The lines go to out/card-SCENE-31.txt and -ours.txt"""
import concurrent.futures as cf, os, sys, time
import boottest as b, ctl
MODEL, CPU = os.environ.get("MODEL", "A1200 68EC020").split()
SLOT = [('profile = "A4000"', 'profile = "%s"' % MODEL), ('motherboard = "8M"\n', "")]
def image():
    f = os.path.join(b.OUT, "tmp", "card.img")
    if not os.path.exists(f): open(f, "wb").write(bytes(8 << 20))
    return f
def one(a):
    k, rom, s = a; name = "card-%s-%d" % (s, k); args = {"sram": ["--pcmcia-sram", "1M"], "cf": ["--pcmcia-cf", image()], "covered": ["--pcmcia-cf", image()]}.get(s, []); A = SLOT if s != "covered" else SLOT[:1] + [('motherboard = "8M"', 'fast = "8M"')]
    run = "Test:cardapi >Test:o.txt %s\nEcho >>Test:o.txt done\n" % ({"wait": "28", "watch": "1", "cis": "2"}.get(s, ""))
    f = lambda t: open(t + "/o.txt", errors="replace").read().splitlines() if os.path.exists(t + "/o.txt") else []
    if s not in ("wait", "watch", "cis", "covered"): return k, s, f(b.boot(os.path.abspath(rom), name, run, [b.OUT + "/cardapi"], seconds=100, cpu=CPU, fpu=False, limit=100, done=("o.txt", "done"), args=args, machine=A))
    t = b.boot(os.path.abspath(rom), name, run, [b.OUT + "/cardapi"], seconds=1, cpu=CPU, fpu=False, limit=60, machine=A)
    if os.path.exists(t + "/o.txt"): os.remove(t + "/o.txt")
    m = ctl.Machine(os.path.join(b.OUT, "boot", name, "machine.toml"))
    for at in range(1, 60):
        m.until(seconds=at)
        if os.path.exists(t + "/o.txt") and "map" in open(t + "/o.txt").read(): break
    if s == "cis": m("pcmcia.insert", card="sram", size="1M"); m.until(seconds=at + 25); m.close(); return k, s, f(t)
    if s == "watch":
        for step in (("insert", dict(card="sram", size="1M")), ("eject", {}), ("insert", dict(card="sram", size="1M")), ("eject", {}), ("insert", dict(card="sram", size="1M"))):
            m("pcmcia." + step[0], **step[1]); at += 2 if step[0] == "insert" or at % 2 else .05; m.until(seconds=at)
        m.until(seconds=at + 14); m.close(); return k, s, f(t)
    for step in (("insert", dict(card="sram", size="1M")), ("eject", {}), ("insert", dict(card="sram", size="128K")), ("insert", dict(card="sram", size="512K")), ("eject", {}), ("insert", dict(card="cf", path=image())), ("eject", {}), ("insert", dict(card="sram", size="256K", read_only=True))):
        at += 2; m("pcmcia." + step[0], **step[1]); m.until(seconds=at)
    m.until(seconds=at + 24); m.close(); return k, s, f(t)
def main():
    R = {}
    with cf.ThreadPoolExecutor(6) as ex:
        for k, s, t in ex.map(one, [(k, r, s) for s in sys.argv[3:] or ("none", "cf", "wait", "watch", "cis", "covered") for k, r in enumerate(sys.argv[1:3])]):
            R[k, s] = t; open(os.path.join(b.OUT, "card-%s-%s.txt" % (s, ("31", "ours")[k])), "w", newline="\n").write("\n".join(t))
    for (k, s), t in R.items():
        if k: continue
        o = R.get((1, s), []); d = [(x, y) for x, y in zip(t, o) if x != y]; print("%-5s %d lines, %s" % (s, len(t), "%d differ" % (len(d) + abs(len(t) - len(o))) if d or len(t) != len(o) else "the same"), "" if "done" in t[-1:] or s == "wait" else "NOT TO THE END")
        for x, y in d[:int(os.environ.get("N", 12))]: print("   -", x[:230]); print("   +", y[:230])
if __name__ == "__main__": main()
