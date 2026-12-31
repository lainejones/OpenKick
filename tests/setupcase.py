#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""setupcase.py [NAME ...] - what DiskSetup PREPARE must refuse, and drives beyond 4 GB behind tests/bigdrive.c. See the functions; docs/disksetup.md has the results."""
import concurrent.futures as cf
import os
import random
import re
import shutil
import subprocess
import sys

import bigtest
import boottest as b
import fscheck
import fstest as f
import setuptest as s

MB = 1 << 20
D = s.D
HEAD = "FailAt 30\nStack 8000\n"
TAIL = "Wait 5\necho >>Test:o \"*Nended\"\n"


def boot(name, img, script, rom=s.R31, files=(), more=(), limit=200):
    mach = dict(s.A4000)
    mach["machine"] = mach["machine"] + [("[memory]", '[ide]\nmaster = "%s"\n\n[memory]' % img.replace("\\", "/"))] + list(more)
    t = b.boot(rom, "case-" + name, HEAD + script + TAIL, [os.path.join(b.OUT, "DiskSetup"), *files], 7200, prepare=f.plain, args=("--jit", "--cpu-clock", "100"),
               done=("o", "\nended"), limit=limit, **mach)
    return t, lambda x: s.text(t, x)


def new(name, size=400 * MB):
    img = os.path.join(D, name + ".img")
    bigtest.sparse(img, size)
    return img


def ds(out, args):
    return "Test:DiskSetup >Test:%s %s\necho >>Test:%s \"*Nrc $RC\"\n" % (out, args, out)


def need(bad, get, x, *texts):
    for w in texts:
        if w not in get(x):
            bad.append("%s has no %r: %s" % (x, w, get(x)[-600:]))


P = "DEV=scsi.device:0 PREPARE "


def make_five():
    """a drive with five partitions, by the PC's build of the same program"""
    img = os.path.join(D, "five.img")
    if not os.path.exists(img):
        sh = "mkdir -p out/pc/a out/pc/ds && cp -r third_party/amipart/src third_party/amipart/host out/pc/a/ && cp src/disksetup/* out/pc/ds/ && make -C out/pc/a/host DS=../../ds amipart >/dev/null 2>&1; A=$PWD/out/pc/a/host/amipart; cd out/setup && $A IMAGE=five.img CREATE SIZE=400M INIT=NEW FORCE"
        for x in ("NAME=WB_2.x LOW=1 HIGH=60 TYPE=DOS3 VOLNAME=Workbench", "NAME=Work LOW=61 HIGH=120 TYPE=PFS3 VOLNAME=Programs", "NAME=Games LOW=121 HIGH=200 TYPE=DOS1 VOLNAME=Spiele",
                  "NAME=DH3 LOW=201 HIGH=260 TYPE=DOS7 VOLNAME=Dokumente_und_Bilder_1998", "NAME=Mac LOW=261 HIGH=300 TYPE=SFS0 VOLNAME=Rest"):
            sh += " && $A IMAGE=five.img ADDPART FORCE " + x
        subprocess.run(["wsl", "-e", "bash", "-c", sh], check=True, cwd=os.path.join(b.OUT, ".."), stdout=subprocess.DEVNULL, env=dict(os.environ, MSYS_NO_PATHCONV="1"))
    return img


def inuse():
    """the running system, an assign and a drawer that is somebody's current one: refused, and not a byte written"""
    bad, img = [], new("inuse")
    boot("inuse0", img, ds("a", P + "FORCE") + "Copy SYS: DH0: ALL CLONE QUIET\n")
    img2 = img + ".was"
    for rom, tag in ((s.R31, ""), (s.OURS, "-ours")):
        shutil.copy(img, img2)
        t, get = boot("inuse1" + tag, img, ds("a", P + "FORCE") + ds("b", P), rom=rom, more=[("bootpri = 6", "bootpri = -127")])
        need(bad, get, "a", "The running system", "Nothing was written", "\nrc 10")
        need(bad, get, "b", "The running system", "\nrc 10")
        t, get = boot("inuse2" + tag, img, "Assign X: DH1:\n" + ds("a", P + "FORCE") + "Assign X: REMOVE\nCD DH1:\n" + ds("b", P + "FORCE") + "CD SYS:\nRun >NIL: C:Wait >DH1:open 25\nC:Wait 1\n" + ds("c", P + "FORCE") + "Wait 25\n", rom=rom)
        need(bad, get, "a", "X: is assigned to a drawer on DH1:", "Nothing was written", "\nrc 10")
        need(bad, get, "b", "Files or drawers of DH1: are open", "\nrc 10")
        need(bad, get, "c", "Files or drawers of DH1: are open", "\nrc 10")
        x, y = s.table(img), s.table(img2)
        if x != y or s.crc(img, 0, x["DH0"][0]) != s.crc(img2, 0, x["DH0"][0]):
            bad.append("the table was changed")
    os.remove(img2)
    os.remove(img)
    return bad, []


