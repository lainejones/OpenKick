# SPDX-License-Identifier: MPL-2.0
"""diskev.py ROM... - tests/diskev.c in Copperline: the events and messages when a floppy is taken out, put in, inhibited, renamed, formatted. Prints every ROM's answers, or
what differs if there are two. Then pictures of the Workbench with the disk in, out, in again, and one without a file system: out/diskev.png. BOOT: the first letters of that one"""
import concurrent.futures as cf
import difflib
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b


def one(job):
    rom, what = job
    n = "diskev%s-%s-%s" % (os.environ.get("BOOT", ""), os.path.splitext(os.path.basename(rom))[0], what)
    p = os.path.abspath(os.path.join(b.OUT, "tmp", n + ".adf")).replace("\\", "/")
    shutil.copy(os.path.join(b.OUT, "fs", "DOS1.adf"), p)
    blank = p[:-4] + "-blank.adf"
    open(blank, "wb").write(os.environ.get("BOOT", "").encode().ljust(901120, b"\0"))
    how = dict(cpu="68000", fpu=False, machine=[('profile = "A4000"', 'profile = "A500Plus"'), ('motherboard = "8M"\n', ""),
               ("[memory]", '[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = false\n\n[memory]' % p)])
    if what == "events":
        t = b.boot(rom, n, "Stack 20000\nFailAt 30\nTest:diskev 85 %s>Test:out.txt\n" % ("mount " if "MOUNT" in os.environ else ""), [os.path.join(b.OUT, "diskev")], 205, args=["--eject-disk-after", "110", "DF0", "--insert-disk-after", "122", "DF0", p, "--eject-disk-after", "136", "DF0", "--insert-disk-after", "145", "DF0", blank], **how)
        q = os.path.join(t, "out.txt")
        return open(q, encoding="latin1").read() if os.path.exists(q) else "(no output)\n"
    a, r = ["--eject-disk-after", "45", "DF0", "--insert-disk-after", "54", "DF0", p, "--eject-disk-after", "67", "DF0", "--insert-disk-after", "75", "DF0", blank], []
    for s in (44, 53, 66, 88):
        r.append(os.path.join(b.OUT, "tmp", "%s-%d.png" % (n, s)))
        a += ["--screenshot-after", str(s), r[-1]]
    b.boot(rom, n, "Echo a >Test:t\n", [], 90, args=a, **how)
    return r


if __name__ == "__main__":
    roms = sys.argv[1:]
    with cf.ThreadPoolExecutor(8) as ex:
        res = list(ex.map(one, [(r, w) for w in ("events", "icons") for r in roms]))
    e, pics = res[:len(roms)], res[len(roms):]
    if len(roms) == 2 and not os.environ.get("ALL"):
        print("\n".join(difflib.unified_diff(e[0].split("\n"), e[1].split("\n"), "3.1", "ours", lineterm="", n=1)) or "events and messages: the same")
    else:
        print("\n".join("### %s\n%s" % x for x in zip(roms, e)))
    from PIL import Image
    im = Image.new("RGB", (1200, 200 * len(roms)))
    for k, r in enumerate(pics):
        for i, f in enumerate(r):
            im.paste(Image.open(f).convert("RGB").crop((0, 0, 300, 400)).resize((296, 196)), (i * 300, k * 200))
    im.save(os.path.join(b.OUT, "diskev%s.png" % os.environ.get("BOOT", "")))
