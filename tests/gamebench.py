#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""gamebench.py ROM ROM... - gamebench.c from a boot floppy on a plain 68000 under each ROM, side by side; the first one is 100.
MODEL=A500, MEM="--chip 512K --slow 512K", BIN=out/gamebench"""
import concurrent.futures as cf
import os
import re
import struct
import subprocess
import sys

import boottest as b

# loads what follows on the disk into any memory and jumps there; a1 is the open trackdisk request, a6 exec
#   move.l a1,a5, move.l #SIZE,d0, move.l #0x10003,d1, jsr -198(a6), move.l d0,a4, move.l a5,a1, move.w #2,28(a1), move.l #SIZE,36(a1), move.l a4,40(a1), move.l #1024,44(a1), jsr -456(a6); move.l a5,a1, move.w #9,28(a1), clr.l 36(a1), jsr -456(a6), jmp (a4)


def flat(d):
    """an Amiga executable as one piece that relocates itself and jumps to its first byte"""
    def w(o):
        return struct.unpack(">I", d[o:o + 4])[0]
    n, o = w(8), 20
    size = [(w(o + i * 4) & 0x3fffffff) * 4 for i in range(n)]
    at = [sum(size[:i]) for i in range(n)]
    out, rel, h, o = bytearray(sum(size)), [], 0, o + n * 4
    while o < len(d):
        t, o = w(o) & 0x3fffffff, o + 4
        if t in (0x3e9, 0x3ea, 0x3eb):
            k, o = w(o) * 4, o + 4
            if t != 0x3eb:
                out[at[h]:at[h] + k], o = d[o:o + k], o + k
        elif t == 0x3ec:
            while w(o):
                k, to, o = w(o), w(o + 4), o + 8
                for i in range(k):
                    a = at[h] + w(o + i * 4)
                    out[a:a + 4] = struct.pack(">I", struct.unpack(">I", out[a:a + 4])[0] + at[to])
                    rel.append(a)
                o += k * 4
            o += 4
        elif t == 0x3f2:
            h += 1
        else:
            raise SystemExit("hunk %x" % t)
    # lea code(pc),a0; lea rel(pc),a1; move.l a0,d1; l: move.l (a1)+,d0; bmi e; add.l d1,(a0,d0.l); bra l; e: jmp (a0)
    return bytes.fromhex("41fa%04x43fa00102208" "20196b06d3b0080060f64ed0" % (0x16 + 4 * len(rel) + 4 - 2)) + b"".join(struct.pack(">I", r) for r in rel) + b"\xff" * 4 + bytes(out)


def disk(path, code):
    size = (len(code) + 511) // 512 * 512
    asm = bytes.fromhex("2a49" "203c%08x" "223c00010003" "4eaeff3a" "2840" "224d" "337c0002001c" "237c%08x0024" "234c0028" "237c00000400002c" "4eaefe38" "224d" "337c0009001c" "42a90024" "4eaefe38" "4ed4" % (size, size))
    bb = bytearray((b"DOS\0" + bytes(4) + struct.pack(">I", 880) + asm).ljust(1024, b"\0"))
    s = 0
    for i in range(0, 1024, 4):
        s += struct.unpack(">I", bb[i:i + 4])[0]
        s = (s & 0xffffffff) + (s >> 32)
    bb[4:8] = struct.pack(">I", ~s & 0xffffffff)
    open(path, "wb").write((bytes(bb) + code).ljust(901120, b"\0"))


def run(rom):
    adf = os.path.join(b.OUT, "gamebench.adf")
    name = os.path.splitext(os.path.basename(rom))[0].replace(" ", "_")
    cfg = os.path.join(b.OUT, "gamebench-%s.toml" % name)
    open(cfg, "w").write('rom = "%s"\n[floppy.df0]\npath = "%s"\n' % (os.path.abspath(rom).replace("\\", "/"), adf.replace("\\", "/")))
    sec = os.environ.get("SEC", "60")
    cmd = [b.EXE, "--config", cfg, "--model", os.environ.get("MODEL", "A500"), *os.environ.get("MEM", "--chip 512K --slow 512K").split(), "--noaudio", "--serial", "stdout", "--warp-until", sec,
           "--screenshot-after", sec, os.path.join(b.OUT, "gamebench-%s.png" % name)]
    p = subprocess.run(cmd, capture_output=True, timeout=300)
    return p.stdout.decode("latin1"), p.stderr.decode("latin1")


if __name__ == "__main__":
    disk(os.path.join(b.OUT, "gamebench.adf"), flat(open(os.environ.get("BIN", os.path.join(b.OUT, "gamebench")), "rb").read()))
    with cf.ThreadPoolExecutor(6) as ex:
        got = list(ex.map(run, sys.argv[1:]))
    t = [dict(re.findall(r"^(.+?): (\d+)", g[0], re.M)) for g in got]
    for g in got:
        print("\n".join(x for x in g[0].splitlines() if x.startswith(("version", "DMACON", "font", "free, own"))) or g[1][-600:])
    for k in t[0]:
        v = [int(x.get(k, 0)) for x in t]
        print("%-24s" % k, "".join("%9d %4d%%" % (x, x * 100 // max(v[0], 1)) for x in v))
