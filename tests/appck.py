#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""appck.py ROM31 OURS [NAME...] - the programs of a 3.1 Workbench disk, one after the other, on both ROMs in Copperline (tests/appck.c): window, look, end, memory. Differences are listed,
the pictures are in out/apps/NAME.png, 3.1's at the left. NAME: only these. JOBS: machines at once (4), SIZE: programs per machine (7), WANT47: "GT40" or "ALL", see tests/want47.c"""
import concurrent.futures as cf, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
from PIL import Image, ImageChops
APPS = [l.split(None, 2) for l in """
Clock 8 SYS:Utilities/Clock
More 8 SYS:Utilities/More S:Startup-Sequence
MultiView 12 SYS:Utilities/MultiView S:Startup-Sequence
Calculator 8 SYS:Tools/Calculator
CMD 6 SYS:Tools/CMD
GraphicDump 6 SYS:Tools/GraphicDump
IconEdit 12 SYS:Tools/IconEdit
InitPrinter 6 SYS:Tools/InitPrinter
KeyShow 8 SYS:Tools/KeyShow
Lacer 6 SYS:Tools/Lacer
MEmacs 8 SYS:Tools/MEmacs
PrepCard 8 SYS:Tools/PrepCard
PrintFiles 6 SYS:Tools/PrintFiles
ShowConfig 8 SYS:Tools/ShowConfig
AutoPoint 6 SYS:Tools/Commodities/AutoPoint
Blanker 8 SYS:Tools/Commodities/Blanker CX_POPUP=YES
ClickToFront 6 SYS:Tools/Commodities/ClickToFront
CrossDOS 8 SYS:Tools/Commodities/CrossDOS CX_POPUP=YES
Exchange 8 SYS:Tools/Commodities/Exchange
FKey 8 SYS:Tools/Commodities/FKey CX_POPUP=YES
MouseBlanker 6 SYS:Tools/Commodities/MouseBlanker
NoCapsLock 6 SYS:Tools/Commodities/NoCapsLock
Font 10 SYS:Prefs/Font
IControl 10 SYS:Prefs/IControl
Input 10 SYS:Prefs/Input
Locale 10 SYS:Prefs/Locale
Overscan 10 SYS:Prefs/Overscan
Palette 12 SYS:Prefs/Palette
Pointer 12 SYS:Prefs/Pointer
Printer 10 SYS:Prefs/Printer
PrinterGfx 10 SYS:Prefs/PrinterGfx
PrinterPS 10 SYS:Prefs/PrinterPS
ScreenMode 10 SYS:Prefs/ScreenMode
Serial 10 SYS:Prefs/Serial
Sound 10 SYS:Prefs/Sound
Time 10 SYS:Prefs/Time
WBPattern 12 SYS:Prefs/WBPattern
CLI 8 SYS:System/CLI
DiskCopy 8 SYS:System/DiskCopy DF0: TO DF0:
FixFonts 25 SYS:System/FixFonts
Format 8 SYS:System/Format DRIVE DF0: NAME x
Intellifont 10 SYS:System/Intellifont
NoFastMem 6 SYS:System/NoFastMem
RexxMast 6 SYS:System/RexxMast
Ed 8 C:Ed S:Startup-Sequence
RequestChoice 8 C:RequestChoice Title Body Yes No Cancel
RequestFile 10 C:RequestFile
ConClip 5 C:ConClip
BindDrivers 5 C:BindDrivers
CPU 5 C:CPU
AddDataTypes 12 C:AddDataTypes LIST
IPrefs 5 C:IPrefs
SetFont 5 C:SetFont topaz 9
SetKeyboard 5 C:SetKeyboard usa1
LoadResource 5 C:LoadResource LIST
Version 5 C:Version FULL
""".strip().split("\n")]


# OS32=DRAWER: a system disk of 3.2 instead (its Startup-Sequence without LoadModule, which would put 3.2's modules in place of ours; it must run Test:autorun)
MORE = [l.split(None, 2) for l in """
TextEdit 14 SYS:Tools/TextEdit S:Startup-Sequence
NumericPad 8 SYS:Tools/Commodities/NumericPad
Asl 12 SYS:Prefs/Asl
DefaultIcons 14 SYS:Prefs/DefaultIcons
ReAction 14 SYS:Prefs/ReAction
Workbench 12 SYS:Prefs/Workbench
Find 14 SYS:System/Find
Help 14 SYS:System/Help
Installer 8 SYS:System/Installer
Mounter 12 SYS:System/Mounter
HDToolBox 14 SYS:Tools/HDToolBox
DAControl 5 C:DAControl
Info 5 C:Info
MountInfo 5 C:MountInfo DF0:
MD5Sum 5 C:MD5Sum C:Copy
Avail 5 C:Avail
Group 5 C:Group RAM:Disk.info 1
Search 6 C:Search S: Assign
""".strip().split("\n")]
if os.environ.get("OS32"):
    b.DISK = os.environ["OS32"]; APPS = [a for a in APPS if a[0] not in ("CMD", "Lacer", "MEmacs")] + MORE


