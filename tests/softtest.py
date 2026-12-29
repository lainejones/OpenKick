#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""softtest.py ROM [CPU[-lmb|-keys|-off] ...] - SoftKick (docs/softkick.md) in Copperline: an A4000 whose own ROM is 3.2.3 (47.115) starts ROM from disk.

Each start writes a line to Test:log.txt. Own ROM: SoftKick. Started from disk: tests, then a software reset (must come back in the
image), then more. The disk is the 3.1 one.

-lmb: the software reset with the left mouse button held, -keys: Ctrl-Amiga-Amiga, -off: SoftKick OFF, -bad: a damaged image, -try: SoftKick TRY 1, then
TRY 2. All must end in the own ROM.
-1mb: a machine with 1 MB of chip RAM and LOWMEM, the whole run; -1mboff: the same with SoftKick OFF; -1mbno: 1 MB without LOWMEM, must refuse; -low: LOWMEM with 2 MB, changes nothing.

CPUs without an FPU (030nofpu, lc040) get ROM as their own ROM too. Copperline 1.1.0 looks for FPU opcodes at the physical address, past
the MMU: where the own ROM has an $F2xx/$F3xx word it raises a line-F trap, whatever the image has there. The same ROM hides that.
"""
import concurrent.futures as cf
import os
import sys

import boottest
import cputest

OUT = boottest.OUT
CHIP2, CHIP1 = 'chip = "2M"', 'chip = "1M"'
OWN = boottest.rig.get("ROM32")
RUN = """FailAt 30
Stack 20000
MakeDir RAM:T
Assign T: RAM:T
Test:SoftKick >Test:s.txt STATUS
If WARN
  Version >>Test:log.txt
  If EXISTS Test:second.txt
    Test:SoftKick >>Test:log.txt LOG
    Echo >>Test:log.txt "own ROM again"
  Else
    Test:SoftKick >>Test:log.txt Test:kick.rom CHECK
    Test:SoftKick >>Test:log.txt Test:kick.rom
    Echo >>Test:log.txt "still here, rc $RC"
  EndIf
Else
  Version >>Test:log.txt
  Avail >>Test:log.txt
  If EXISTS Test:first.txt
    Echo >Test:second.txt yes
    Test:resdump >Test:res.txt
    Test:kicktag >>Test:log.txt
    Echo >>Test:log.txt "all done"
  Else
    Echo >Test:first.txt yes
    Copy Test:okmmu.library LIBS:
    Test:OkMMU >>Test:log.txt
    Test:mmutest >Test:mmu.txt Test:okmmu.library 1
    Test:OkMMU >>Test:log.txt ON ROM
    Test:kicktag >>Test:log.txt SET
    Echo >>Test:log.txt "software reset, from okmmu's tables"
    Test:reboot
  EndIf
EndIf
"""


# the image is up after about 10 s, waits 15, resets; the button is held well around that
HOLD = RUN[:RUN.index("    Copy Test:okmmu.library")] + """    Echo >Test:second.txt yes
    Echo >>Test:log.txt "waiting"
    Wait 15
    Test:reboot
  EndIf
EndIf
"""
TRY = """FailAt 30
Stack 20000
MakeDir RAM:T
Assign T: RAM:T
Test:SoftKick >>Test:log.txt LOG
Version >>Test:log.txt
If EXISTS Test:second.txt
  Echo >>Test:log.txt "all done"
Else
  If EXISTS Test:first.txt
    Echo >Test:second.txt yes
    Test:SoftKick >>Test:log.txt Test:kick.rom TRY 2
  Else
    Echo >Test:first.txt yes
    Test:SoftKick >>Test:log.txt Test:kick.rom TRY 1
  EndIf
EndIf
"""
BAD = """FailAt 30
Stack 20000
Version >>Test:log.txt
Test:SoftKick >>Test:log.txt LOG
If EXISTS Test:first.txt
  Echo >>Test:log.txt "all done"
Else
  Echo >Test:first.txt yes
  Test:SoftKick >>Test:log.txt Test:kick.rom TRY 3
EndIf
"""
AGAIN = "    Test:SoftKick >>Test:log.txt Test:kick.rom LOWMEM CHECK\n"        # one is running: refused
LOW = RUN.replace("kick.rom", "kick.rom LOWMEM").replace("    Test:kicktag >>Test:log.txt\n", AGAIN + "    Test:kicktag >>Test:log.txt\n")
LOWOFF = HOLD.replace("kick.rom", "kick.rom LOWMEM").replace("Wait 15", "Wait 1").replace("Test:reboot", "Test:SoftKick OFF")
NO = RUN
# Copperline forgets a held button at a RESET: pressed again every 20 ms
PRESS = tuple(x for i in range(300) for x in ("--click-after", "%.2f" % (19 + i / 50), "left", "8000"))
WAYS = {"": (RUN, "all done", ()), "try": (TRY, "all done", ()), "bad": (BAD, "all done", ()), "lmb": (HOLD, "own ROM again", PRESS),
        "off": (HOLD.replace("Wait 15", "Wait 1").replace("Test:reboot", "Test:SoftKick OFF"), "own ROM again", ()),
        "1mb": (LOW, "all done", ()), "low": (LOW, "all done", ()), "1mbno": (NO, "still here", ()), "1mboff": (LOWOFF, "own ROM again", ()),
        "keys": (HOLD, "own ROM again", ("--key-after", "18", "ctrl", "1500", "--key-after", "18.3", "lami", "1000", "--key-after", "18.6", "rami", "500"))}


def early(sysdir):
    """the test comes first: 3.2's ROM and the 3.1 disk do not get on (icon.library)"""
    cputest.bare(sysdir)
    f = os.path.join(sysdir, "S", "Startup-Sequence")
    t = open(f, encoding="latin1").read()
    open(f, "w", encoding="latin1", newline="\n").write("C:Execute Test:autorun\n" + t)
    open(os.path.join(sysdir, "S", "User-Startup"), "w").write("")


def main():
    rom = os.path.abspath(sys.argv[1])
    cpus = sys.argv[2:] or ["030", "030nofpu", "040", "060", "lc040", "lc060", "ec030", "020", "030-lmb", "060-lmb", "030-keys", "060-keys", "030-off", "060-off", "030-try", "030-bad", "040-bad", "060-bad"]
    kick = os.path.join(OUT, "kick.rom")
    open(kick, "wb").write(open(rom, "rb").read())
    files = [os.path.join(OUT, f) for f in ("SoftKick", "resdump", "reboot", "kicktag", "OkMMU", "mmutest", "okmmu.library")] + [kick]

    def one(c):
        n, _, way = c.partition("-")
        run, end, more = WAYS[way]
        cpu, fpu, _ = cputest.MACHINES[n]
        own = rom if n in ("030nofpu", "lc040") else OWN
        return c, boottest.boot(own, "soft-" + c, run, files, seconds=60, cpu=cpu, fpu=fpu, prepare=early, done=("log.txt", end), args=more, machine=[(CHIP2, CHIP1)] if way.startswith("1mb") else ())
    with cf.ThreadPoolExecutor(8) as ex:
        for c, t in ex.map(one, cpus):
            p = os.path.join(t, "log.txt")
            print("== %s\n%s" % (c, open(p, encoding="latin1").read() if os.path.exists(p) else "nothing"))
            p = os.path.join(t, "mmu.txt")
            if os.path.exists(p):
                l = open(p, encoding="latin1").read().splitlines()
                print("\n".join([x for x in l if "FAIL " in x or "ticks" in x] + l[-1:]) + "\n")


if __name__ == "__main__":
    main()
