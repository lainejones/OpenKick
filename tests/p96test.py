#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""p96test.py ROM... - the Workbench on a Picasso96 screen in the headless WinUAE in WSL, alone and with NewIcons and Birdie: out/p96.png, a row for each ROM.
P96= a disk with Picasso96 and the uaegfx monitor, UAECFG= a configuration of that WinUAE to start from, WINUAE= its program (in WSL), MODE= the screen mode
(hex), DEPTH=; NEWICONS=, BIRDIE=, ICONS=, ONLY= as in nibtest.py; SPY=1 logs the blits, OUTSIDE=1 leaves the icons out. None of these files is in this repository"""
import concurrent.futures as cf
import glob
import os
import re
import shutil
import struct
import subprocess
import sys
import time

from PIL import Image

import iconcol
import nibtest
import rig

P96 = os.environ.get("P96", "")
MODE, DEPTH = int(os.environ.get("MODE", "50051303"), 16), int(os.environ.get("DEPTH", 24))
OUT = nibtest.b.OUT
SEC = int(os.environ.get("SEC", 45))
CASES = dict(nibtest.CASES, **{"biflood": "Run <>NIL: C:Birdie gx.ff0000.00ff00 NOICONBORDER FLOODMASKMWB\nC:Wait 5\n", "bigrad": "Run <>NIL: C:Birdie gx.ff0000.00ff00 NOICONBORDER\nC:Wait 5\n"})


def wsl(p):
    p = os.path.abspath(p).replace("\\", "/")
    return "/mnt/" + p[0].lower() + p[2:]


def one(rom, c):
    n = "p96-%s-%s" % (c, os.path.basename(os.path.dirname(os.path.abspath(rom))) + "-" + os.path.splitext(os.path.basename(rom))[0])
    lane = os.path.join(OUT, "boot", n)
    shutil.rmtree(lane, ignore_errors=True)
    sys_, test = os.path.join(lane, "sys"), os.path.join(lane, "test")
    shutil.copytree(rig.get("OK31"), sys_)
    run = CASES["niset"] if re.match(r"ni[0-9a-f]+$", c) else CASES[c]          # ni6: NewIcons with these flags, 4 is its RTG mode, 2 no borders
    os.makedirs(test)
    nibtest.prepare(sys_)
    for f in ("Libs/Picasso96", "Libs/Picasso96API.library", "Libs/cybergraphics.library", "Devs/Monitors/uaegfx", "Devs/Monitors/uaegfx.info", "Devs/Picasso96Settings"):
        s, d = os.path.join(P96, f), os.path.join(sys_, f)
        os.makedirs(os.path.dirname(d), exist_ok=True)
        if os.path.exists(s):
            (shutil.copytree if os.path.isdir(s) else shutil.copy)(s, d)
    os.makedirs(os.path.join(sys_, "Prefs/Env-Archive/Sys"), exist_ok=True)
    open(os.path.join(sys_, "Prefs/Env-Archive/Sys/screenmode.prefs"), "wb").write(iconcol.screenmode(DEPTH, MODE))
    if run == CASES["niset"]:
        open(os.path.join(test, "newicons.prefs"), "wb").write(struct.pack(">HIIII", 2, int(c[2:], 16), 0, 0, 0))
    nibtest.ilbm(os.path.join(test, "pat.iff"))
    for f in glob.glob(os.path.join(os.environ.get("ICONS", "-"), "*.info")):
        shutil.copy(f, test)
    open(os.path.join(test, "autorun"), "w", newline="\n").write("FailAt 30\n" + os.environ.get("FIRST", "").replace("|", "\n") + "\n" + run + "\nEcho ok >Test:ok\n")
    if os.environ.get("OUTSIDE"):               # the icons left out, on the Workbench's own window, spread over it
        names = sorted(os.path.basename(f)[:-5] for f in glob.glob(os.path.join(test, "*.info")))
        for k, f in enumerate(names):
            p = os.path.join(test, f + ".info")
            d = bytearray(open(p, "rb").read())
            if d[:2] == b"\xe3\x10":
                d[48] = 4 if d[48] not in (3, 4) else d[48]
                d[58:66] = struct.pack(">ii", 110 + k % 4 * 90, 10 + k // 4 * 80)
                open(p, "wb").write(d)
            open(os.path.join(test, f), "w").write("x")
        open(os.path.join(test, ".backdrop"), "w", newline="\n").write("".join(":%s\n" % f for f in names))
    if os.environ.get("SPY"):                   # the blits while the Workbench opens, in maskspy.txt
        shutil.copy(os.path.join(OUT, "maskspy"), test)
        open(os.path.join(test, "autorun"), "a", newline="\n").write("Run >NIL: <NIL: Test:maskspy >Test:maskspy.txt 8\nC:Wait 1\n")
    cfg = open(os.environ["UAECFG"], encoding="latin1").read()
    cfg = re.sub(r"(?m)^(filesystem2|uaehf\d+|kickstart_rom_file|kickstart_rom_file_id|kickstart_ext_rom_file|sound_output|statefile.*)=.*\n", "", cfg)
    cfg += "kickstart_rom_file=%s\nfilesystem2=rw,DH0:System:%s,0\nfilesystem2=rw,DH1:Test:%s,-128\nsound_output=none\n" % (wsl(rom), wsl(sys_), wsl(test))
    open(os.path.join(lane, "m.uae"), "w", encoding="latin1", newline="\n").write(cfg)
    s = "mkdir -p ~/okp96/%s; cd ~/okp96/%s; rm -f rtgshot*; (sleep %d; touch rtgshot0.req; sleep 2; cp rtgshot0.* %s/) & HOME=~/okp96/%s PRISM_SHOTDIR=~/okp96/%s timeout %d %s -f %s/m.uae >uae.log 2>&1; tail -n 5 uae.log" % (
        n, n, SEC, wsl(lane), n, n, SEC + 4, os.environ.get("WINUAE", "~/winuae/build/winuae"), wsl(lane))
    subprocess.run(["wsl", "-e", "bash", "-c", "H=$HOME; " + s.replace("~", "$H")], capture_output=True, stdin=subprocess.DEVNULL, timeout=SEC + 60)
    p = os.path.join(lane, "rtgshot0.ppm")
    try:
        return Image.open(p).convert("RGB")
    except OSError:
        return Image.new("RGB", (640, 480), (80, 0, 0))


if __name__ == "__main__":
    roms, cases = sys.argv[1:], os.environ.get("ONLY", "plain ni bino biflood").split()
    with cf.ThreadPoolExecutor(8) as ex:
        got = {(r, c): ex.submit(one, r, c) for r in roms for c in cases}
    o = Image.new("RGB", (480 * len(cases), 360 * len(roms)))
    for (r, c), f in got.items():
        o.paste(f.result().crop((0, 0, 480, 360)), (480 * cases.index(c), 360 * roms.index(r)))
    o.save(os.path.join(OUT, "p96.png"))
    print("out/p96.png:", " ".join(cases))