def picture(p):
    if not os.path.exists(p) or os.path.getsize(p) < 100:
        return None
    d = open(p, "rb").read()
    w, h, n, std = (int.from_bytes(d[i:i + 2], "big") for i in (0, 2, 4, 6))
    if n > 8:
        return None
    pal, o, r = d[8:8 + 3 * (1 << n)], 8 + 3 * (1 << n), (w + 15) // 16 * 2
    im = Image.new("P", (w, h)); im.putpalette(pal)
    im.putdata([sum((d[o + (i * h + y) * r + (x >> 3)] >> (7 - (x & 7)) & 1) << i for i in range(n)) for y in range(h) for x in range(w)])
    return im.convert("RGB").resize((w, h * 2) if h < 300 else (w, h), 0)


def one(job):
    rom, side, k, apps = job
    run = "FailAt 30\nStack 20000\nC:LoadWB\nC:Wait 6\n" + ("C:Run >NIL: <NIL: Test:want47 %s\nC:Wait 1\n" % os.environ["WANT47"] if os.environ.get("WANT47") else "") + "".join("Echo >>Test:at.txt %s\nTest:appck %s %s %s >>Test:log.txt\nCopy >NIL: RAM:ap/#? Test:ap\nC:Delete >NIL: RAM:ap/#? QUIET\n" % (a[0], *a) for a in apps) + ("Test:want47 LOG >>Test:want.txt\n" if os.environ.get("WANT47") else "") + "Echo >>Test:log.txt finished\n"
    t = b.boot(rom, "ap%s%s%d" % ("32" if os.environ.get("OS32") else "", side, k), "C:MakeDir Test:ap\n" + run, [os.path.join(b.OUT, "appck")] + ([os.path.join(b.OUT, "want47")] if os.environ.get("WANT47") else []), 900, done=("log.txt", "\nfinished"), limit=int(os.environ.get("LIMIT", 280)))
    log = open(os.path.join(t, "log.txt"), encoding="latin1").read() if os.path.exists(os.path.join(t, "log.txt")) else ""
    r = {}
    for part in re.split(r"(?m)^(?=\w+:$)", log):
        n = part.split(":")[0]
        if any(a[0] == n for a in apps):
            f = os.path.join(t, "ap", n + ".out")
            r[n] = (part.replace("finished\n", ""), open(f, encoding="latin1").read()[:600] if os.path.exists(f) else "", os.path.join(t, "ap", n + ".pic"))
    return side, r


if __name__ == "__main__":
    roms, only = sys.argv[1:3], sys.argv[3:]
    apps = [a for a in APPS if not only or a[0] in only]
    size = int(os.environ.get("SIZE", 7)); parts = [apps[i:i + size] for i in range(0, len(apps), size)]
    os.makedirs(os.path.join(b.OUT, "apps"), exist_ok=True)
    res = {"a": {}, "b": {}}
    with cf.ThreadPoolExecutor(int(os.environ.get("JOBS", 4))) as ex:
        for side, r in ex.map(one, [(roms[s], "ab"[s], k, p) for k, p in enumerate(parts) for s in (0, 1)]):
            res[side].update(r)
    same = 0
    for a in apps:
        n = a[0]; x, y = res["a"].get(n), res["b"].get(n)
        if not x or not y:
            print("%s: %s" % (n, "no result on " + " and ".join(w for w, v in (("3.1", x), ("ours", y)) if not v))); continue
        p, q = picture(x[2]), picture(y[2]); far = -1
        if p and q:
            o = Image.new("RGB", (p.width + q.width + 8, max(p.height, q.height)), (255, 0, 0)); o.paste(p, (0, 0)); o.paste(q, (p.width + 8, 0)); o.save(os.path.join(b.OUT, "apps", n + ".png"))
            if p.size == q.size:
                far = sum(any(k) for k in ImageChops.difference(p.crop((0, 24, *p.size)), q.crop((0, 24, *q.size))).get_flattened_data())
        m = lambda s: re.sub(r"memory chip (-?\d+) fast (-?\d+)", lambda g: "memory %s" % ("lost" if int(g[1]) + int(g[2]) > 4000 else "ok"), s)
        ok = m(x[0]) == m(y[0]) and x[1] == y[1]; same += ok
        print("%s: %s, %s pixels differ" % (n, "same" if ok else "DIFFERENT", far))
        if not ok:
            print("  3.1:\n%s%s\n  ours:\n%s%s" % (x[0], x[1], y[0], y[1]))
    print("%d of %d the same" % (same, len(apps)))
