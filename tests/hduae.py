#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""hduae.py ROM ADF_HD ADF_DD - writes the WinUAE machine "OpenKick hd NAME": two HD drives, the HD disk in DF0:, a DD disk in DF1:. Run it with run_gui_test (settle 130 s: the drives run at their real speed), then
hduae.py show ROM BIG - is big.bin, read from both, written back and read again, the same as BIG? HD images: xdftool x.hdf create chs=80,2,22 + format Work ffs + write big.bin"""
import hashlib
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mkuae as m

AUTO = """FailAt 30
Info >Test:info DF0:
Info >>Test:info DF1:
Copy >NIL: DF0:big.bin Test:h1
Copy >NIL: DF1:big.bin Test:d1
Copy >NIL: DF0:big.bin RAM:big
Copy >Test:c RAM:big DF0:big2
Copy >>Test:c RAM:big DF1:big2
Delete >NIL: RAM:big
Wait 4
Copy >NIL: DF0:big2 Test:h2
Copy >NIL: DF1:big2 Test:d2
Echo >Test:done "ended"
"""
name = lambda rom: os.path.splitext(os.path.basename(rom))[0]


def main():
    show = sys.argv[1] == "show"
    rom = sys.argv[2 if show else 1]
    test = m.testdir("hd", name(rom))
    if show:
        md5 = lambda p: hashlib.md5(open(p, "rb").read()).hexdigest() if os.path.exists(p) else ""
        want = md5(sys.argv[3])
        got = {f: md5(os.path.join(test, f)) == want for f in ("h1", "h2", "d1", "d2")}
        print(name(rom), " ".join("%s %s" % (k, "ok" if v else "WRONG") for k, v in got.items()), "(h: HD, d: DD, 1: read, 2: written and read)")
        for f in ("info", "c"):
            p = os.path.join(test, f)
            print(open(p, encoding="latin1").read() if os.path.exists(p) else "(no %s)" % f)
        return 0 if all(got.values()) else 1
    disks = []
    lane = os.path.join(m.ROOT, "out", "exe")
    for i, src in enumerate(sys.argv[2:4]):
        d = os.path.join(lane, "hduae-%s-df%d.adf" % (name(rom), i))
        shutil.copy(src, d)
        disks += ["floppy%d=%s" % (i, d), "floppy%dtype=1" % i, "floppy%dwp=false" % i]
    m.config("OpenKick hd " + name(rom), "030", os.path.relpath(os.path.abspath(rom), m.ROOT), test, "HD floppies", disks + ["nr_floppies=2", "floppy_speed=100"], autorun=AUTO)
    return 0


sys.exit(main())
