#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""keeptest.py ROM - an image with SoftKick's "OKKP" address filled in must leave that memory alone (docs/softkick.md, GVP A530). Copperline, A500 Plus with a
68030 and 8 MB at $200000, once with and once without."""
import concurrent.futures as cf, os, struct, sys
import boottest as b

def one(keep):
    d = bytearray(open(sys.argv[1], "rb").read())
    if keep:
        at = [i for i in range(0, len(d) - 8, 4) if d[i:i + 8] == b"OKKP\0\0\0\0"]
        assert len(at) == 1, at
        d[at[0] + 4:at[0] + 8] = struct.pack(">I", 0x980000)
        d[-24:-20] = bytes(4)
        s = 0
        for (x,) in struct.iter_unpack(">I", d):
            s += x
            s = (s & 0xFFFFFFFF) + (s >> 32)
        d[-24:-20] = struct.pack(">I", ~s & 0xFFFFFFFF)
    rom = os.path.join(b.OUT, "keep%d.rom" % keep)
    open(rom, "wb").write(d)
    lane = b.boot(rom, "keep%d" % keep, "Avail >Test:a.txt\nEcho done >>Test:a.txt\n", [], 60, cpu="68030", fpu=False, done=("a.txt", "done"), limit=60,
                  machine=[('profile = "A4000"', 'profile = "A500Plus"'), ('motherboard = "8M"', 'fast = "8M"')])
    f = os.path.join(b.OUT, "boot", "keep%d" % keep, "test", "a.txt")
    return open(f).read() if os.path.exists(f) else "did not start"

with cf.ThreadPoolExecutor(2) as ex:
    r = list(ex.map(one, (0, 1)))
print(r[0], r[1], sep="\n")
m = [int([l for l in x.split("\n") if l.startswith("fast")][0].split()[3]) if "fast" in x else 0 for x in r]
print("OK" if m == [0x800000, 0x780000] or m[0] - m[1] == 0x80000 else "WRONG", m)
