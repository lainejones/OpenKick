#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""fsvol.py make - volumes of PFS3 and SFS, formatted and filled by their own handlers in Copperline -> out/vol/*.vol, for the tests of DiskRepair and DiskDefrag.
fsvol.py tools - DiskDefrag and DiskRepair on these volumes as drives, with their own file systems running (ROM=file: another Kickstart). One is as it was made, one is damaged, one was cut off in
the middle of a step (the PFS3 one; out/vol/cut.vol, otherdefrag.py KEEP=1). Afterwards the file system reads everything (fsread.c), SFScheck looks at SFS, and the judges at what is on the disk.
AT=8310: the cylinder where the first one begins; 8322 is 4 GB (with 3.2.3, whose scsi.device goes beyond).
HANDLERS= the drawer with pfs3aio and SmartFilesystem (they are not in this repository: Aminet disk/misc/pfs3aio.lha, disk/misc/SFS.lha)."""
import concurrent.futures as cf
import os
import re
import shutil
import struct
import sys

import boottest as b
import fstest as f
import pfscheck
import sfscheck

H = os.environ.get("HANDLERS", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "downloads", "openkick-disk"))
PFS = os.path.join(H, "pfs3bin", "pfs3aio")
SFSD = os.path.join(H, "sfsbin", "Smartfilesystem")
SFS = os.path.join(SFSD, "AmigaOS3.x", "L", "SmartFilesystem")
D = os.path.join(b.OUT, "vol")
CB = 1008 * 512
ROM = os.environ.get("ROM", os.path.join(b.OUT, "..", "roms", "A4000.40.68.rom"))
# name: handler, dostype, cylinders, sectors of a block, seed, files
VOLS = {"pfs-a": ("p", 0x50465303, 40, 1, 1, 260), "pfs-b": ("p", 0x50465303, 80, 1, 2, 500), "pfs-c": ("p", 0x50465303, 20, 1, 3, 60),
        "sfs-a": ("s", 0x53465300, 40, 1, 1, 260), "sfs-b": ("s", 0x53465300, 80, 2, 2, 500), "sfs-c": ("s", 0x53465300, 20, 1, 3, 60)}
MOUNT = """V%d:
  Device = scsi.device
  Unit = 0
  Flags = 0
  FileSystem = Test:%s
  Surfaces = 16
  BlocksPerTrack = 63
  Reserved = 2
  Interleave = 0
  LowCyl = %d ; HighCyl = %d
  Buffers = 100
  BufMemType = 1
  MaxTransfer = 0x1fe00
  Mask = 0x7ffffffe
  StackSize = 16384
  Priority = 5
  GlobVec = -1
  DosType = 0x%08X
  Mount = %d