def held():
    """the same for PFS3 and SFS: a current drawer, an open file; afterwards the volume works on, and without them the drive is prepared"""
    bad, note = [], []
    for rom, kind in [(r, k) for r in (s.R31, s.OURS) for k in ("PFS3", "SFS") if k == "PFS3" or s.SFS]:
        img = new("held")
        q = P + "TYPE=%s %sFORCE" % (kind, "FILE=Test:%s " % os.path.basename(s.SFS) if kind == "SFS" else "")
        t, get = boot("held-%s-%s" % (kind, "31" if rom == s.R31 else "ours"), img, ds("a", q) + "MakeDir DH1:drawer\nCD DH1:drawer\n" + ds("b", q) + "echo >DH1:drawer/f here\nCD SYS:\nRun >NIL: C:Wait >DH1:open 25\nC:Wait 1\n" + ds("c", q) + "Type >Test:f DH1:drawer/f\nC:Wait 28\n" + ds("d", q),
                      files=[s.SFS] if kind == "SFS" else [], rom=rom)
        need(bad, get, "a", "Done.")
        need(bad, get, "b", "Files or drawers of DH1: are open", "\nrc 10")
        need(bad, get, "c", "Files or drawers of DH1: are open", "\nrc 10")
        need(bad, get, "f", "here")
        need(bad, get, "d", "Done.", "\nrc 0")
        note.append(kind + (" 3.1" if rom == s.R31 else " OpenKick"))
        os.remove(img)
    return bad, note


def grown():
    """a volume grown with NOUNMOUNT stays inhibited until the restart, and its locks cannot be seen then: neither DELPART nor PREPARE may take it away. 3.2's FFS knows the packet that ends it, 3.1's and OpenKick's do not"""
    bad, note, disk, own = [], [], b.DISK, b.rig.get("ROM32")
    for rom, tag in ((s.R31, "31"), (s.OURS, "ours"), (own, "32")):
        if not rom:
            continue
        b.DISK = b.rig.get("SYS32") if rom == own else disk
        img = new("grown-" + tag)
        d = "DEV=scsi.device:0 "
        t, get = boot("grown-" + tag, img, ds("a", d + "INIT=NEW FORCE") + ds("b", d + "ADDPART NAME=NEW1 LOW=2 HIGH=60 TYPE=DOS3 VOLNAME=Neu FORCE") + "MakeDir NEW1:drawer\nWait 4\nCD NEW1:drawer\n" +
                      ds("g", d + "GROW NEW1 END NOUNMOUNT FORCE") + ds("p", P + "TYPE=FFS FORCE") + ds("x", d + "DELPART NAME=NEW1 FORCE") + "CD SYS:\n", rom=rom)
        need(bad, get, "g", "GROW: NEW1 grown", "\nrc 0")
        need(bad, get, "p", "NEW1: are open", "Nothing was written", "\nrc 10")
        need(bad, get, "x", "NEW1 still mounted", "\nrc 5")
        note.append(tag)
        os.remove(img)
    b.DISK = disk
    return bad, note


