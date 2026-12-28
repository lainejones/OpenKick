#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""regcheck.py FILE.s ... - looks for a fault of amiga-gcc 6.5 in its assembler output (-S): a 16 bit value is worked out in an address register whose upper half is
something else, and then compared with cmp.w, which compares all 32 bits of an address register. A loop with such an end runs on and on.

For every cmp.w with an address register it goes back to where the register was set. Safe: move.w and the like (they fill the upper half with the sign), a constant.
Not safe: move.l or an addition of 32 bits with something not known to be a 16 bit number. Prints those; exit code 1 if there are any. It looks at the lines
before in the file, not at the jumps, so a place it prints must be read by a person."""
import re
import sys


def origin(lines, i, reg, depth=0):
    """the line that gave reg its value before line i, or None if it is a safe one"""
    for j in range(i - 1, max(i - 400, 0), -1):
        l = lines[j].strip()
        if re.match(r"_\w+:", l):
            return None
        m = re.match(r"(\S+)\s+(.*)$", l)
        if not m:
            continue
        op, args = m.groups()
        dst = re.split(r",(?![^(]*\))", args)[-1]
        if dst != reg:
            continue
        if op in ("move.w", "movea.w", "lea", "ext.l", "moveq", "sub.l") and (op != "sub.l" or args == "%s,%s" % (reg, reg)):
            return None if op != "lea" else j
        if op.endswith(".w") and reg[0] == "a" and not op.startswith("cmp"):
            continue                                        # adds a sign-extended word: as good or bad as before
        if op == "move.l" and re.match(r"d\d,", args) and depth < 3:
            return extended(lines, j, args[:2])
        if op == "move.l":
            return j
        if op.startswith(("add", "sub")) and op.endswith(".l") and not op.startswith("cmp"):
            continue
    return None


def extended(lines, i, reg):
    """a data register moved whole: was its upper half made right (ext.l, moveq, swap/clr)?"""
    for j in range(i - 1, max(i - 60, 0), -1):
        l = lines[j].strip()
        m = re.match(r"(\S+)\s+(.*)$", l)
        if not m:
            continue
        op, args = m.groups()
        dst = re.split(r",(?![^(]*\))", args)[-1]
        if dst != reg:
            continue
        if op in ("ext.l", "moveq", "muls.w", "mulu.w", "extb.l"):
            return None
        if op.startswith(("cmp", "tst")):
            continue
        return j
    return None


bad = 0
for f in sys.argv[1:]:
    lines = open(f, encoding="latin1").read().split("\n")
    fn = "?"
    for i, l in enumerate(lines):
        m = re.match(r"(_\w+):", l)
        fn = m.group(1) if m else fn
        m = re.match(r"\s+cmpa?\.w\s+(.*),(a[0-6])$", l)
        if m:
            j = origin(lines, i, m.group(2))
            if j is not None:
                bad += 1
                print("%s:%d %s: %s   <- line %d: %s" % (f, i + 1, fn, l.strip().replace("\t", " "), j + 1, lines[j].strip().replace("\t", " ")))
sys.exit(1 if bad else 0)
