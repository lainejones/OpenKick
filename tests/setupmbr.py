#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""setupmbr.py [NAME ...] - DiskSetup on PC disks without an RDB.
edit-07, edit-76, edit-83: Edit in the window, tick Active, OK: the entry's type and blocks must stay. rdb-07: the same with an RDB on the disk. gpt: the notice, and Edit refused.
cli: ADDMBR, INIT and PREPARE on a disk with a PC partition and on one with a GPT. DISKSETUP=file tests another build.
Pictures: out/shots/mbr-NAME.png."""
import os
import shutil
import subprocess
import sys

import bigtest
import boottest as b
import fstest as f
import setupcase
import setuptest as s

O = os.path.join(b.OUT, "shots")
EXE = os.environ.get("DISKSETUP", os.path.join(b.OUT, "DiskSetup"))
FAT, GPT = (0x0C, 2048, 100000), (0xEE, 1, 2000)


def disk(name, *entries):
    img = os.path.join(s.D, "mbr-%s.img" % name)
    bigtest.sparse(img, 200 << 20)
    m = bytearray(512)
    for i, (t, lba, n) in enumerate(entries):
        o = 446 + 16 * i
        m[o + 4] = t
        m[o + 8:o + 16] = lba.to_bytes(4, "little") + n.to_bytes(4, "little")
    m[510:] = b"\x55\xaa"
    with open(img, "r+b") as x:
        x.write(m)
    return img


def table(img):
    """[(type, first block, blocks, active)]"""
    m = open(img, "rb").read(512)
    r = [m[446 + 16 * i:462 + 16 * i] for i in range(4)]
    return [(e[4], int.from_bytes(e[8:12], "little"), int.from_bytes(e[12:16], "little"), e[0]) for e in r if e[4]]


def boot(name, img, script, end, args=(), **kw):
    d = os.path.join(b.OUT, "mbr-" + name)
    os.makedirs(d, exist_ok=True)
    exe = os.path.join(d, "DiskSetup")
    shutil.copy(EXE, exe)
    mach = dict(s.A4000)
    mach["machine"] = mach["machine"] + [("[memory]", '[ide]\nmaster = "%s"\n\n[memory]' % img.replace("\\", "/"))]
    return b.boot(s.R31, "mbr-" + name, "FailAt 30\nStack 8000\n" + script, [exe, os.path.join(b.OUT, "pubscr")], end, prepare=f.plain,
                  args=("--jit", "--cpu-clock", "100", *args), **kw, **mach)


def with_rdb(img):
    """INIT=NEWMBR by the PC's build of the same program; the entries stay"""
    setupcase.make_five()
    m = open(img, "rb").read(512)
    subprocess.run(["wsl", "-e", "bash", "-c", "out/pc/a/host/amipart IMAGE=out/setup/%s INIT=NEWMBR FORCE" % os.path.basename(img)], check=True,
                   cwd=os.path.join(b.OUT, ".."), stdout=subprocess.DEVNULL, env=dict(os.environ, MSYS_NO_PATHCONV="1"))
    with open(img, "r+b") as x:
        x.write(m)


def window(name, entry, clicks, rdb=False):
    """clicks: (x, y, seconds to wait) on a screen of 640x512, after the drive's window has come"""
    img = disk(name, entry)
    if rdb:
        with_rdb(img)
    a, t = [], 12.0
    for x, y, w in ((200, 207, 2), (200, 339, 6), (200, 250, 2), (130, 295, 7), *clicks):
        a += ["--mouse-to-after", str(t), str(x), str(y), "--click-after", str(t + 1), "left", "80"]
        t += w
    a += ["--screenshot-after", str(t), os.path.join(O, "mbr-%s.png" % name)]
    was = open(img, "rb").read()
    boot(name, img, "Run >NIL: Test:pubscr 640 512\nC:Wait 2\nTest:DiskSetup >Test:o\n", t + 2, a)
    now = open(img, "rb").read()
    r = table(img)
    os.remove(img)
    return r, was[512:] == now[512:], was == now


ROW, EDIT = (300, 285, 2), (248, 373, 4)


def edit(typ, rdb=False):
    r, rest, _ = window("%s-%02x" % ("rdb" if rdb else "edit", typ), (typ, 2048, 100000), (ROW, EDIT, (355, 234, 2), (245, 293, 5)), rdb)
    return r == [(typ, 2048, 100000, 0x80)] and rest, r


def gpt():
    r, _, same = window("gpt", GPT, ((286, 105, 3), ROW, EDIT))
    return same, r


def cli():
    img = disk("cli", FAT)
    im2 = disk("cli2", GPT)
    bad = []
    go = 'Test:DiskSetup >>Test:o DEV=scsi.device:0 %s\necho >>Test:o "*Nrc $RC"\n'
    part = "ADDMBR MBRTYPE=EMU68 STARTCYL=102 ENDCYL=200 FORCE"
    end = "Wait 5\necho >>Test:o \"*Nended\"\n"
    for name, i, lines, words in (
            ("cli", img, (part, "INFO", "INIT=NEW <NIL:", "PREPARE <NIL:"), ("Emu68", "PC partition table (MBR) with\n2 partition", "a PC partition: Emu68")),
            ("cli2", im2, (part, "INIT=NEW <NIL:", "PREPARE <NIL:"), ("DiskSetup can't add or change", "WARNING: this disk has a GPT", "  a GPT partition table"))):
        was = open(i, "rb").read()
        t = boot(name, i, "".join(go % x for x in lines) + end, 7200, done=("o", "\nended"), limit=120)
        out = s.text(t, "o")
        bad += ["%s has no %r: %s" % (name, w, out[-1500:]) for w in words if w not in out]
        now = open(i, "rb").read()
        if name == "cli":
            if table(i) != [(*FAT, 0), (0x76, 102 * 1008, 99 * 1008, 0)] or was[512:] != now[512:]:
                bad.append("cli: %s" % table(i))
        elif was != now:
            bad.append("cli2: the GPT disk was written to")
        os.remove(i)
    return not bad, "\n".join(bad)


CASES = {"edit-07": lambda: edit(7), "edit-76": lambda: edit(0x76), "edit-83": lambda: edit(0x83), "rdb-07": lambda: edit(7, True), "gpt": gpt, "cli": cli}

if __name__ == "__main__":
    os.makedirs(O, exist_ok=True)
    os.makedirs(s.D, exist_ok=True)
    good = True
    for n in sys.argv[1:] or CASES:
        ok, what = CASES[n]()
        good &= ok
        print(n, what, "ok" if ok else "FAIL")
    sys.exit(not good)