def workbench():
    """Workbench is up and shows the drive's disks; a window of one is not open: prepared all the same. FFS and PFS3 before, with 3.1 and with OpenKick"""
    bad, note = [], []
    for rom, tag in ((s.R31, "31"), (s.OURS, "ours")):
        for kind in ("FFS", "PFS3"):
            img = new("wb")
            n = "wb-%s-%s" % (tag, kind)
            t, get = boot(n, img, ds("a", P + "TYPE=%s FORCE" % kind) + "echo >DH0:x y\nRun >NIL: C:LoadWB DELAY\nC:Wait 12\n" + ds("b", P + "TYPE=FFS FORCE") + "Wait 3\nList >Test:l DH0: ALL\nInfo >Test:info\n", rom=rom)
            need(bad, get, "a", "Done.")
            need(bad, get, "b", "Done.", "\nrc 0")
            if "x " in get("l"):
                bad.append(n + ": the old file is still there")
            os.remove(img)
    return bad, note


def again():
    """drives with mounted partitions prepared once more, with each file system after each other, with 3.1 and with OpenKick; the last ones are filled and compared"""
    bad, note, top = [], [], s.testset()
    for rom, tag in ((s.R31, "31"), (s.OURS, "ours")):
        img = os.path.join(D, "again.img")
        shutil.copy(make_five(), img)
        run = ds("a", P + "TYPE=PFS3 FORCE") + "Copy Set: DH1: ALL QUIET\n" + ds("b", P + "TYPE=FFS SYSSIZE=50 FORCE") + "Copy Set: DH1: ALL QUIET\n" + ds("c", P + "TYPE=FFS SYSSIZE=90 WORKVOL=Data FORCE")
        run += "Copy Set: DH1: ALL QUIET\nInfo >Test:info\nMakeDir Test:back\nCopy DH1: Test:back ALL QUIET\n"
        t, get = boot("again-" + tag, img, run, rom=rom, more=[('volume = "Test"\nbootpri = -128\n', 'volume = "Test"\nbootpri = -128\n\n[[filesys]]\npath = "%s"\nvolume = "Set"\nbootpri = -128\n' % top.replace("\\", "/"))])
        for x in "abc":
            need(bad, get, x, "Done. The drive can be used now.", "\nrc 0")
        need(bad, get, "a", "Dokumente_und_Bilder_1998", "in use by DOS now")
        if s.tree(os.path.join(t, "back")) != s.tree(top):
            bad.append(tag + ": the files came back wrong")
        shutil.rmtree(os.path.join(t, "back"), ignore_errors=True)
        with open(img, "rb") as g:
            for n, x in s.table(img).items():
                g.seek(x[0])
                faults, tr = fscheck.check(g.read(x[1]))
                note.append("%s %s: %d entries" % (tag, n, len(tr)))
                if faults:
                    bad.append("%s %s: %s" % (tag, n, faults[:3]))
        os.remove(img)
    return bad, note


def wrong():
    """without FORCE, and with orders that make no sense: not a byte written"""
    bad, img = [], new("wrong")
    was = s.crc(img, 0, 400 * MB)
    sfs = "Test:" + os.path.basename(s.SFS) if s.SFS else "Test:DiskSetup"
    todo = [("", "Nothing was written", 5), ("TYPE=SFS FORCE", "Say where its file", 10), ("TYPE=XYZ FORCE", "", 5), ("SYSSIZE=1G FORCE", "can have", 10), ("SYSSIZE=2M FORCE", "4 MB is the least", 10),
            ("SYSSIZE=100 WORKSIZE=900M FORCE", "can have", 10), ("NAME=A:B FORCE", "names of the partitions", 10), ("SYSVOL=Work FORCE", "cannot both", 10), ("FILE=Test:DiskSetup FORCE", "", 10),
            ("FILE=" + sfs + " FORCE", "but not FFS" if s.SFS else "", 10), ("TYPE=DOS7 FORCE", "It needs version 46", 10), ("TYPE=PFS3 BLOCKSIZE=1024 FORCE", "512 bytes", 10),
            ("NAME=RAM: FORCE", "in use already", 10), ("INFO FORCE", "no other command", 5)]
    t, get = boot("wrong", img, "".join(ds("r%d" % i, P + x[0]) for i, x in enumerate(todo)), files=[s.SFS] if s.SFS else [])
    for i, x in enumerate(todo):
        need(bad, get, "r%d" % i, x[1], "\nrc %d" % x[2])
    if s.crc(img, 0, 400 * MB) != was:
        bad.append("the drive was written to")
    os.remove(img)
    return bad, ["%d orders" % len(todo)]


