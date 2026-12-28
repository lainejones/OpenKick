#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""hdreset.py base | SECONDS... - reset a real A4000 in the middle of writing, on two partitions of a spare disk (CF0:, CF1:).

base      a finished set of files in CFx:base, which has to outlive every reset
SECONDS   hdfill writes on both partitions; so many seconds later the machine is reset into bank 7; then DiskRepair (only looks)
          and the comparison of CFx:base. About a minute each.
Writes only to CF0:hdfill, CF1:hdfill and the two drawers base. WorkUtil:OpenKick must hold hdfill and DiskRepair.
"""
import os
import sys
import time

import a4000

FILL = "WorkUtil:OpenKick/hdfill "
REPAIR = "WorkUtil:OpenKick/DiskRepair "
DRIVES = os.environ.get("DRIVES", "CF0 CF1").split()        # DRIVES=CF1 if the machine starts from CF0


def ex(cmd, t=60):
    return a4000.nh("EXEC", cmd, t=t)


def last(text):
    return [x.strip() for x in text.replace("\r", "\n").split("\n") if x.strip()][-1]


def restarted():
    """the machine answers and nothing of the time before the reset is left"""
    return "rc=0" in ex("Version", 5) and "hdfill" not in ex("Status", 5) and "hdreset" not in ex("List RAM: NOHEAD LFORMAT %N", 5)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    if sys.argv[1] == "base":
        for d in DRIVES:
            ex("MakeDir %s:base" % d)
            print(d, last(ex(FILL + "%s:base/ 2" % d)))
        return 0
    bad = 0
    for wait in map(float, sys.argv[1:]):
        for d in DRIVES:
            ex(FILL + d + ": CLEAN")
        time.sleep(4)
        for d in DRIVES:
            ex("Run >NIL: <NIL: %s>RAM:hdreset.%s %s: 8" % (FILL, d, d))
        time.sleep(wait)
        print("== reset after %.1f s, still writing: %d of 2" % (wait, ex("Status").count("hdfill")), flush=True)
        ex("DH0:C/smash bank nextreset 7 reboot", 6)
        for _ in range(30):
            if restarted():
                break
            time.sleep(2)
        else:
            sys.exit("the A4000 did not come back")
        for d in DRIVES:
            disk, base = last(ex(REPAIR + d + ":")), last(ex(FILL + d + ":base/ VERIFY 2"))
            bad += "in order" not in disk or "0 wrong" not in base
            print("  %s: %s | base: %s | %s" % (d, disk, base, last(ex("List %s:hdfill ALL" % d))), flush=True)
    print("wrong:", bad)
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
