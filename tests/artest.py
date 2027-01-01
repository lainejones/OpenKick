#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""artest.py CARTRIDGE.rom ROM... - a freezer cartridge in an A500 (68000, headless WinUAE), its button pressed while the Workbench is there.
Pictures after AT="6 24 34" seconds, one row for each ROM: out/artest.png. KEYS="..." another autorun"""
import concurrent.futures as cf
import os
import shutil
import subprocess
import sys

from PIL import Image

import boottest as b
import rig
from p96test import wsl

AT = [int(x) for x in os.environ.get("AT", "6 24 34").split()]
CFG = """cpu_model=68000
cpu_compatible=true
cpu_cycle_exact=false
chipset=%s
chipset_compatible=A500
chipmem_size=2
bogomem_size=2
fastmem_size=0
floppy0type=-1
nr_floppies=0
cachesize=0
ntsc=false
kickstart_rom_file=%s
cart_file=%s
filesystem2=rw,DH0:System:%s,0
filesystem2=rw,DH1:Test:%s,-128
sound_output=none
use_gui=no
gfx_width=720
gfx_height=568
gfx_lores=false
gfx_linemode=double
%s
"""


def one(cart, rom):
    n = "ar-%s-%s" % (os.path.basename(os.path.dirname(os.path.abspath(rom))), os.path.splitext(os.path.basename(rom))[0])
    lane = os.path.join(b.OUT, "boot", n)
    shutil.rmtree(lane, ignore_errors=True)
    sys_, test = os.path.join(lane, "sys"), os.path.join(lane, "test")
    shutil.copytree(rig.get("OK31"), sys_)
    os.makedirs(test)
    shutil.copy(os.path.join(b.OUT, "uaekey"), test)
    open(os.path.join(test, "autorun"), "w", newline="\n").write(os.environ.get("KEYS", "Wait 4|Echo ready >Test:ready|Test:uaekey >Test:key.txt SPC_FREEZEBUTTON 1|Wait 2|Echo after >Test:after").replace("|", "\n") + "\n")
    open(os.path.join(lane, "m.uae"), "w", encoding="latin1", newline="\n").write(CFG % (os.environ.get("CHIPSET", "ecs_agnus"), wsl(rom), wsl(cart) if cart != "-" else "", wsl(sys_), wsl(test), os.environ.get("MORE", "").replace("|", "\n")))
    home = "$H/okp96/" + n
    shots, last = "", 0
    for k, t in enumerate(AT):
        shots += "sleep %d; touch rtgshot0.req; sleep 1; cp rtgshot0.ppm '%s/shot%d.ppm'; " % (t - last, wsl(lane), k)
        last = t + 1
    s = "H=$HOME; mkdir -p \"%s\"; cd \"%s\"; rm -f rtgshot*; (%s) & HOME=\"%s\" PRISM_SHOTDIR=\"%s\" timeout %d $H/winuae/build/winuae -f '%s/m.uae' >uae.log 2>&1; cp uae.log '%s/'" % (home, home, shots, home, home, last + 3, wsl(lane), wsl(lane))
    subprocess.run(["wsl", "-e", "bash", "-c", s], capture_output=True, stdin=subprocess.DEVNULL, timeout=last + 60)
    got = []
    for k in range(len(AT)):
        try:
            got.append(Image.open(os.path.join(lane, "shot%d.ppm" % k)).convert("RGB"))
        except OSError:
            got.append(Image.new("RGB", (720, 568), (80, 0, 0)))
    return got


if __name__ == "__main__":
    roms = sys.argv[2:]
    with cf.ThreadPoolExecutor(6) as ex:
        rows = list(ex.map(lambda r: one(sys.argv[1], r), roms))
    o = Image.new("RGB", (480 * len(AT), 380 * len(roms)))
    for y, r in enumerate(rows):
        for x, i in enumerate(r):
            o.paste(i.resize((476, 376)), (480 * x, 380 * y))
    o.save(os.path.join(b.OUT, "artest.png"))
    print("out/artest.png", [i.size for i in rows[0]])
