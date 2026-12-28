# SPDX-License-Identifier: MPL-2.0
"""m68klen.py - how many words a 68000-68060 instruction has (M68000 Family Programmer's Reference Manual). Enough to walk through code
from one instruction to the next; what is no instruction counts as one word."""
import struct


class Bad(Exception):
    pass


def ea(w, i, mode, reg, imm=1):
    """extension words of an effective address whose own words begin at w[i]"""
    if mode < 5:
        return 0
    if mode == 5 or mode == 7 and reg in (0, 2):
        return 1
    if mode == 7 and reg == 1:
        return 2
    if mode == 7 and reg == 4:
        return imm
    if mode == 7 and reg != 3:
        raise Bad
    x = w[i]
    if not x & 0x100:                                       # (reserved patterns count like objdump does: only data has them)
        return 1
    return 1 + (0, 0, 1, 2)[x >> 4 & 3] + (0, 0, 1, 2)[x & 3]


def _len(w, i):
    op = w[i]
    mode, reg, size, line = op >> 3 & 7, op & 7, op >> 6 & 3, op >> 12
    imm = (1, 1, 2, 1)[size]

    def e(skip=1, im=1):
        return skip + ea(w, i + skip, mode, reg, im)

    if line == 0:
        if op & 0x100:
            return 2 if mode == 1 else e()
        kind = op >> 9 & 7
        if kind == 4:
            return e(2)
        if size == 3:
            if op in (0x0CFC, 0x0EFC):
                return 3
            if kind == 3 and mode < 2:
                return 1
            return e(2)
        if kind == 7:
            return e(2)
        if mode == 7 and reg == 4:
            if kind in (0, 1, 5) and size < 2:
                return 2
            raise Bad
        return e(1 + imm)
    if line in (1, 2, 3):
        n = e(1, 2 if line == 2 else 1)
        m, r = op >> 6 & 7, op >> 9 & 7
        if m == 7 and r > 1:
            raise Bad
        return n + ea(w, i + n, m, r)
    if line == 4:
        if op == 0x4AFC:
            return 1
        if op & 0x1C0 == 0x1C0 and not op & 0xE38 == 0x800:
            return e()                                          # lea
        if op & 0x100:
            if op & 0xFFF8 == 0x49C0:
                return 1
            if op & 0x40:
                raise Bad
            return e(1, 1 if op & 0x80 else 2)                  # chk
        if op & 0xF80 == 0xE00 or op & 0xF80 == 0xE80:
            if op >= 0x4E80:
                return e()                                      # jsr jmp
            if op < 0x4E40 or op in (0x4E78, 0x4E79) or op >= 0x4E7C:
                raise Bad
            return 2 if op & 0xFFF8 == 0x4E50 or op in (0x4E72, 0x4E74, 0x4E7A, 0x4E7B) else 1
        if op & 0xFFF8 == 0x4808:
            return 3                                            # link.l
        if op & 0xFB80 == 0x4880:
            return 1 if mode == 0 and not op & 0x400 else e(2)  # ext movem
        if op & 0xFF80 == 0x4C00:
            return e(2, 2)                                      # mul div .l
        return e(1, imm)
    if line == 5:
        if size == 3:
            if mode == 1:
                return 2
            if mode == 7 and reg > 1:
                return {2: 2, 3: 3, 4: 1}[reg] if reg < 5 else 1
        return e()
    if line == 6:
        return {0: 2, 0xFF: 3}.get(op & 0xFF, 1)
    if line == 7:
        if op & 0x100:
            raise Bad
        return 1
    if line == 10:
        raise Bad
    if line == 14:
        if size == 3:
            return e(2) if op & 0x800 else e()
        return 1
    if line == 15:
        if op & 0xE00 == 0x200:                                 # FPU
            kind = op >> 6 & 7
            if kind == 0:
                x = w[i + 1]
                return e(2, (2, 2, 6, 6, 1, 4, 1, 1)[x >> 10 & 7] if x & 0xE000 == 0x4000 else 2)
            if kind == 1:
                if mode == 1:
                    return 3
                if mode == 7 and reg in (2, 3, 4):
                    return {2: 3, 3: 4, 4: 2}[reg]
                return e(2)
            if kind in (2, 3):
                return kind
            if kind in (4, 5):
                return e()
            raise Bad
        if op & 0xFE0 == 0x600:
            return 3                                            # move16
        if op & 0xFF8 == 0x620:
            return 2
        if op & 0xFFFF == 0xF800:
            return 3                                            # lpstop
        if op & 0xE00 == 0x400:
            return 1                                            # cinv cpush pflush
        if op & 0xFC0 == 0:
            return e(2)                                         # 68030 MMU
        raise Bad
    # 8 9 B C D
    way = op >> 6 & 7
    if way in (3, 7):
        return e(1, 2 if way == 7 and line not in (8, 12) else 1)
    if way > 3 and mode < 2:
        return 2 if line == 8 and way in (5, 6) else 1
    return e(1, imm)


def walk(code):
    """yields (offset, words of the instruction)"""
    n = len(code) // 2
    w = struct.unpack_from(">%dH" % n, code) + (0,) * 12
    i = 0
    while i < n:
        try:
            k = _len(w, i)
        except Bad:
            k = 1
        yield 2 * i, w[i:i + k]
        i += k
