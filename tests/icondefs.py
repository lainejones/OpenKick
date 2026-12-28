#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""icondefs.py ROM - how the built-in icons look: RAM: with files that have none, "Show all files". Screens: out/boot/icondefs-1.png, -2.png (selected)"""
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

PRE = "FailAt 30\nC:MakeDir RAM:Drawer\nC:Copy SYS:S/Startup-Sequence RAM:Project\nC:Copy SYS:C/List RAM:Tool\nC:Protect RAM:Project -e\n"
MENU = "--mouse-to-after 30 60 88 --click-after 31 left 80 --click-after 31.3 left 80 --mouse-to-after 35 130 24 --click-after 36 right 4500 --mouse-to-after 37 130 170 --mouse-to-after 38.5 260 170 --mouse-to-after 39.5 260 190"
if __name__ == "__main__":
    more = ["--key-after", "44", "rami", "500", "--press-after", "44.2", "a"]
    with cf.ThreadPoolExecutor(2) as ex:
        list(ex.map(lambda n: b.boot(sys.argv[1], "icondefs-%d" % n, PRE, [], 48, args=tuple(MENU.split() + (more if n == 2 else []))), (1, 2)))