#
"""

if b.rig.get("ROM32") == ROM:         # 3.2.3 with its own system
    b.DISK = b.rig.get("SYS32")


def moved(d, to):
    """SFS has its place on the drive in both roots, and does not take a volume that is somewhere else"""
    d, bs = bytearray(d), struct.unpack(">I", d[52:56])[0]
    for k in (0, len(d) - bs):
        r = list(struct.unpack(">%dI" % (bs // 4), d[k:k + bs]))
        if r[0] != 0x53465300:
            continue
        good = -(1 + sum(r) - r[1]) & 0xffffffff == r[1]
        r[8], r[9], r[10], r[11] = to >> 32, to & 0xffffffff, to + len(d) >> 32, to + len(d) & 0xffffffff
        if good:
            r[1] = -(1 + sum(r) - r[1]) & 0xffffffff
        d[k:k + bs] = struct.pack(">%dI" % (bs // 4), *r)
    return bytes(d)


def boot(name, vols, script, files=(), limit=100, data=None, rom=None, args=(), seconds=3600):
    """vols: names of VOLS; data: name -> bytes. Gives back get(file) and the volumes afterwards."""
    lane = os.path.join(D, "lane-" + name)
    os.makedirs(lane, exist_ok=True)
    img, ml, at, place = os.path.join(lane, "hd.img"), "", int(os.environ.get("AT", "2")), {}
    open(img, "wb").close()
    if at > 1000 and os.name == "nt":
        os.system('fsutil sparse setflag "%s" >nul' % img)
    with open(img, "r+b") as g:
        for i, v in enumerate(vols):
            h, dt, cyl, spb, _, _ = VOLS[v]
            ml += MOUNT % (i, "pfs3aio" if h == "p" else "SmartFilesystem", at, at + cyl - 1, dt, spb == 1)
            if data:
                g.seek(at * CB)
                g.write(data[v] if h == "p" else moved(data[v], at * CB))
            place[v] = at
            at += cyl
        g.truncate((at + 2) * CB)
    open(os.path.join(lane, "mountlist"), "w", newline="\n").write(ml)
    run = "FailAt 30\nStack 20000\n" + "".join("Mount >>Test:m V%d: FROM Test:mountlist\n%sAssign >NIL: V%d: EXISTS\nIf WARN\nEcho >>Test:o \"V%d is not mounted*Nended\"\nEndIf\n" % (i, "" if VOLS[vols[i]][3] == 1 else "Test:setspb >>Test:o V%d %d\n" % (i, VOLS[vols[i]][3]), i, i) for i in range(len(vols))) + script + "Echo >>Test:o \"*Nended\"\n"
    mach = [('motherboard = "8M"', 'motherboard = "64M"'), ("[memory]", '[ide]\nmaster = "%s"\n\n[memory]' % img.replace("\\", "/"))]
    t = b.boot(rom or ROM, "vol-" + name, run, [PFS, SFS, os.path.join(SFSD, "SFScheck"), os.path.join(lane, "mountlist"), os.path.join(b.OUT, "setspb"), *files], seconds, prepare=f.plain,
               args=("--jit", "--cpu-clock", "50", *args), done=("o", "\nended"), limit=limit, machine=mach)

    def get(x):
        x = os.path.join(t, x)
        return open(x, encoding="latin1").read() if os.path.exists(x) else "(none)"
    after = {}
    with open(img, "rb") as g:
        for v in vols:
            g.seek(place[v] * CB)
            after[v] = g.read(VOLS[v][2] * CB)
    return get, after, t


def make():
    os.makedirs(D, exist_ok=True)

    def one(k):
        vols = [v for v in VOLS if v[0] == k]
        s = ""
        for i, v in enumerate(vols):
            s += 'SYS:System/Format >>Test:o <NIL: DRIVE V%d: NAME "%s" QUICK NOICONS\nTest:fsfrag >>Test:o V%d: %d %d\n' % (i, v, i, VOLS[v][4], VOLS[v][5])
        s += "Wait 6\nInfo >Test:info\n" + "".join("List >Test:l%d V%d: ALL\n" % (i, i) for i in range(len(vols))) + "Wait 4\n"
        get, after, t = boot("make" + k, vols, s, [os.path.join(b.OUT, "fsfrag")])
        for v, d in after.items():
            open(os.path.join(D, v + ".vol"), "wb").write(d)
        return get("o") + get("info")
    with cf.ThreadPoolExecutor(2) as ex:
        for x in ex.map(one, "ps"):
            print(x.replace("\x9b", "~"))


def tools():
    import random
    sys.path.insert(0, b.HERE if hasattr(b, "HERE") else os.path.dirname(os.path.abspath(__file__)))
    import othertest

    def one(k):
        vols = [v for v in VOLS if v[0] == k]
        data = {v: open(os.path.join(D, v + ".vol"), "rb").read() for v in vols}
        r, hit = random.Random(int(os.environ.get("SEED", "5"))), []
        d = bytearray(data[vols[1]])
        meta, _ = othertest.places(vols[1], bytes(d))
        meta = [m for m in meta if re.match("directory|map|hash|deleted|reserved", m[2])]
        for _ in range(3):
            hit.append(othertest.damage(vols[1], d, r, meta, len(d) // 512)[2])
        data[vols[1]] = bytes(d)
        cut = os.path.join(D, "cut.vol")
        s = ""
        if k == "p" and os.path.exists(cut):
            data[vols[2]] = open(cut, "rb").read()
            s += 'Echo >>Test:o "*Nthe half one:"\nTest:DiskDefrag >>Test:o V2:\n'
        s += "Test:DiskDefrag >>Test:o V0:\nTest:DiskDefrag >>Test:o V0: START\nTest:DiskRepair >>Test:o V0:\n"
        s += "Test:DiskRepair >>Test:o V1: REPAIR UNDO=RAM:undo\nTest:DiskRepair >>Test:o V1:\nTest:DiskDefrag >>Test:o V2: START\nWait 3\n"
        s += "".join("Test:fsread >>Test:o V%d:\n" % i for i in range(3)) + ("".join("Test:SFScheck >>Test:o V%d:\n" % i for i in range(3)) if k == "s" else "")
        s += 'Echo >V0:new "written afterwards"\nType >>Test:o V0:new\nDelete >NIL: V0:new\nWait 6\nInfo >>Test:o\n'
        get, after, t = boot("tools" + k + os.environ.get("AT", ""), vols, s, [os.path.join(b.OUT, x) for x in ("DiskDefrag", "DiskRepair", "fsread")], limit=240, data=data, seconds=int(os.environ.get("SECONDS_", "3600")))
        res = []
        for v in vols:
            f_, tree = judge(v).check(after[v])
            n = sum(1 for o in tree.values() if o.get("pieces", 0) > 1)
            res.append("%s afterwards: %d entries, %d files in several pieces, faults %s, wrong contents %s" % (v, len(tree), n, f_[:5], wrong(tree)[:5]))
        return "damage to %s: %s\n" % (vols[1], hit) + get("o") + get("m").strip() + "\n" + "\n".join(res)
    with cf.ThreadPoolExecutor(2) as ex:
        for x in ex.map(one, sys.argv[2:] or "ps"):
            print(re.sub("\x9b[^A-Za-z]*[A-Za-z]|[^\n -~\xa0-\xff]", "", x.replace("\r", "\n")) + "\n" + "=" * 60)


def judge(v):
    return pfscheck if v[0] == "p" else sfscheck


def wrong(tree):
    """files whose contents are not what fsfrag.c wrote"""
    out = []
    for p, o in tree.items():
        if "data" in o and o["type"] != 3:
            if o["name"].startswith(b"file-") or not re.search(rb"\d", o["name"]):     # a name that DiskRepair made
                continue
            i, d = int(re.findall(r"\d+", o["name"].decode("latin1"))[-1]), o["data"]
            if any(d[a] != (a * 7 + i * 31 + (a >> 8) & 255) for a in range(len(d))):
                out.append(p)
    return out


if __name__ == "__main__":
    if sys.argv[1] == "make":
        make()
        for v in VOLS:
            f_, tree = judge(v).check(open(os.path.join(D, v + ".vol"), "rb").read())
            print("%s: %d entries, %d files in %d pieces, faults %s, wrong contents %s" % (v, len(tree), sum(1 for o in tree.values() if "data" in o), sum(o.get("pieces", 0) for o in tree.values()), f_[:5], wrong(tree)[:5]))
    if sys.argv[1] == "tools":
        tools()
