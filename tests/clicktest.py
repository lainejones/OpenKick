#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""clicktest.py ROM ADF - openkick.noclick in Copperline: the flag of each drive, a disk that is put in at 25 seconds is still noticed, CLICK in the boot list, and
clocktest with several dates on both clock chips (needs a ROM with a battclock.resource to compare with, 3.1's or ours)"""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

ROM, ADF = sys.argv[1:3]
NV = ('profile = "A4000"', 'profile = "A4000"\nbattmem = ""')


def show(t):
    p = os.path.join(t, "out")
    return open(p, encoding="latin1").read() if os.path.exists(p) else "nothing\n"


def clicks(k):
    def boot_list(sys_):
        d = os.path.join(sys_, "OpenKick")
        os.makedirs(d, exist_ok=True)
        open(os.path.join(d, "Boot"), "w", newline="\n").write("CLICK\n")
    t = b.boot(ROM, "click%d" % k, "Wait 4\nTest:clicks >Test:out\nWait 25\nTest:clicks >>Test:out\nInfo >>Test:out DF1:\nCopy RAM:OpenKick.log Test:\nEcho >>Test:out ended\n", [os.path.join(b.OUT, "clicks")], 120, limit=90,
               prepare=boot_list if k else None, done=("out", "ended"), machine=[NV, ("[memory]", "[floppy]\ndrives = 2\n\n[memory]")], args=["--insert-disk-after", "25", "df1", os.path.abspath(ADF)])
    return ("with CLICK in the list\n" if k else "as it is\n") + show(t)


def clock(x):
    chip, when = x
    t = b.boot(ROM, "clock-%s-%s" % (chip, when[:10]), "Test:clocktest >Test:out\nEcho >>Test:out ended\n", [os.path.join(b.OUT, "clocktest")], 60, limit=80, done=("out", "ended"),
               machine=[NV if chip == "RP5C01" else ('profile = "A4000"', 'profile = "A4000"\nrtc_chip = "MSM6242"')], args=["--rtc-time", when])
    return "%s %s: %s\n" % (chip, when, show(t).replace("\n", "; "))


if __name__ == "__main__":
    jobs = [(clicks, 0), (clicks, 1)] + [(clock, (c, w)) for c in ("RP5C01", "MSM6242") for w in ("1978-01-01 00:00:10", "1996-02-29 23:59:00", "1999-12-31 12:00:00", "2000-03-01 01:02:03", "2025-12-24 21:09:09", "2077-12-31 10:00:00")]
    with cf.ThreadPoolExecutor(6) as ex:
        for s in ex.map(lambda j: j[0](j[1]), jobs):
            print(s, end="")
