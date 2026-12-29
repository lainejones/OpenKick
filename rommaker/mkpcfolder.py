#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""mkpcfolder.py FOLDER - the ROM maker for a PC, complete: the programs, OpenKick's built modules (from out/) and IDESCSI's packer. Runs on
any PC with Python 3, needs neither the sources nor a compiler. Nothing of a ROM is in it. scsi.device and pack.py are GPL-3.0."""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rommaker as rm


def main(dest):
    try:
        import pack
    except ImportError:
        sys.exit("IDESCSI's tools/pack.py is missing: see tools/packrom.py")
    parts = os.path.join(rm.ROOT, "out")
    for d in ("rommaker", "tools", "modules"):
        os.makedirs(os.path.join(dest, d), exist_ok=True)
    for f in ("OpenKick ROM maker.pyw", "Amiga ROM tool.pyw"):
        shutil.copy(os.path.join(HERE, f), dest)
    for f in ("rommaker.py", "rommaker_gui.py", "rommaker_simple.py", "romsplit.py", "romtool_gui.py", "rompicture.py", "modtable.json"):
        shutil.copy(os.path.join(HERE, f), os.path.join(dest, "rommaker"))
    for m in (rm.check060, rm.kickroms, rm.m68klen, rm.okrom, rm.packrom, pack):
        shutil.copy(m.__file__, os.path.join(dest, "tools"))
    missing = []
    for f in sorted({x[0] for t in (rm.OURS, rm.NEW) for l in t.values() for x in l} | {"packed.stub"}):
        if os.path.exists(os.path.join(parts, f)):
            shutil.copy(os.path.join(parts, f), os.path.join(dest, "modules"))
        else:
            missing.append(f)
    if missing:
        sys.exit("not built: " + ", ".join(missing))
    print("%s: start \"OpenKick ROM maker.pyw\" or \"Amiga ROM tool.pyw\" in it" % dest)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(*sys.argv[1:])
