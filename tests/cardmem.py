#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""cardmem.py ORIGINAL.rom OURS.rom - an A1200 (Copperline) with a memory card in its slot at power-on, with different contents: when does it become memory of the system,
when a disk (tests/cardapi.c 3). Answers go to out/cardmem-31.txt and -ours.txt"""
import concurrent.futures as cf, os, shutil, subprocess, sys
import boottest as b, ctl
disk = bytes.fromhex("1303434953401900000002000000000143 6f6d6d6f646f726500416d6967610041140000000200 00 00fe0f00000 2ff0700000000000000420417015900 ffff".replace(" ", ""))
def lk(x): return bytes.fromhex("1303434953" + x)
fmt = lambda t=0, edc=0, off=0x200, n=0xffe00, bs=512, bl=2047: bytes([0x41, 20, t, edc]) + off.to_bytes(4, "little") + n.to_bytes(4, "little") + bs.to_bytes(2, "little") + bl.to_bytes(4, "little") + bytes(4)
C = {"blank": b"\xff" * 4096, "zero": bytes(4096), "disk": disk, "noise": bytes((i * 77 + 13) & 255 for i in range(4096)), "nothing in it": lk("ffff"), "version only": lk("4003000000ff"), "memory format": lk("") + fmt(1) + b"\xff\xff",
     "format 2": lk("") + fmt(2) + b"\xff\xff", "no geometry": lk("") + fmt() + b"\xff\xff", "small blocks": lk("") + fmt(bs=256, bl=4094) + b"\xff\xff", "checksum": lk("") + fmt(0, 9, n=0xffa00, bl=2036) + bytes([0x42, 4, 4, 1, 0xfd, 1]) + b"\xff\xff", "dos": b"DOS\0" + bytes(4092), "program": lk("9106001000000000ffff")}
def floppy():
    f = os.path.join(b.OUT, "tmp", "cardmem.adf")
    subprocess.run(["wsl", "-e", "bash", "-lc", "cd \"$(wslpath '%s')\" && printf 'cardapi 3\\n' >tmp/cm.ss && rm -f tmp/cardmem.adf; ~/amitools-venv/bin/xdftool tmp/cardmem.adf create + format Cards ffs + boot install + makedir S + makedir C + write cardapi C/cardapi + write tmp/cm.ss S/Startup-Sequence >/dev/null" % b.OUT.replace("\\", "/")], check=True)
    return f
def one(a):
    k, rom, n, size, d, adf = a; name = "cmem-%s-%s-%d" % (n.replace(" ", ""), size, k); T = os.path.join(b.OUT, "tmp", name)
    open(T + ".img", "wb").write(d + bytes((1 << 20 if size == "1M" else 4 << 20) - len(d))); shutil.copy(adf, T + ".adf")
    m = ctl.Machine(rom, "A1200", "68EC020", False, board="", more='[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = true\n' % os.path.abspath(T + ".adf").replace("\\", "/")); m("pcmcia.insert", card="sram", size=size, path=(T + ".img").replace("\\", "/")); t = ""
    for at in range(10, 41, 5):         # no host drives: they cannot write to memory on a card
        m.until(seconds=at); c = b"".join(m.mem(x, 65536) for x in range(0, 1 << 21, 65536)); i = c.find(b"CARDLOG:")
        if i >= 0: t = c[i + 8:i + 8200].split(b"\0")[0].decode("latin1")
        if "done" in t: break
    m("capture.screenshot", path=T + ".png"); m("pcmcia.eject"); m.close()
    return k, n + " " + size, (t or "NOTHING\n") + ("card changed\n" if open(T + ".img", "rb").read(512) != (d + bytes(512))[:512] else "")
def main():
    adf = floppy(); R = {}; L = [(n, "1M", d) for n, d in C.items()] + [("blank", "4M", C["blank"])]; sys.argv[3:] and L.__setitem__(slice(None), [x for x in L if x[0] in sys.argv[3:]])
    with cf.ThreadPoolExecutor(6) as ex:
        for k, n, t in ex.map(one, [(k, r, *x, adf) for x in L for k, r in enumerate(sys.argv[1:3])]): R[n, k] = t
    for k in (0, 1): open(os.path.join(b.OUT, "cardmem-%s.txt" % ("31", "ours")[k]), "w", newline="\n").write("".join("== %s\n%s" % (n, t) for (n, j), t in R.items() if j == k))
    for (n, k), t in R.items():
        if not k and (n, 1) in R: print("%-20s %s" % (n, "the same" if t == R[n, 1] else "DIFFERENT"))
if __name__ == "__main__": main()
