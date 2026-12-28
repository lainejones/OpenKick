# SPDX-License-Identifier: MPL-2.0
"""fsreq.py ROM... - the file system's requesters, in Copperline (68000, 1 MB of chip RAM): the disk is taken out of DF0: while a file is read and put in again
ten seconds later (Copperline makes it write protected then, so not while writing), the copy must be right; and a file with a damaged block (Cancel). AT: the seconds to take it out. Pictures in the middle and at the end: out/fsreq.png, 3.1's ROM first is a good idea."""
import concurrent.futures as cf
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
from PIL import Image

PAY = bytes((i * 7 + i // 251) & 255 for i in range(300000))


def disk(name, damage):
    p = os.path.join(b.OUT, "tmp", name + ".adf").replace("\\", "/")
    pay = os.path.join(b.OUT, "tmp", name + ".pay")
    open(pay, "wb").write(PAY)
    subprocess.run(["wsl", "-e", "bash", "-lc", 'cd "$(dirname "$(wslpath \'%s\')")"; ~/amitools-venv/bin/xdftool %s.adf format TestDisk ffs + write %s.pay pay' % (os.path.abspath(p), name, name)], check=True)
    d = bytearray(open(p, "rb").read())
    if damage:                                  # the first header of a file: its sum is wrong now
        for n in range(2, 1760):
            x = d[n * 512:n * 512 + 512]
            if x[:4] == b"\0\0\0\2" and x[508:] == b"\xff\xff\xff\xfd" and int.from_bytes(x[4:8], "big") == n:
                d[n * 512 + 330] ^= 0x55
                break
        else:
            raise SystemExit("no file on the disk")
    open(p, "wb").write(d)
    return p


def one(job):
    rom, what, at = job                         # at: the second in which the disk goes
    n = "fsreq-%s-%s%s" % (os.path.splitext(os.path.basename(rom))[0], what, at or "")
    p = disk(n, what == "damaged")
    if what == "out":
        run = "FailAt 30\nWait 2\nCopy DF0:pay Test:back\nEcho done >Test:t.txt\n"
        ev = ["--eject-disk-after", str(at), "DF0", "--insert-disk-after", str(at + 10), "DF0", p]
    else:
        run = "FailAt 30\nWait 2\nList DF0: ALL >Test:list.txt\nEcho done >Test:t.txt\n"
        ev = [x for t in (45, 52, 59, 66) for x in ("--mouse-to-after", str(t), "212", "123", "--click-after", str(t + 3), "left", "150")]
    mid = os.path.join(b.OUT, "tmp", n + "-mid.png")
    how = dict(cpu="68000", fpu=False, machine=[('profile = "A4000"', 'profile = "A500Plus"'), ('motherboard = "8M"\n', ""),
               ("[memory]", '[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = false\n\n[memory]' % p)])
    t = b.boot(rom, n, run, [], 100, args=[*ev, "--screenshot-after", str(at + 8 if at else 44), mid], **how)
    g = lambda f: open(os.path.join(t, f), "rb").read() if os.path.exists(os.path.join(t, f)) else b""
    ok = g("back") == PAY if what == "out" else b"done" in g("t.txt")
    print(n, "finished" if b"done" in g("t.txt") else "NOT finished", ("the file is right" if ok else "THE FILE IS WRONG") if what == "out" else "", flush=True)
    return mid, os.path.join(b.OUT, "boot", n + ".png")


if __name__ == "__main__":
    T = [int(x) for x in os.environ.get("AT", "30,36,42").split(",")]
    jobs = [(r, "out", t) for t in T for r in sys.argv[1:]] + [(r, "damaged", 0) for r in sys.argv[1:]]
    with cf.ThreadPoolExecutor(6) as ex:
        res = list(ex.map(one, jobs))
    im = Image.new("RGB", (2 * 480, 362 * len(res)))
    for k, r in enumerate(res):
        for i, f in enumerate(r):
            if os.path.exists(f):
                im.paste(Image.open(f).convert("RGB").resize((476, 358)), (i * 480, k * 362))
    im.save(os.path.join(b.OUT, "fsreq.png"))
