#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""cdiskcmp.py ORIGINAL.rom OURS.rom [SCENE...] - tests/cdiskapi.c in an emulated A1200 (Copperline) with memory cards of different formats. Answers: out/cdisk-SCENE-31.txt, -ours.txt"""
import concurrent.futures as cf, os, sys
import boottest as b, ctl, cardcmp
from cardmem import lk, fmt, disk
geo = lambda s, h, c: bytes([0x42, 4, s, h]) + c.to_bytes(2, "little")
C = {"none": None, "disk": disk, "readonly": disk, "nogeo": lk("") + fmt() + b"\xff\xff", "sum": lk("") + fmt(0, 9, n=0xffa00, bl=2036) + geo(4, 1, 509) + b"\xff\xff", "crc": lk("") + fmt(0, 0x12, n=0xffa00, bl=2036) + geo(4, 1, 509) + b"\xff\xff",
     "small": lk("") + fmt(bs=128, bl=8188) + b"\xff\xff", "256": lk("") + fmt(bs=256, bl=4094) + b"\xff\xff", "big": lk("") + fmt(off=1024, bs=1024, bl=1023, n=0xffc00) + b"\xff\xff", "memfmt": lk("") + fmt(1) + b"\xff\xff",
     "few": lk("") + fmt(bl=100, n=51200) + geo(10, 2, 5) + b"\xff\xff", "many": lk("") + fmt(bl=4000, n=2048000) + b"\xff\xff", "short": lk("") + bytes([0x41, 12]) + fmt()[2:14] + b"\xff\xff", "odd": lk("") + fmt(bs=300, bl=100) + b"\xff\xff",
     "dev": bytes.fromhex("1303434953 0103 53 0d ff".replace(" ", "")) + fmt() + b"\xff\xff"}
def one(a):
    k, rom, s = a; name = "cdisk-%s-%d" % (s, k); W = s[:2] == "go"
    b.boot(os.path.abspath(rom), name, "Test:cdiskapi >Test:o.txt %s\nEcho >>Test:o.txt end\n" % ("30" if s == "go" else "30 x" if W else ""), [b.OUT + "/cdiskapi"], seconds=0, cpu="68EC020", fpu=False, limit=1, machine=cardcmp.SLOT)
    t = os.path.join(b.OUT, "boot", name); o = os.path.join(t, "test", "o.txt"); img = os.path.join(t, "card.img").replace("\\", "/")
    if os.path.exists(o): os.remove(o)
    d = C["disk" if W else s]; m = ctl.Machine(os.path.join(t, "machine.toml")); get = lambda: open(o, errors="replace").read() if os.path.exists(o) else ""
    if d: open(img, "wb").write(d + bytes((i * 5 ^ i >> 7) & 255 for i in range(len(d), 1 << 20)))
    put = lambda **q: m("pcmcia.insert", card="sram", size="1M", path=img, **q)
    if d and not W: put(read_only=s == "readonly")
    if W:
        at = 12; m.until(seconds=at)
        for x in ("put", "out", "put", "out", "ro", "out", "put"):
            put() if x == "put" else put(read_only=True) if x == "ro" else m("pcmcia.eject"); at += 4; m.until(seconds=at)
        m.until(seconds=at + 14)
    else:
        for at in range(8, 90, 4):
            m.until(seconds=at)
            if "\nend" in get(): break
    m("pcmcia.eject"); m.close(); return k, s, get().splitlines()
def safe(a):
    try: return one(a)
    except Exception as e:
        o = os.path.join(b.OUT, "boot", "cdisk-%s-%d" % (a[2], a[0]), "test", "o.txt"); return a[0], a[2], (open(o, errors="replace").read().splitlines() if os.path.exists(o) else []) + ["EMULATOR GONE " + str(e)[-150:]]
def main():
    R = {}; S = sys.argv[3:] or list(C) + ["go", "go2"]
    with cf.ThreadPoolExecutor(8) as ex:
        for k, s, t in ex.map(safe, [(k, r, s) for s in S for k, r in enumerate(sys.argv[1:3])]): R[s, k] = t; open(os.path.join(b.OUT, "cdisk-%s-%s.txt" % (s, ("31", "ours")[k])), "w", newline="\n").write("\n".join(t))
    for (s, k), t in R.items():
        if k: continue
        o = R.get((s, 1)); 
        if o is None: print(s, len(t)); continue
        d = [(x, y) for x, y in zip(t, o) if x != y]; print("%-9s %d lines, %s" % (s, len(t), "%d differ" % (len(d) + abs(len(t) - len(o))) if d or len(t) != len(o) else "the same"))
        for x, y in d[:int(os.environ.get("N", 12))]: print("   -", x[:230]); print("   +", y[:230])
if __name__ == "__main__": main()
