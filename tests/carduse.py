#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""carduse.py ROM - a prepared memory card in use (Copperline, A1200): put in while the machine runs, formatted, files on it, out and in again, the files compared, then a start from it"""
import os, sys, time
import boottest as b, ctl, cardcmp, cardmem
RUN = """Wait 9
Echo "Test:go1" >Test:one
Format DRIVE CC0: NAME Card FFS NOICONS <Test:cr >Test:f.txt
Install CC0:
Copy C:[A-L]#? CC0:C ALL QUIET
MakeDir CC0:S CC0:Libs
Echo "Echo >SYS:hello started from the card*NInfo >SYS:info*N" >CC0:S/Startup-Sequence
Info >Test:i1.txt
Echo >Test:two ok
Wait 14
Copy CC0:C Test:back ALL QUIET
Info >Test:i2.txt
Echo >Test:three ok
"""
TAG = sys.argv[2] if len(sys.argv) > 2 else "x"
def main():
    rom = os.path.abspath(sys.argv[1]); name = "carduse" + TAG; t = b.boot(rom, name, RUN, [], seconds=0, cpu="68EC020", fpu=False, limit=1, machine=cardcmp.SLOT); T = os.path.join(t, "") if os.path.isdir(t) else t
    P = lambda f: os.path.join(t, f); img = os.path.abspath(os.path.join(b.OUT, "tmp", "carduse%s.img" % TAG)).replace("\\", "/"); open(img, "wb").write(cardmem.disk + bytes((1 << 20) - len(cardmem.disk))); open(P("cr"), "w").write("\n")
    import shutil
    for f in ("one", "two", "three", "f.txt", "i1.txt", "i2.txt"): os.path.exists(P(f)) and os.remove(P(f))
    shutil.rmtree(P("back"), ignore_errors=True)
    m = ctl.Machine(os.path.join(os.path.dirname(t), "machine.toml")); ins = lambda: m("pcmcia.insert", card="sram", size="1M", path=img)
    def till(f, s, e):
        while s < e and not os.path.exists(P(f)): s += 1; m.until(seconds=s)
        return s
    m.until(seconds=6); ins(); s = till("two", 6, 90); print("written after", s); m.until(seconds=s + 3); m("capture.screenshot", path=os.path.abspath(b.OUT + "/tmp/" + TAG + "1.png")); m("pcmcia.eject"); m.until(seconds=s + 6); m("capture.screenshot", path=os.path.abspath(b.OUT + "/tmp/" + TAG + "2.png")); ins(); s = till("three", s + 6, s + 60); m.until(seconds=s + 1); print("read back at", s); m("pcmcia.eject"); m.close()
    print(open(P("f.txt"), errors="replace").read()[-200:]); rd = lambda f: open(P(f), errors="replace") if os.path.exists(P(f)) else []; print([l for l in rd("i1.txt") if "CC0" in l], [l for l in rd("i2.txt") if "CC0" in l])
    A = {}; 
    os.makedirs(P("back"), exist_ok=True)
    for d in (os.path.join(os.path.dirname(t), "sys", "C"), P("back")): A[d] = {f: open(os.path.join(d, f), "rb").read() for f in os.listdir(d) if os.path.isfile(os.path.join(d, f)) and not f.startswith(".") and f[:1].upper() in "ABCDEFGHIJKL" and not f.endswith("_UAEFSDB.___")}
    x, y = A.values(); print(len(x), "files,", sum(map(len, x.values())), "bytes:", "all the same" if all(x[k] == y.get(k) for k in x) else "DIFFERENT %s" % [k for k in x if x[k] != y.get(k)][:9])
    m = ctl.Machine(rom, "A1200", "68EC020", False, board=""); m("pcmcia.insert", card="sram", size="1M", path=img); m.until(seconds=20); m("capture.screenshot", path=os.path.abspath(b.OUT + "/tmp/" + TAG + "3.png")); m("pcmcia.eject"); m.close()
    d = open(img, "rb").read(); print("start from the card:", b"\xfdstarted from the card\n" in d and b"\xfd\nMounted disks" in d)
main()
