# SPDX-License-Identifier: MPL-2.0
"""busrig.py - expansion.library (the original or ours) on a pretended Zorro bus with a pretended exec, without booting anything.
tests/busrig.sh makes out/busrig.so first. Every Rig is a machine of its own, one at a time in a process."""
import ctypes as C
import os
import struct

from keymaprig import hunk

HERE = os.path.dirname(os.path.abspath(__file__))
SO = C.CDLL(os.path.join(HERE, "..", "out", "busrig.so"))
BUS = C.CFUNCTYPE(C.c_uint, C.c_uint, C.c_int, C.c_int, C.c_uint)
TRAP = C.CFUNCTYPE(None, C.c_uint, C.c_uint)
CPUS = {"68000": 1, "68EC020": 3, "68020": 4, "68030": 6, "68040": 8}
EXEC, CODE, HEAP, STACK = 0x00C10000, 0x00F90000, 0x00C20000, 0x00C0F000
LVO = {222: "AllocEntry", 228: "FreeEntry", 198: "AllocMem", 210: "FreeMem", 618: "AddMemList", 396: "AddLibrary", 84: "MakeLibrary", 90: "MakeFunctions", 78: "InitStruct",
       558: "InitSemaphore", 564: "ObtainSemaphore", 570: "ReleaseSemaphore", 552: "OpenLibrary", 414: "CloseLibrary", 408: "OldOpenLibrary",
       270: "Enqueue", 240: "AddHead", 246: "AddTail", 252: "Remove", 258: "RemHead", 264: "RemTail", 276: "FindName", 624: "CopyMem", 630: "CopyMemQuick",
       534: "TypeOfMem", 132: "Forbid", 138: "Permit", 636: "CacheClearU", 642: "CacheClearE", 426: "SumLibrary", 420: "SetFunction",
       120: "Disable", 126: "Enable", 684: "AllocVec", 690: "FreeVec", 102: "InitResident", 96: "FindResident", 30: "Supervisor", 150: "SuperState", 156: "UserState", 108: "Alert"}


class Board:
    """one autoconfig board. type..reserved as the software should see them (not inverted)"""

    def __init__(self, type, product=1, flags=0, manuf=2011, serial=0, diag=0, res03=0, reserved=(0, 0, 0, 0), area=0xE80000, stays=False, rom=b""):
        self.type, self.product, self.flags, self.manuf, self.serial, self.diag = type, product, flags, manuf, serial, diag
        self.area, self.stays, self.rom = area, stays, rom
        inv = struct.pack(">BBBHIH4B", product, flags, res03, manuf, serial, diag, *reserved)
        self.bytes = bytes([type]) + bytes(b ^ 0xFF for b in inv)
        self.base, self.state, self.regs, self.real = None, "", {}, None
        n = type & 7
        self.size = 0x10000 << n - 1 if n else 0x800000
        if type & 0xC0 == 0x80 and flags & 0x20:
            self.size = 0x1000000 << n

    def nibble(self, n):
        """n: number of the nibble, 0..; behind the ROM part the registers read as 'nothing', inverted 0"""
        b = self.bytes[n >> 1] if n < 32 else (0xFF if n >= 0x20 else 0)
        return b & 15 if n & 1 else b >> 4


def mirrored(base, size, each):
    """for Rig(extra=): memory of `each` bytes that shows up again and again over `size`"""
    m = {}

    def f(g, a, n, write, v):
        if not base <= a < base + size:
            return None
        o = (a - base) % each
        if write:
            for i in range(n):
                m[o + i] = v >> 8 * (n - 1 - i) & 255
            return v
        return int.from_bytes(bytes(m.get(o + i, o >> 12 & 255) for i in range(n)), "big")
    return f


