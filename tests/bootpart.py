#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""bootpart.py ROM... - does the ROM's scsi.device respect what the partition table says about starting?

The disk is out/ide31.hdf (tests/mkidedisk.sh) with OKS0, which has no system on it, moved to the front of the table:
  second    only OKB0 is bootable: it must start although it comes second
  priority  both are bootable, OKB0 has priority 1
  hidden    OKS0 says "do not mount": it must not be there
"""
import os
import struct
import sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hdtest as h
import boottest as b

FLAGS, PRI, NEXT = 5, 32 + 15, 4                # longs in a PART block
CASES = {"second": (0, 0), "priority": (1, 1), "hidden": (2, 0)}         # OKS0's flags, OKB0's priority


def disk(out, case):
    d = bytearray(open(os.path.join(b.OUT, "ide31.hdf"), "rb").read())

    def get(n):
        return list(struct.unpack(">128L", d[n * 512:n * 512 + 512]))

    def put(n, w):
        w[2] = 0
        w[2] = -sum(w[:w[1]]) & 0xffffffff
        d[n * 512:n * 512 + 512] = struct.pack(">128L", *w)
    at = next(n for n in range(16) if d[n * 512:n * 512 + 4] == b"RDSK")
    rdb = get(at)
    first = rdb[7]
    boot = get(first)
    second = boot[NEXT]
    other = get(second)
    assert d[first * 512 + 37:first * 512 + 41] == b"OKB0" and boot[FLAGS] & 1
    rdb[7], other[NEXT], boot[NEXT] = second, first, 0xffffffff
    other[FLAGS], boot[PRI] = CASES[case]
    put(at, rdb), put(first, boot), put(second, other)
    open(out, "wb").write(d)


def one(job):
    rom, case = job
    name = "part-%s-%s" % (os.path.splitext(os.path.basename(rom))[0], case)
    img = os.path.join(b.OUT, "hd", name + ".hdf")
    disk(img, case)
    _, o = h.start(rom, name, img, "FailAt 30\nInfo >Test:info\nAssign >Test:sys SYS: EXISTS\nCopy Test:info Test:o\nEcho >>Test:o \"*Nended\"\n", False, limit=70)
    os.remove(img)
    ok = "IdeBoot" in o and ("OKS0" in o) == (case != "hidden")
    return rom, case, ok, "nothing started" if "ended" not in o else " ".join(x.split()[0] for x in o.splitlines() if x[:3] in ("OKB", "OKS"))


if __name__ == "__main__":
    with ThreadPoolExecutor(3) as e:
        bad = 0
        for rom, case, ok, what in e.map(one, [(r, c) for r in sys.argv[1:] for c in CASES]):
            print("%-5s %-28s %-9s %s" % ("right" if ok else "WRONG", rom, case, what))
            bad += not ok
    sys.exit(bad > 0)
