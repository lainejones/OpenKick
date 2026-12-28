#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""iconlist.py [ROM] - runs tests/iconlist.c in Copperline"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

t = b.boot(sys.argv[1] if len(sys.argv) > 1 else os.path.join(b.OUT, "..", "roms", "A4000.40.68.rom"), "iconlist", "Stack 20000\nTest:iconlist >Test:o.txt\nEcho ended >>Test:o.txt\n",
           [os.path.join(b.OUT, "iconlist")], 60, done=("o.txt", "ended"), limit=60)
print(open(os.path.join(t, "o.txt"), encoding="latin1").read())