class Rig:
    now = None

    def __init__(self, path, cpu="68030", boards=(), empty=0xFF, ram=(), extra=None):
        Rig.now = self
        self.boards, self.empty, self.log, self.calls, self.memlists = list(boards), empty, [], [], []
        self.heap, self.err, self.hook, self.libs, self.trace, self.other = HEAP, None, {}, {}, [], []
        self.noentry, self.blocks = False, []
        self.extra = extra                              # function(rig, addr, size, write, val) for other addresses; None: nobody there
        SO.rig_clear()
        self.ram(0, 0x10000), self.ram(0xF80000, 0x80000), self.ram(0xC00000, 0x180000)
        for a, n in ram:
            self.ram(a, n)
        SO.rig_init(CPUS[cpu], CB, CT)
        code, rel = hunk(path)
        code = bytearray(code)
        for r in rel:
            struct.pack_into(">I", code, r, struct.unpack_from(">I", code, r)[0] + CODE)
        self.code = bytes(code)
        self.put(CODE, self.code)
        for o in range(6, 1200, 6):
            self.w(EXEC - o, 0xA000, 2)
        self.w(4, EXEC)
        self.w(STACK + 16, 0xAFFF, 2)
        self.w(EXEC + 296, {"68000": 0, "68EC020": 3, "68020": 3, "68030": 7, "68040": 15}[cpu], 2)      # AttnFlags
        self.w(EXEC + 378, EXEC + 382), self.w(EXEC + 382, 0), self.w(EXEC + 386, EXEC + 378)       # LibList
        self.tags = []
        i = -1
        while (i := self.code.find(b"\x4a\xfc", i + 1)) >= 0:
            t = struct.unpack_from(">HIIBBBbIII", self.code, i)
            if t[1] == CODE + i:
                self.tags.append(t)

    def ram(self, a, n, on=1):
        SO.rig_ram(C.c_uint(a), n >> 16, on)

    # memory
    def get(self, a, n):
        b = C.create_string_buffer(n)
        SO.rig_get(C.c_uint(a), b, n)
        return b.raw

    def put(self, a, d):
        SO.rig_put(C.c_uint(a), bytes(d), len(d))

    def r(self, a, n=4):
        return int.from_bytes(self.get(a, n), "big")

    def w(self, a, v, n=4):
        self.put(a, (v & (1 << 8 * n) - 1).to_bytes(n, "big"))

    def str(self, a):
        if not a:
            return None
        s = self.get(a, 80)
        return s[:s.index(0)].decode("latin1") if 0 in s else "?"

    def nodes(self, l):
        out, n = [], self.r(l)
        while n and self.r(n) and len(out) < 200:
            out.append(n)
            n = self.r(n)
        return out

    # CPU
    def reg(self, i, v=None):
        if v is None:
            return SO.m68k_get_reg(None, i) & 0xFFFFFFFF
        SO.m68k_set_reg(i, C.c_uint(v & 0xFFFFFFFF))

    def run(self, pc, regs={}, limit=30_000_000):
        a = (C.c_uint * 16)(*[regs.get(i, 0xDADA0000 + i) for i in range(16)])
        a[15] = STACK
        self.w(STACK, STACK + 16)
        bad = SO.rig_go(a, C.c_uint(pc), limit)
        if self.err:
            raise self.err
        if bad:
            raise RuntimeError("does not end, pc %x" % self.reg(16))
        self.d = list(a)
        return a[0]

    def call(self, lvo, limit=30_000_000, **regs):
        """call(30, a0=.., d0=..)"""
        n = {("d" if i < 8 else "a") + str(i & 7): i for i in range(16)}
        return self.run(self.lib - lvo, {n[k]: v & 0xFFFFFFFF for k, v in regs.items()} | {14: self.lib}, limit)

    # the bus
    def bus(self, a, size, write, val):
        area = a & 0xFFFF0000
        if area not in (0xE80000, 0xFF000000):
            v = self.extra(self, a, size, write, val) if self.extra else None
            self.other.append((("w" if write else "r") + str(size), a, val if write else v))
            return int.from_bytes(bytes([self.empty]) * size, "big") if v is None else v
        b = next((b for b in self.boards if not b.state and area in (b.area if isinstance(b.area, tuple) else (b.area,))), None)
        if b is not next((b for b in self.boards if not b.state), None):
            b = None                                    # the chain: only the first one not yet configured answers
        self.trace.append((("w" if write else "r") + str(size), a, val if write else None))
        if not write:
            v = 0
            for i in range(size):
                x, by = a + i, self.empty
                o = x & 0xFFFF
                if b and not o & 1:
                    if area == 0xFF000000:
                        n = (o & 0xFF) // 4 * 2 + (o >> 8 & 1) if not o & 3 and o < 0x200 else None
                    else:
                        n = o // 2
                    by = (b.nibble(n) << 4 | 0xF) if n is not None and n < 64 else self.empty
                v = v << 8 | by
            return v
        if b:
            o = a & 0xFFFF
            b.regs[o] = (size, val)
            if o in (0x4C,):
                b.state = "shut up"
            elif o == 0x48 and b.type & 0xC0 == 0xC0:
                b.state, b.base = "configured", (val >> 8 * (size - 1) & 0xFF) << 16
            elif o == 0x44 and b.type & 0xC0 != 0xC0:
                b.state = "configured"
                hi = val & 0xFFFF if size == 2 else (val & 0xFF) << 8
                b.base = hi << 16
            if b.base is not None:
                self.ram(b.base, max(b.real or b.size, 0x10000))
                self.put(b.base, b.rom)
        return 0

    def alloc(self, n, dirty=False):
        a = self.heap = (self.heap + 15) & ~15
        self.heap += n + 16
        self.put(a, (b"\xC7" if dirty else b"\0") * n)
        self.blocks.append((a, n, 0))
        return a

    def dos(self, on):
        """dos.library 40 in memory, with an empty device list, or gone again"""
        if on:
            d, t = 0xC78000, 0xC70000
            for o in range(6, 1200, 6):
                self.w(d - o, 0xA100, 2)
            self.w(d + 20, 40, 2), self.w(d + 34, t + 0x200), self.w(t + 0x200 + 24, t + 0x300 >> 2), self.w(t + 0x304, 0)
            self.w(EXEC + 276, t), self.w(t + 8, 13, 1)
            self.dosbase, self.info, self.libs["dos.library"] = d, t + 0x300 >> 2, d
        else:
            self.libs.pop("dos.library", None)

    # exec
    def trap(self, op, pc):
        if op == 0xA100:
            self.calls.append(("dos-%d" % (self.dosbase - pc), [self.reg(i) for i in range(16)]))
            return self.reg(0, 1)
        lvo = EXEC - pc
        name = LVO.get(lvo, "exec-%d" % lvo)
        d, a = self.reg, lambda i: self.reg(8 + i)
        res = None
        if not 0 < lvo < 1300:
            raise RuntimeError("wild jump, pc %x" % pc)
        self.calls.append((name, [d(i) for i in range(16)]))
        if name in self.hook:
            res = self.hook[name](self)
        elif name in ("AllocMem", "AllocVec"):
            res = self.alloc(d(0), not d(1) & 0x10000)
        elif name in ("FreeMem", "FreeVec"):
            self.blocks = [x for x in self.blocks if x[0] != a(1)]
        elif name == "AllocEntry":                      # struct MemList: 14 bytes node, count, pairs (requirements, size)
            n = self.r(a(0) + 14, 2)
            if self.noentry:
                res = 0x80010000
            else:
                res = self.alloc(16 + 8 * n)
                self.w(res + 14, n, 2)
                self.entries = []
                for i in range(n):
                    req, size = self.r(a(0) + 16 + 8 * i), self.r(a(0) + 20 + 8 * i)
                    m = self.alloc(size, not req & 0x10000)
                    self.entries.append((m, size, req))
                    self.w(res + 16 + 8 * i, m), self.w(res + 20 + 8 * i, size)
        elif name in ("Enqueue", "AddHead", "AddTail"):
            l, n = a(0), a(1)
            p = self.r(l + 8) if name == "AddTail" else l
            if name == "Enqueue":
                pri = lambda x: struct.unpack("b", self.get(x + 9, 1))[0]
                while self.r(self.r(p)) and pri(self.r(p)) >= pri(n):
                    p = self.r(p)
            s = self.r(p)
            self.w(n, s), self.w(n + 4, p), self.w(p, n), self.w(s + 4, n)
        elif name == "Remove":
            n = a(1)
            self.w(self.r(n + 4), self.r(n)), self.w(self.r(n) + 4, self.r(n + 4))
        elif name in ("RemHead", "RemTail"):
            l = a(0)
            n = self.r(l) if name == "RemHead" else self.r(l + 8)
            other = self.r(n) if name == "RemHead" else self.r(n + 4)
            res = n if other else 0
            if other:
                self.w(self.r(n + 4), self.r(n)), self.w(self.r(n) + 4, self.r(n + 4))
        elif name == "MakeLibrary":
            res = self.makelib(a(0), a(1), a(2), d(0), d(1))
        elif name == "InitStruct":
            self.initstruct(a(1), a(2), d(0))
        elif name in ("CopyMem", "CopyMemQuick"):
            self.put(a(1), self.get(a(0), d(0)))
        elif name in ("OpenLibrary", "OldOpenLibrary"):
            res = self.libs.get(self.str(a(1)), 0)
        elif name == "AddLibrary":
            self.lib = a(1)
            self.libs[self.str(self.r(a(1) + 10))] = a(1)
        elif name == "AddMemList":
            self.memlists.append((d(0), d(1), d(2), a(0), self.str(a(1))))
        elif name == "TypeOfMem":
            res = 0
        if res is not None:
            self.reg(0, res)

    def makelib(self, vec, struct_, fn, size, seg):
        v = []
        if self.r(vec, 2) == 0xFFFF:
            o = vec + 2
            while self.r(o, 2) != 0xFFFF:
                x = self.r(o, 2)
                v.append(vec + x - (x >> 15 << 16))
                o += 2
        else:
            while self.r(vec) != 0xFFFFFFFF:
                v.append(self.r(vec))
                vec += 4
        self.vec, self.pos = v, size
        base = (self.heap + 15 & ~15) + (6 * len(v) + 15 & ~15)
        self.heap = base + size + 16
        self.put(base, b"\0" * size)
        for i, x in enumerate(v):
            self.w(base - 6 * i - 6, 0x4EF9, 2), self.w(base - 6 * i - 4, x)
        self.w(base + 16, 6 * len(v), 2), self.w(base + 18, size, 2)
        if struct_:
            self.initstruct(struct_, base, 0)
        self.lib, self.initfn = base, fn
        return base

    def initstruct(self, t, base, size):
        o = base
        r = self.r
        while r(t, 1):
            c = r(t, 1)
            mode, sz, n = c >> 6, (4, 2, 1)[c >> 4 & 3], (c & 15) + 1
            if mode == 2:
                o, t = base + r(t + 1, 1), t + 2
            elif mode == 3:
                o, t = base + (r(t) & 0xFFFFFF), t + 4
            else:
                t += 1
            if sz > 1:
                t += t & 1
            for i in range(n):
                self.put(o, self.get(t, sz))
                o += sz
                if mode != 1:
                    t += sz
            if mode == 1:
                t += sz
            t += t & 1


def _bus(a, size, write, val):
    try:
        return Rig.now.bus(a, size, write, val) & 0xFFFFFFFF
    except Exception as e:
        Rig.now.err = e
        return 0


def _trap(op, pc):
    try:
        Rig.now.trap(op, pc)
    except Exception as e:
        Rig.now.err = Rig.now.err or e


CB, CT = BUS(_bus), TRAP(_trap)
