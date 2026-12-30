#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""snooptest.py EXPANSION... - memory boards without a CFGIN wire on the pretended bus of busrig.py: is such a board found?

GottaGoFastRAM's branch "snoopy" listens to what is read at $E80000. Only when an empty slot has been read up to $3C, so that every other board has its
address, does it answer itself: to the next question. 3.1 asks once more after an empty answer. The model follows what RTL/gottagofast.v of that branch does on the bus.
Runs with amitools' Python in WSL, after `sh tests/busrig.sh`; for the modules of the A500, A2000 and A1200; the A4000's misses such a board, 3.1's too. Exit code 1 if one is missed."""
import sys

from busrig import *

SHUTUP = 4                                              # it has four blocks of 2 MB


class Snooper:
    def __init__(self):
        self.on = self.nxt = False
        self.bad, self.state, self.r0, self.r1 = 0, 0, 0, 0

    def read(self, o, v):
        """v: the upper four bits of the bus"""
        o &= 0x1FE
        if o == 0:
            self.r0 = v
        elif o == 2:
            self.r1 = v
        elif o == 0x0C and v != 15:
            self.nxt = True
        elif o in (0x10, 0x12, 0x14, 0x16) and v == 15:
            self.bad |= 1 << (o - 0x10) // 2
        elif o == 0x3C and (self.nxt or self.bad == 15):
            self.on = True

    def write(self, o):
        """another board gets its address: that much less to offer"""
        if o & 0x1FE == 0x48 and self.r0 >> 2 == 3:
            n = self.r1 & 7
            if n == 0 or n == 7 and self.state >= 2:
                self.state = SHUTUP
            elif n == 7:
                self.state += 2
            elif n in (4, 5, 6) and self.state < SHUTUP:
                self.state += 1


class Listening(Rig):
    def __init__(self, *a, **k):
        self.snoop = Snooper()
        super().__init__(*a, **k)

    def bus(self, a, size, write, val):
        v, s = super().bus(a, size, write, val), self.snoop
        if a >> 16 == 0xE8 and not s.on:
            for i in range(size):
                if (a + i) & 1:
                    continue
                if write:
                    s.write(a + i)
                else:
                    s.read(a + i, v >> 8 * (size - 1 - i) + 4 & 15)
            if s.on:                                    # from the next question on it is a board like the others
                self.boards += [Board(0xE6, 0x68, 0x80, 0x07DB) for _ in range(SHUTUP - s.state)]
        return v


def one(path, cpu, others):
    g = Listening(path, cpu=cpu, boards=[Board(*b, 0, 5) for b in others])
    try:
        for t in g.tags[:2]:
            g.run(t[9], {0: 0, 8: 0, 14: EXEC}, 3_000_000)
    except RuntimeError as e:
        return "NO END: %s" % e, []
    n = sum(b.state == "configured" and b.manuf == 0x07DB for b in g.boards)
    return "%d of %d blocks, memory %s" % (n, SHUTUP - g.snoop.state, " ".join("$%x+%dK" % (m[3], m[0] >> 10) for m in g.memlists) or "none"), n >= SHUTUP - g.snoop.state


CASES = {"alone": [], "a 64 KB card": [(0xC1, 1)], "a card and 2 MB": [(0xC1, 1), (0xE6, 2)], "4 MB": [(0xE7, 2)], "8 MB, nothing to add": [(0xE0, 2)]}
fail = 0
for p in sys.argv[1:]:
    print(p)
    for name, others in CASES.items():
        for cpu in ("68020",) if "12" in p else ("68000", "68030"):
            what, ok = one(p, cpu, others)
            fail |= not ok
            print("  %-22s %s: %s%s" % (name, cpu, what, "" if ok else "   MISSED"))
sys.exit(fail)
