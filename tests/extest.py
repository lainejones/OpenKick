#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""extest.py ROM - does openkick.boot do what SYS:OpenKick/Boot says?

Three machines in Copperline at once: one with a list, one without, one with the
left mouse button held down while it starts.
"""
import concurrent.futures as cf
import os
import shutil
import sys

import boottest

OUT = boottest.OUT
LIST = """; a comment

MODULE Libs/okmod.library
module Libs/okmod.library
MODULE Libs/none.library
MODULE Boot
MODULE SYS:C/List
WAIT SYS:C/Copy SYS:OpenKick/Boot RAM:waited
RUN SYS:C/Copy SYS:OpenKick/Boot RAM:ran
WAIT NoSuchCommand
RUN SYS:C/List >RAM:noreq ENV:
WAIT SYS:C/Avail >RAM:avail
nonsense
MODULEx y
"""
WANT = """MODULE Libs/okmod.library: ok
module Libs/okmod.library: already there
MODULE Libs/none.library: cannot load
MODULE Boot: cannot load
MODULE SYS:C/List: no ROMTag
WAIT SYS:C/Copy SYS:OpenKick/Boot RAM:waited: ok
RUN SYS:C/Copy SYS:OpenKick/Boot RAM:ran: ok
WAIT NoSuchCommand: failed
RUN SYS:C/List >RAM:noreq ENV:: ok
WAIT SYS:C/Avail >RAM:avail: ok
nonsense: not understood
MODULEx y: not understood
"""
AUTORUN = """FailAt 30
Copy RAM:OpenKick.log Test:log
Copy RAM:waited Test:waited
Copy RAM:ran Test:ran
Copy RAM:noreq Test:noreq
Version >Test:ver okmod.library
Version >Test:res openkick.boot
Echo >Test:done done
"""


def one(rom, name, fill, args):
    def prepare(sysdir):
        if fill:
            os.makedirs(os.path.join(sysdir, "OpenKick", "Libs"))
            open(os.path.join(sysdir, "OpenKick", "Boot"), "w", newline="\n").write(LIST)
            shutil.copy(os.path.join(OUT, "okmod.library"), os.path.join(sysdir, "OpenKick", "Libs"))
    t = boottest.boot(rom, name, AUTORUN, [], prepare=prepare, args=args)

    def get(f):
        f = os.path.join(t, f)
        return open(f, encoding="latin1").read() if os.path.exists(f) else None
    return {f: get(f) for f in ("log", "waited", "ran", "ver", "done", "noreq")}


def main():
    rom = sys.argv[1]
    hold = ["--click-after", "0.5", "left", "15000"]
    with cf.ThreadPoolExecutor(3) as ex:
        a, b, c = [f.result() for f in (ex.submit(one, rom, "ext-list", True, []), ex.submit(one, rom, "ext-none", False, []),
                                        ex.submit(one, rom, "ext-button", True, hold))]
    checks = [("list: log", a["log"] == WANT), ("list: WAIT ran", a["waited"] == LIST), ("list: RUN ran", a["ran"] == LIST),
              ("list: RUN, no requester", "not mounted" in (a["noreq"] or "")),
              ("list: library in memory", bool(a["ver"]) and "1.2" in a["ver"]), ("list: Workbench disk started", a["done"] is not None),
              ("no list: boots, no log", b["done"] is not None and b["log"] is None),
              ("button: boots, no log", c["done"] is not None and c["log"] is None)]
    for n, ok in checks:
        print("%-30s %s" % (n, "ok" if ok else "FAIL"))
    if a["log"] != WANT:
        print("log:\n%s" % a["log"])
    return not all(ok for _, ok in checks)


if __name__ == "__main__":
    sys.exit(main())
