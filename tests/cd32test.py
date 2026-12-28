#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""cd32test.py ROM EXTENDED [hd|cd=IMAGE|none ...] - an image for the CD32 in Copperline: start from the Workbench disk, from a CD, or with nothing in it (CD32 start screen).
Pictures and what the Workbench disk said in out/cd32."""
import concurrent.futures as cf, os, shutil, sys
import boottest as b
OUT = os.path.join(b.OUT, "cd32"); os.makedirs(OUT, exist_ok=True)

def nofloppy(sys_):
    """3.1's Startup-Sequence asks for DF0:, which a CD32 does not have, and waits for ever"""
    f = os.path.join(sys_, "S", "Startup-Sequence"); k = "C:AddBuffers >NIL: DF0: 15"
    t = open(f, encoding="latin1").read(); assert k in t
    open(f, "w", encoding="latin1", newline="\n").write(t.replace(k, "C:Assign >NIL: EXISTS DF0:\nIf NOT WARN\n  " + k + "\nEndIf"))

def one(rom, how):
    name = "cd32-%s-%s" % (os.path.splitext(os.path.basename(rom))[0], how.split("=")[0])
    m = [('profile = "A4000"', 'profile = "CD32"'), ('motherboard = "8M"\n', "")]
    if how != "hd":
        m.append(("bootpri = 6", "bootpri = -128"))
    pre = 'extended_rom = "%s"\n' % os.path.abspath(sys.argv[2]).replace("\\", "/")
    m.append(("\n[machine]", "\n" + pre + "\n[machine]"))
    if how.startswith("cd="):
        m.append(('volume = "Test"\nbootpri = -128\n', 'volume = "Test"\nbootpri = -128\n\n[cd]\nimage = "%s"\n' % how[3:]))
    lane = b.boot(rom, name, "Version >Test:v.txt\nResident >>Test:v.txt\nTest:chiprev >>Test:v.txt\nEcho done >>Test:v.txt\n", [os.path.join(b.OUT, "chiprev")], 40 if how == "hd" else 30, cpu="68EC020",
                  fpu=False, prepare=nofloppy, machine=m, done=None if how == "none" or os.environ.get("PIC") else ("v.txt", "done"), limit=70)
    d = os.path.join(b.OUT, "boot", name)
    if os.path.exists(d + ".png"): shutil.copy(d + ".png", os.path.join(OUT, name + ".png"))
    f = os.path.join(d, "test", "v.txt")
    log = open(os.path.join(d, "emulator.log"), errors="replace").read()
    return "%-34s %s" % (name, open(f, encoding="latin1").read()[:150].replace("\n", " | ") if os.path.exists(f) else "no Workbench; " + " ".join(l[-150:] for l in log.split("\n") if "rror" in l)[:300])

with cf.ThreadPoolExecutor(4) as ex:
    for r in ex.map(lambda h: one(sys.argv[1], h), sys.argv[3:] or ["hd", "none"]): print(r)