def big(how, kind):
    """20 GB behind a driver that knows NSD, TD64, both or neither: files on both partitions, nothing in the free part or the table changed"""
    bad, note, top = [], [], s.testset()
    size, name = 20000 * MB, "big-%s-%s" % (how, kind)
    img = new(name, size)
    noise = {at: random.Random(at).randbytes(MB) for at in (4 * 1024 * MB + 40 * MB, 9000 * MB, size - 2 * MB)}
    with open(img, "r+b") as g:
        for at, d in noise.items():
            g.seek(at)
            g.write(d)
    unit = bigtest.UNIT[how]
    q = "DEV=bigdrive.device:%d PREPARE TYPE=%s SYSSIZE=200 " % (unit, kind)
    run = "Copy Test:bigdrive.device DEVS:\n" + ds("a", q + "FORCE") + "Copy Set: DH0: ALL QUIET\nCopy Set: DH1: ALL QUIET\nMakeDir Test:b0 Test:b1\nCopy DH0: Test:b0 ALL QUIET\nCopy DH1: Test:b1 ALL QUIET\nInfo >Test:info\nTest:bigcount >Test:count %d\n" % unit
    t, get = boot(name, img, run, rom=s.OURS, files=[os.path.join(b.OUT, x) for x in ("bigdrive.device", "bigcount")],
                  more=[('volume = "Test"\nbootpri = -128\n', 'volume = "Test"\nbootpri = -128\n\n[[filesys]]\npath = "%s"\nvolume = "Set"\nbootpri = -128\n' % top.replace("\\", "/"))], limit=280)
    need(bad, get, "a", "Done. The drive can be used now.", "\nrc 0")
    for x in ("b0", "b1"):
        if s.tree(os.path.join(t, x)) != s.tree(top):
            bad.append(x + ": the files came back wrong")
        shutil.rmtree(os.path.join(t, x), ignore_errors=True)
    p = s.table(img)
    end = sum(p["DH1"][:2]) if "DH1" in p else 0
    if how == "none":
        need(bad, get, "a", "no commands for more than 4 GB")
        if end > 4096 * MB:
            bad.append("a partition beyond 4 GB")
    elif end < size - 100 * MB:
        bad.append("the drive is not used to its end: %d MB" % (end // MB))
    with open(img, "rb") as g:
        for at, d in noise.items():
            if at >= end:
                g.seek(at)
                if g.read(MB) != d:
                    bad.append("the free part at %d MB was written to" % (at // MB))
        g.seek(p["DH0"][0])
        if kind == "FFS":
            faults, tr = fscheck.check(g.read(p["DH0"][1]))
            bad += faults[:3]
    note.append("ends at %d MB; %s" % (end // MB, get("count").strip()))
    os.remove(img)
    return bad, note


def bootpri(img, value):
    """the boot priority of the first partition, and the block's checksum"""
    with open(img, "r+b") as g:
        head = g.read(512)
        at = int.from_bytes(head[28:32], "big") * 512
        g.seek(at)
        p = bytearray(g.read(512))
        p[188:192] = (value & 0xffffffff).to_bytes(4, "big")
        p[8:12] = bytes(4)
        p[8:12] = (-sum(int.from_bytes(p[i:i + 4], "big") for i in range(0, int.from_bytes(p[4:8], "big") * 4, 4)) & 0xffffffff).to_bytes(4, "big")
        g.seek(at)
        g.write(p)


def startdisk():
    """another hard disk the machine starts from: PREPARE warns, unless that disk has a higher priority; nothing from the PC's drawer"""
    bad = []
    a, c = new("start-a"), new("start-b")
    t, get = boot("startdisk-1", a, ds("o", P + "SYSSIZE=60 FORCE") + "Copy SYS: DH0: ALL CLONE QUIET\necho >>Test:o \"copied $RC\"\n")
    need(bad, get, "o", "Done.", "copied 0")
    if "This machine started from" in get("o"):
        bad.append("a warning without another start disk")
    for pri, words in ((0, ("started from DH0: (boot priority 0). DH2: gets 0", "may start from it instead")), (-5, ("started from DH0: (boot priority -5)", "and comes first")), (5, ())):
        bootpri(a, pri)
        t, get = boot("startdisk%d" % pri, a, "Assign >Test:assign.txt\n" + ds("o", P.replace(":0", ":1")),
                      more=[("bootpri = 6", "bootpri = -127"), ('[ide]\n', '[ide]\nslave = "%s"\n' % c.replace("\\", "/"))])
        need(bad, get, "o", "THE DRIVE GETS", "\nrc 5", *words)
        need(bad, get, "assign.txt", "System:")
        if not words and "This machine started from" in get("o"):
            bad.append("a warning though the start disk has priority 5")
    os.remove(a)
    os.remove(c)
    return bad, ""


def startfloppy():
    """SYS: on a floppy in DF1: (boot priority -10): nobody starts from that by itself, so PREPARE does not warn about another start disk"""
    bad, img = [], new("start-f")
    adf = os.path.join(b.OUT, "fs", "DOS1.adf").replace("\\", "/")
    t, get = boot("startfloppy", img, "Assign SYS: DF1:\nAssign >Test:assign.txt\n" + ds("o", P),
                  more=[("[memory]", '[floppy]\ndrives = 2\n\n[floppy.df1]\npath = "%s"\nwrite_protected = true\n\n[memory]' % adf)])
    need(bad, get, "o", "THE DRIVE GETS", "\nrc 5")
    if "This machine started from" in get("o"):
        bad.append("a warning though the system is on a floppy: " + get("o")[-300:])
    os.remove(img)
    return bad, re.findall(r"SYS +(.*)", get("assign.txt"))


def length():
    """drives whose driver's name has a wrong length in front of it (tests/devname.c), as one board's ROM makes them: PREPARE must still see that the drive is in use, and not write a byte"""
    bad, img = [], new("length")
    boot("length0", img, ds("a", P + "FORCE") + "Copy SYS: DH0: ALL CLONE QUIET\n")

    def one(k):
        i, n = k
        x = "%s.%d%d" % (img, i, n)
        shutil.copy(img, x)
        name = [os.path.join(b.OUT, "devname")]
        if i:
            t, get = boot("length-run%d" % n, x, "Test:devname %d DH0 DH1\n" % n + ds("a", P + "FORCE"), files=name, more=[("bootpri = 6", "bootpri = -127")])
            need(bad, get, "a", "The running system", "Nothing was written", "\nrc 10")
        else:
            t, get = boot("length-open%d" % n, x, "Test:devname %d DH0 DH1\nAssign X: DH1:\n" % n + ds("a", P + "FORCE") + "Assign X: REMOVE\nCD DH1:\n" + ds("c", P + "FORCE") + "CD SYS:\n", files=name)
            need(bad, get, "a", "X: is assigned to a drawer on DH1:", "Nothing was written", "\nrc 10")
            need(bad, get, "c", "Files or drawers of DH1: are open", "\nrc 10")
        p, q = s.table(x), s.table(img)
        if p != q or not i and s.crc(x, 0, q["DH0"][0]) != s.crc(img, 0, q["DH0"][0]):
            bad.append("length %d%s: the drive was written to" % (n, ", the system runs from it" if i else ""))
        os.remove(x)
    with cf.ThreadPoolExecutor(3) as ex:
        list(ex.map(one, [(i, n) for i in (0, 1) for n in (9, 0, 200)]))
    os.remove(img)
    return bad, []


CASES = {"inuse": inuse, "held": held, "grown": grown, "workbench": workbench, "again": again, "wrong": wrong, "startdisk": startdisk, "startfloppy": startfloppy, "length": length}
CASES.update(("%s-%s" % (h, k.lower()), lambda h=h, k=k: big(h, k)) for h in ("nsd", "td64", "both", "none") for k in ("FFS", "PFS3"))


def main():
    os.makedirs(D, exist_ok=True)
    todo, fails = sys.argv[1:] or list(CASES), 0
    for n in todo:
        bad, note = CASES[n]()
        fails += bool(bad)
        print("%-10s %s  %s" % (n, "FAIL" if bad else "ok", "; ".join(note)) + "".join("\n    " + x for x in bad), flush=True)
    print("%d of %d passed" % (len(todo) - fails, len(todo)))
    return fails > 0


if __name__ == "__main__":
    sys.exit(main())
