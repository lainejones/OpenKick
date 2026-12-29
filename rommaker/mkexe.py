#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""mkexe.py FOLDER - Windows programs that need no Python: FOLDER/OpenKick-ROM-maker.exe and Amiga-ROM-tool.exe, the ROM tool alone. Needs PyInstaller in the Python
that runs this (python -m venv, pip install pyinstaller). FOLDER/work is what mkpcfolder.py makes, and PyInstaller's own files.
Whoever gets the program must be able to get the source of its GPL-3.0 parts, scsi.device and pack.py (IDESCSI)."""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mkpcfolder
import rompicture


def main(dest):
    from PyInstaller.__main__ import run
    dest = os.path.abspath(dest)
    work = os.path.join(dest, "work")
    shutil.rmtree(work, ignore_errors=True)
    src = os.path.join(work, "src")
    mkpcfolder.main(src)
    with open(os.path.join(work, "rom.ico"), "wb") as f:
        f.write(rompicture.ico())
    maker = os.path.join(src, "rommaker")
    for name, start, data in (("OpenKick-ROM-maker", "OpenKick ROM maker.pyw", [("modules", "modules"), ("rommaker/modtable.json", ".")]),
                              ("Amiga-ROM-tool", "Amiga ROM tool.pyw", [("rommaker/modtable.json", ".")])):
        extra = [x for a, b in data for x in ("--add-data", os.path.join(src, a) + os.pathsep + b)]
        run(["--onefile", "--windowed", "--noconfirm", "--clean", "--log-level", "WARN", "--name", name, "--icon", os.path.join(work, "rom.ico"),
             "--paths", maker, "--paths", os.path.join(src, "tools"), "--hidden-import", "romtool_gui", *extra,
             "--distpath", dest, "--workpath", os.path.join(work, "build"), "--specpath", work, os.path.join(src, start)])
        p = os.path.join(dest, name + ".exe")
        print("%s: %.1f MB" % (p, os.path.getsize(p) / 1e6))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
