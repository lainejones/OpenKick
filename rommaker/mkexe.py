#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""mkexe.py FOLDER - the ROM maker as one Windows program that needs no Python: FOLDER/OpenKick-ROM-maker.exe. Needs PyInstaller in the Python
that runs this (python -m venv, pip install pyinstaller). FOLDER/work is what mkpcfolder.py makes, and PyInstaller's own files.
Whoever gets the program must be able to get the source of its GPL-3.0 parts, scsi.device and pack.py (IDESCSI)."""
import os
import shutil
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mkpcfolder
import mkromdrawer


def ico():
    """the Amiga icon's picture, 48 x 48, twice as high"""
    p, n = mkromdrawer.picture(), 48
    colour = {0: (0, 0, 0, 0), 1: (0x20, 0x20, 0x20, 255), 2: (0xE8, 0xE8, 0xE8, 255), 3: (0x3B, 0x67, 0xA2, 255)}
    rows = [[0] * n] * 5 + [r for r in p for _ in range(2)][5:-5] + [[0] * n] * 5
    rows = (rows + [[0] * n] * n)[:n]
    px = b"".join(bytes((b, g, r, a)) for row in reversed(rows) for r, g, b, a in (colour[c] for c in row))
    d = struct.pack("<IiiHHIIiiII", 40, n, 2 * n, 1, 32, 0, len(px), 0, 0, 0, 0) + px + bytes(8 * n)
    return struct.pack("<HHH", 0, 1, 1) + struct.pack("<BBBBHHII", n, n, 0, 0, 1, 32, len(d), 22) + d


def main(dest):
    from PyInstaller.__main__ import run
    dest = os.path.abspath(dest)
    work = os.path.join(dest, "work")
    shutil.rmtree(work, ignore_errors=True)
    src = os.path.join(work, "src")
    mkpcfolder.main(src)
    with open(os.path.join(work, "rom.ico"), "wb") as f:
        f.write(ico())
    run(["--onefile", "--windowed", "--noconfirm", "--clean", "--log-level", "WARN", "--name", "OpenKick-ROM-maker", "--icon", os.path.join(work, "rom.ico"),
         "--paths", os.path.join(src, "rommaker"), "--paths", os.path.join(src, "tools"), "--add-data", os.path.join(src, "modules") + os.pathsep + "modules",
         "--distpath", dest, "--workpath", os.path.join(work, "build"), "--specpath", work, os.path.join(src, "OpenKick ROM maker.pyw")])
    p = os.path.join(dest, "OpenKick-ROM-maker.exe")
    print("%s: %.1f MB" % (p, os.path.getsize(p) / 1e6))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
