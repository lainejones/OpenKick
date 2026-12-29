#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""check060.py FILE... - instructions in Amiga executables that a 68060 does not have.

Until 68060.library is loaded from disk nobody emulates them, so code that runs during the
boot must be free of them: MULU.L/MULS.L with a 64 bit product, DIVU.L/DIVS.L with a 64 bit
dividend, MOVEP, CHK2, CMP2, CAS2 (and misaligned CAS, which cannot be seen here).
Needs nothing but Python (tools/m68klen.py; tests/lencmp.py compares it with objdump). It reads code hunks from start to end, so data
between the code can give a false alarm; what is most likely that is marked (data?). Exit code 1 if it found any.
"""
import struct
import sys

import m68klen


def code_hunks(d):
    be = lambda o: struct.unpack_from(">I", d, o)[0]
    if be(0) != 0x3F3 or be(4):
        sys.exit("not an Amiga executable")
    p = 20 + 4 * be(8)
    while p < len(d):
        t = be(p) & 0x3FFFFFFF
        p += 4
        if t in (0x3E9, 0x3EA):
            n = be(p) * 4
            if t == 0x3E9:
                yield d[p + 4:p + 4 + n]
            p += 4 + n
        elif t == 0x3EB:
            p += 4
        elif t == 0x3EC:
            while be(p):
                p += 8 + 4 * be(p)
            p += 4
        elif t in (0x3F7, 0x3FC):
            s = p
            while struct.unpack_from(">H", d, p)[0]:
                p += 4 + 2 * struct.unpack_from(">H", d, p)[0]
            p += 2
            p += (s - p) % 4
        elif t == 0x3F0:
            while be(p):
                p += 4 * (be(p) & 0xFFFFFF) + 8
            p += 4
        elif t == 0x3F1:
            p += 4 + 4 * be(p)
        elif t != 0x3F2:
            sys.exit("hunk $%x" % t)


def bad(code):
    """(offset, what) of each instruction that a 68060 lacks"""
    for at, w in m68klen.walk(code):
        op = w[0]
        if len(w) > 1 and op & 0xFF80 == 0x4C00 and w[1] & 0x87F8 == 0x0400 and op & 0x38 != 8:     # (more bits set, or An: data)
            yield at, "div.l, 64 bit dividend" if op & 0x40 else "mul.l, 64 bit product"
        elif op & 0xF138 == 0x0108:
            yield at, "movep"
        elif len(w) > 1 and op & 0xF9C0 == 0x00C0 and op >> 9 & 3 != 3 and op & 0x38 >= 0x10 and not w[1] & 0x07FF:
            yield at, "chk2" if w[1] & 0x0800 else "cmp2"
        elif op in (0x0CFC, 0x0EFC) and len(w) > 2 and not (w[1] | w[2]) & 0x0E38:     # bits that are 0 in a real one
            yield at, "cas2"


def surely(text):
    """gcc never writes the others: a table or a string"""
    return not text.startswith(("movep", "chk2", "cmp2"))


def main(paths):
    rc = 0
    for path in paths:
        k = 0
        for h, code in enumerate(code_hunks(open(path, "rb").read())):
            for at, text in bad(code):
                print("%s: code hunk %d +$%05x  %s%s" % (path, h, at, text, "" if surely(text) else "   (data?)"))
                k += surely(text)
        print("%s: %s" % (path, "%d instructions a 68060 lacks" % k if k else "ok"))
        rc |= k > 0
    return rc


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]) if sys.argv[1:] else __doc__)
