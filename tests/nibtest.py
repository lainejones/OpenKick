#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""nibtest.py ROM... - NewIcons and Birdie with the Workbench of each ROM: one picture, out/nib.png, a row for each ROM.
NEWICONS= the unpacked drawer of a NewIcons version (C, LIBS), BIRDIE= the drawer with Birdie and its Patterns; neither is in this repository. ONLY= names of cases"""
import boottest as b
import concurrent.futures as cf
import glob
import os
import shutil
import sys

import iconcol
from PIL import Image

DEPTH = int(os.environ.get("DEPTH", 0))      # of the Workbench's screen; else the disk's
NI, BI = os.environ.get("NEWICONS"), os.environ.get("BIRDIE")
CASES = {
    "plain": "",
    "ni": "Run <>NIL: C:NewIcons\nC:Wait 3\n",
    "niset": "Copy Test:newicons.prefs ENV:\nCopy Test:newicons.prefs ENVARC:\nRun <>NIL: C:NewIcons\nC:Wait 3\n",
    "bi": "Run <>NIL: C:Birdie Test:pat.iff\nC:Wait 5\n",
    "bino": "Run <>NIL: C:Birdie Test:pat.iff NOICONBORDER\nC:Wait 5\n",
    "biflood": "Run <>NIL: C:Birdie Test:pat.iff NOICONBORDER FLOODMASKMWB\nC:Wait 5\n",
}


def ilbm(path, w=32, h=32):
    """a small pattern in 4 colours"""
    import struct
    row = b"".join(struct.pack(">I", 0xCCCCCCCC if y & 2 else 0x33333333) + struct.pack(">I", 0xF0F0F0F0 if y & 4 else 0x0F0F0F0F) for y in range(h))

    def ch(n, d):
        return n + struct.pack(">I", len(d)) + d + b"\0" * (len(d) & 1)
    d = b"ILBM" + ch(b"BMHD", struct.pack(">HHhhBBBBHBBhh", w, h, 0, 0, 2, 0, 0, 0, 0, 1, 1, w, h)) + ch(b"CMAP", bytes((170, 170, 170, 0, 0, 0, 255, 255, 255, 102, 136, 187))) + ch(b"BODY", row)
    open(path, "wb").write(b"FORM" + struct.pack(">I", len(d)) + d)


def prepare(sys_):
    if DEPTH:
        for d in ("Prefs/Env-Archive/Sys",):
            os.makedirs(os.path.join(sys_, d), exist_ok=True)
            open(os.path.join(sys_, d, "screenmode.prefs"), "wb").write(iconcol.screenmode(DEPTH))
    if NI:
        for f in glob.glob(os.path.join(NI, "C", "*")):
            shutil.copy(f, os.path.join(sys_, "C"))
        shutil.copy(os.environ.get("NILIB") or glob.glob(os.path.join(NI, "LIBS", "020*", "*"))[0], os.path.join(sys_, "Libs", "newicon.library"))
    if BI:
        shutil.copy(os.path.join(BI, "Birdie"), os.path.join(sys_, "C"))


def one(rom, c):
    n = "nib%s-%s-%s" % (DEPTH or "", c, os.path.basename(os.path.dirname(os.path.abspath(rom))) + "-" + os.path.splitext(os.path.basename(rom))[0])
    ilbm(os.path.join(b.OUT, "pat.iff"))
    files = [os.path.join(b.OUT, "pat.iff")] + ([os.environ["NIPREFS"]] if c == "niset" else []) + glob.glob(os.path.join(os.environ.get("ICONS", "-"), "*.info"))
    b.boot(rom, n, "FailAt 30\n" + CASES[c], files, seconds=int(os.environ.get("SEC", 45)), prepare=prepare,
           args=["--mouse-to-after", "30", "45", "165", "--click-after", "31", "left", "80", "--click-after", "31.3", "left", "80"])
    p = os.path.join(b.OUT, "boot", n + ".png")
    return Image.open(p).convert("RGB") if os.path.exists(p) else Image.new("RGB", (720, 540))


if __name__ == "__main__":
    roms = sys.argv[1:]
    cases = os.environ.get("ONLY", "plain " + ("ni " if NI else "") + ("bi bino biflood" if BI else "")).split()
    with cf.ThreadPoolExecutor(7) as ex:
        got = {(r, c): ex.submit(one, r, c) for r in roms for c in cases}
    o = Image.new("RGB", (480 * len(cases), 360 * len(roms)))
    for (r, c), f in got.items():
        o.paste(f.result().resize((480, 360)), (480 * cases.index(c), 360 * roms.index(r)))
    o.save(os.path.join(b.OUT, "nib%s.png" % (DEPTH or "")))
    print("out/nib%s.png:" % (DEPTH or ""), " ".join(cases))
