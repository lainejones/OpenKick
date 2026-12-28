# SPDX-License-Identifier: MPL-2.0
"""keymaprig.py - a keymap.library (the original or ours) in a 68k emulator without a system: calls its vectors
from Python, thousands a second. Runs with amitools' Python (WSL: ~/amitools-venv/bin/python). See keymapcmp.py."""
import struct
from amitools.vamos.machine import Machine

EXEC, DATA, STACK = 0x10000, 0x40000, 0xF0000


def hunk(path):
    """-> code, reloc offsets (one CODE hunk)"""
    d = open(path, "rb").read()
    u = lambda o: struct.unpack_from(">I", d, o)[0]
    assert u(0) == 0x3F3 and u(8) == 1, "one hunk wanted"
    o, code, rel = 24, None, []
    while o < len(d):
        t = u(o) & 0x3FFFFFFF
        o += 4
        if t == 0x3E9:
            n = u(o) * 4
            code = d[o + 4:o + 4 + n]
            o += 4 + n
        elif t == 0x3EC:
            while u(o):
                n = u(o)
                rel += [u(o + 8 + 4 * i) for i in range(n)]
                o += 8 + 4 * n
            o += 4
        elif t == 0x3F2:
            break
        else:
            raise SystemExit("hunk $%x" % t)
    return code, rel


class Lib:
    """the CPU emulator is one for the whole process: all Libs share it, each with its own addresses"""
    m = None
    number = 0

    def __init__(self, path, cpu="68020"):
        if not Lib.m:
            Lib.m = Machine(Machine.parse_cpu_type(cpu)[0], ram_size_kib=1024, use_labels=False)
        m = Lib.m
        CODE, self.base = 0x20000 + 0x8000 * Lib.number, 0x18000 + 0x1000 * Lib.number
        Lib.number += 1
        self.mem, self.cpu = m.mem, m.cpu
        self.log, self.alloc = [], 0x60000
        code, rel = hunk(path)
        code = bytearray(code)
        for r in rel:
            struct.pack_into(">I", code, r, struct.unpack_from(">I", code, r)[0] + CODE)
        self.code, self.size = bytes(code), len(code)
        self.mem.w_block(CODE, bytes(code))
        self.trap = m.traps.setup(self._exec, auto_rts=True)
        for o in range(6, 1200, 6):
            self.mem.w16(EXEC - o, 0xA000 | self.trap)
        self.mem.w32(4, EXEC)
        self._init()

    def _exec(self, op, pc):
        lvo = EXEC - pc
        r = [self.cpu.r_reg(i) for i in range(16)]
        self.log.append((lvo, r))
        res = 0
        if lvo in (198, 684):                       # AllocMem, AllocVec
            res, self.alloc = self.alloc, self.alloc + ((r[0] + 7) & ~7)
        elif lvo == 498:                            # OpenResource
            res = 0
        elif lvo in (240, 246, 270):                # AddHead, AddTail, Enqueue: real
            l, n, w = r[8], r[9], self.mem.w32
            t = self.mem.r32(l + 8)
            w(n, l + 4), w(n + 4, t), w(t, n), w(l + 8, n)
        self.cpu.w_reg(0, res)

    def run(self, pc, regs):
        for i in range(15):
            self.cpu.w_reg(i, regs.get(i, 0xDADA0000 + i))
        self.m.run(pc, STACK, {i: regs.get(i, 0xDADA0000 + i) for i in range(15)})
        self.sp = self.cpu.r_reg(15)
        return [self.cpu.r_reg(i) for i in range(16)]

    def _init(self):
        c, mem = self.code, self.mem
        o = c.index(b"\x4a\xfc")
        self.tag = struct.unpack_from(">HIIBBBbIII", c, o)
        init = self.tag[9]
        if self.tag[3] & 0x80:
            size, vec, st, fn = [mem.r32(init + 4 * i) for i in range(4)]
            self.vec = []
            if mem.r16(vec) == 0xFFFF:
                v = vec + 2
                while mem.r16(v) != 0xFFFF:
                    self.vec.append(vec + mem.r16s(v))
                    v += 2
            else:
                while mem.r32(vec) != 0xFFFFFFFF:
                    self.vec.append(mem.r32(vec))
                    vec += 4
            self.pos, self.structinit = size, st
            for i, v in enumerate(self.vec):
                mem.w16(self.base - 6 * (i + 1), 0x4EF9)
                mem.w32(self.base - 6 * (i + 1) + 2, v)
            if st:
                self._initstruct(st, self.base)
            self.initret = self.run(fn, {0: self.base, 8: 0, 14: EXEC})[0] if fn else self.base
        else:
            self.initret = self.run(init, {0: 0, 8: 0, 14: EXEC})[0]

    def _initstruct(self, t, base):
        """exec's InitStruct, as the autodocs describe the table"""
        mem, o = self.mem, base
        while mem.r8(t):
            c = mem.r8(t)
            mode, size, n = c >> 6, (4, 2, 1)[(c >> 4) & 3], (c & 15) + 1
            if mode == 2:
                o, t = base + mem.r8(t + 1), t + 2
            elif mode == 3:
                o, t = base + (mem.r32(t) & 0xFFFFFF), t + 4
            else:
                t += 1
            if size > 1:
                t += t & 1
            for i in range(n):
                for b in range(size):
                    mem.w8(o, mem.r8(t + b))
                    o += 1
                if mode != 1:
                    t += size
            if mode == 1:
                t += size
            t += t & 1

    def call(self, lvo, regs):
        return self.run(self.vec[lvo // 6 - 1], dict(regs, **{}) | {14: self.base})
