#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""expcmp.py ORIGINAL OURS [SECONDS] [SEED] - does our expansion.library answer like the original?

Random sets of boards on a pretended bus (busrig.py): addresses, ConfigDevs, memory lists, slot map, board ROMs and what they are
called with; then random calls of the library's functions. For the Zorro III version give the A4000 modules.
Runs with amitools' Python in WSL, after `sh tests/busrig.sh`. Exit code 1 if anything differs that is not one of the known faults of 3.1."""
import collections
import random
import sys
import time

from busrig import *

LOG, MB = 0xC90000, 1 << 20
Z2, Z3 = 0xE80000, 0xFF000000
z3mod, a1200 = "4000" in sys.argv[1], "1200" in sys.argv[1]
rnd = random.Random(int(sys.argv[4]) if len(sys.argv) > 4 else 1)


def romcode(ret):
    """pushes all registers onto the log and gives back ret"""
    return bytes.fromhex("48e7ffff" "2079%08x" "43d7" "700f" "20d9" "51c8fffc" "23c8%08x" "4fef0040" "203c%08x" "4e75" % (LOG, LOG, ret))


def lay(d, conf):
    w = conf & 0xC0
    if w == 0:
        return b"".join(bytes([x & 0xF0 | 0xF, 0xFF, (x << 4 | 0xF) & 0xFF, 0xFF]) for x in d)
    return b"".join(bytes([x, 0xFF]) for x in d) if w == 0x40 else d


def board(spec):
    t, prod, fl, man, ser, vec, r3, res, area, rom, size = spec
    b = Board(t, prod, fl, man, ser, vec, r3, res, area, rom=rom)
    b.real = size
    return b


def random_board():
    c, P = rnd.random(), rnd.randrange
    mem = c < .45
    if z3mod and rnd.random() < .5:
        t = 0x80 | (P(8) if P(6) == 0 else P(4))
        fl = 0x10 | (0x20 if rnd.random() < .7 else 0) | (P(16) if P(2) else 0)
        area = rnd.choice((Z3, Z3, Z2, (Z2, Z3)))
    else:
        t, fl = 0xC0 | rnd.choice((1, 1, 1, 2, 3, 4, 5, 6, 7, 0)), 0x80 if mem and P(3) else 0
        area = rnd.choice((Z2, Z2, (Z2, Z3))) if z3mod else Z2
    if mem:
        t |= 0x20
    if P(12) == 0:
        fl |= 0x40
    rom, vec = b"", 0
    if P(3) == 0:
        t |= 0x10
        vec = rnd.choice((0x80, 0x100, 0x2000, 0, 0xFE00 - 0x400))
        conf = rnd.choice((0x90, 0x50, 0x10, 0x90, 0x50, 0x10, 0xD0, 0x20, 0x80, 0))
        code = romcode(P(3))
        body = code + bytes(P(256) for _ in range(P(40)))
        if P(5) == 0:
            body += bytes(600)
        point = 0 if P(6) == 0 else 14
        boot = 0 if P(6) == 0 else 14
        rom = b"\xEE" * vec + lay(struct.pack(">BBHHHHHH", conf, P(256), 14 + len(body), point, boot, P(20), 0, 0) + body, conf)
    if P(8) == 0:
        t |= 8
    size = None
    if t & 0xC0 == 0x80 and fl & 15 == 1 and mem:
        size = rnd.choice((512 << 10, MB, 2 * MB, 8 * MB, 16 * MB))
    return (t, P(256), fl, rnd.choice((2011, 1, 0xFFFE, P(1, 65535), 0 if P(9) == 0 else 5)), P(1 << 32), vec, 1 if P(25) == 0 else 0,
            tuple(P(256) for _ in range(4)) if P(4) == 0 else (0,) * 4, area, rom, size)


OLD = 0xD60000          # an ExecBase from before the reset, in memory that expansion has just made visible; ColdCapture code behind it


def putold(g, seed):
    r = random.Random(seed)
    f = bytearray(r.randbytes(0x280))
    struct.pack_into(">I", f, 38, ~OLD & 0xFFFFFFFF if r.random() < .85 else r.getrandbits(32))
    struct.pack_into(">3I", f, 42, r.choice((0, OLD + 0x400)), r.choice((0, 0xF90010)), r.choice((0, 0xF90020)))
    n = 0xFFFF - sum(struct.unpack_from(">24H", f, 34)) & 0xFFFF
    struct.pack_into(">H", f, 82, n if r.random() < .85 else r.getrandbits(16))
    g.put(OLD, f)
    # ColdCapture: note a6, count, spoil the registers, jmp (a5)
    g.put(OLD + 0x400, bytes.fromhex("23ce00d60500 52b900d60504 7e55 7c55 247c12345678 267c12345678 2c7c12345678 4ed5"))
    g.put(OLD + 0x500, bytes(8))
    g.w(EXEC + 38, OLD if r.random() < .95 else r.choice((0, OLD + 1, ~EXEC)))


def start(path, specs, ram, empty, cpu, mir=None, old=None):
    g = Rig(path, cpu=cpu, boards=[board(s) for s in specs], empty=empty, ram=ram, extra=mirrored(*mir) if mir else None)
    machines.append(g)
    g.cpu = cpu
    g.w(LOG, LOG + 16)
    g.first = g.boards
    if old is not None:
        putold(g, old)
    g.run(g.tags[0][9], {0: 0, 8: 0, 14: EXEC}, 3_000_000)
    g.run(g.tags[1][9], {0: 0, 8: 0, 14: EXEC})
    return g


machines = []


def cds(g):
    return g.nodes(g.lib + 60)


def state(g):
    """what can be compared: addresses in the pretended system's heap as numbers"""
    L = cds(g)
    out = {"boards": [(b.state, b.base) for b in g.boards]}
    c = []
    for x in L:
        d = g.get(x, 68)
        copy = struct.unpack_from(">I", d, 28)[0]
        if copy and d[16] & 0x10 and any(copy == q for q, _, _ in g.blocks):
            n = g.r(copy + 2, 2)
            d = d[:28] + b"COPY" + d[32:] + g.get(copy, n)
        c.append(d[8:])
    out["configdevs"] = c
    out["old ExecBase"] = [g.get(EXEC + 42, 12), g.get(EXEC + 514, 16), g.get(EXEC + 546, 12), g.get(OLD + 42, 4), g.get(OLD + 0x500, 8)]
    out["memory"] = [m for m in g.memlists]
    out["flags, map, next"] = g.get(g.lib + 34, 6), g.get(g.lib + 88, 256).hex(), hex(g.r(g.lib + 40))
    calls, e, o = [], g.r(LOG), LOG + 16
    while o < e:
        r = struct.unpack(">16I", g.get(o, 64))
        a0, a2, a3, a5, a6 = r[8], r[10], r[11], r[13], r[14]
        calls.append((a0, L.index(a3) if a3 in L else "?", a5 == g.lib, a6 == EXEC, a2 != 0))
        o += 64
    out["ROM calls"] = calls
    out["left in memory"] = sorted(n for a, n, q in g.blocks if n not in (68,))
    return out


def pieces(l):
    """a memory list with straight addresses, neighbours joined"""
    out = []
    for size, attr, pri, base, name in l:
        base &= ~15
        if out and out[-1][3] + out[-1][0] == base and out[-1][1:3] == [attr, pri]:
            out[-1][0] += size
        else:
            out.append([size, attr, pri, base])
    return out


def known(k, a, b, ga, gb, ea, eb):
    """faults of 3.1 that ours does not repeat; docs/expansion.md"""
    if k == "memory" and a and b and pieces(a) == pieces(b):
        return "address of memory off by a board's flags (1 to 15)"
    if isinstance(a, str) or not ea:
        return "does not end"
    if any(s.state and s.type & 0xC0 != 0xC0 and s.flags & 0x20 and s.type & 7 == 7 for s in ga.first):
        return "Zorro III size 7 (reserved) configured at 0"
    if any(s.state == "configured" and s.type & 0xC0 != 0xC0 and s.base == 0 for s in ga.first):
        return "Zorro III space full: configured at 0, over chip RAM"
    if any(s.state and s.type & 0xC0 != 0xC0 and s.flags & 14 == 14 for s in ga.first):
        return "Zorro III subsize 14, 15 (reserved): a size of -64 KB"
    if ea > 0xFF000000 or ea < 0x40000000:
        return "Zorro III space given out past the end"
    return None


FUNCS = ("alloc", "allocboard", "free", "find", "byte", "bind", "makedos", "addboot", "adddos", "addcd", "remcd", "wbyte", "wword")


def random_call(g, rnd):
    """one call with random arguments: what, arguments, answer"""
    f, P = rnd.choice(FUNCS), rnd.randrange
    gs = [g]
    g.what = f
    A = 0xC80000
    for g in gs:
        g.calls.clear(), g.trace.clear()
    ans = []
    if f == "alloc":
        n, al = rnd.choice((1, 1, 2, 3, 4, 5, 7, 8, 16, 32, 64, 100, 128)), rnd.choice((0, 0, 0, 1, 2, 3, 7, 16, 32, 64))
        return f, (n, al), [g.call(54, d0=n, d1=al) for g in gs]
    if f == "allocboard":
        n = P(256)
        return f, n, [g.call(42, d0=n) for g in gs]
    if f == "free":
        used = [i for i in range(256) if not gs[0].r(gs[0].lib + 88 + i, 1) and (0x20 <= i < 0xA0 or 0xE9 <= i < 0xF0)]
        if not used:
            return f, None, [0]
        i = rnd.choice(used)
        n = 1
        while i + n in used and P(3):
            n += 1
        for g in gs:
            g.call(90, d0=i, d1=n)
        return f, (i, n), [(g.get(g.lib + 88, 256), [c[0] for c in g.calls]) for g in gs]
    if f == "find":
        L = [cds(g) for g in gs]
        o = P(len(L[0]) + 1)
        x = rnd.choice(L[0]) if L[0] else None
        m, p = (gs[0].r(x + 20, 2), gs[0].r(x + 17, 1)) if x else (5, 5)
        m, p = rnd.choice((m, m, -1, m | 0x50000, P(65536))), rnd.choice((p, -1, p + 256, P(256)))
        for g, l in zip(gs, L):
            r = g.call(72, a0=l[o - 1] if o else 0, d0=m, d1=p)
            ans.append(l.index(r) if r in l else r)
        return f, (o, m, p), ans
    if f == "byte":
        a, o = rnd.choice((Z2, Z3 if z3mod else Z2, 0x200000)), P(64)
        for g in gs:
            r = g.call(96, a0=a, d0=o)
            ans.append((r & 255, sorted(x[1] for x in g.trace)))
        return f, (hex(a), o), ans
    if f in ("wbyte", "wword"):
        a, o, v = rnd.choice((Z2, Z3 if z3mod else Z2, 0xE90000)), P(32), P(65536)
        for g in gs:
            g.boards = []
            g.other.clear()
            g.call(114 if f == "wbyte" else 162, a0=a, d0=o, d1=v)
            ans.append(g.trace + g.other)
        return f, (hex(a), o, hex(v)), [list(map(str, x)) for x in ans]
    if f == "bind":
        d, n = bytes(P(256) for _ in range(40)), P(40)
        k = rnd.choice((16, 16, 20, P(16, 40)))
        for g in gs:
            g.put(A, d)
            g.call(132, a0=A, d0=n)
            g.put(A + 64, b"\xEE" * 48)
            r = g.call(138, a0=A + 64, d0=k)
            ans.append((r, g.get(A + 64, 48), g.get(g.lib + 44, 16)))
        return f, (n, k), ans
    if f in ("makedos", "addboot", "adddos"):
        n1, n2 = bytes(P(33, 127) for _ in range(P(31))), bytes(P(33, 127) for _ in range(P(40)))
        env = [P(20)]
        env += [P(1 << 32) for _ in range(env[0])]
        pri, fl, u, fl2, cd, dos = P(-128, 128), P(2), P(1 << 32), P(1 << 32), rnd.choice((0, 0x1234)), P(3) == 0
        for g in gs:
            g.put(A, struct.pack(">4I", A + 0x200, A + 0x300, u, fl2) + b"".join(struct.pack(">I", e) for e in env))
            g.put(A + 0x200, n1 + b"\0"), g.put(A + 0x300, n2 + b"\0")
            dn = g.call(144, a0=A)
            w = [g.r(dn + 4 * i) for i in range(11)]
            fs = [g.r(4 * w[7] + 4 * i) for i in range(4)]
            bs = lambda p: g.get(4 * p, g.r(4 * p, 1) + 2)
            t = (w[:7], w[8:10], bs(w[10]), fs[0], bs(fs[1]), g.get(4 * fs[2], 4 * len(env)), fs[3])
            if f != "makedos":
                g.dos(dos)
                g.calls.clear()
                r = g.call(36, d0=pri, d1=fl, a0=dn, a1=cd) if f == "addboot" else g.call(150, d0=pri, d1=fl, a0=dn)
                nodes = [g.get(x + 8, 12) for x in g.nodes(g.lib + 74)]
                nd = [(x[:2], x[2:6] if f == "addboot" and cd else g.str(int.from_bytes(x[2:6], "big")), x[6:8]) for x in nodes
                      if int.from_bytes(x[8:], "big") == dn]
                order = [struct.unpack("b", x[1:2])[0] for x in nodes]
                t += (r, nd, order, [c[0] if c[0] != "dos-642" else (c[0], g.str(c[1][1]), c[1][2]) for c in g.calls if c[0].startswith("dos-")],
                      g.r(4 * g.info + 4) == dn >> 2 if dos else None, g.r(dn))
                g.dos(False)
            ans.append(t)
        return f, (n1, n2, len(env), pri, fl, dos), ans
    if f == "addcd":
        for g in gs:
            c = g.call(48)
            g.w(c + 9, 0, 1)
            g.call(30, a0=c)
            ans.append((g.get(c + 8, 60), cds(g).index(c)))
        return f, None, ans
    if f == "remcd":
        L = [cds(g) for g in gs]
        if not L[0]:
            return f, None, [0]
        i = P(len(L[0]))
        for g, l in zip(gs, L):
            g.call(108, a0=l[i])
            g.calls.clear()
            g.call(84, a0=l[i])
            ans.append(([l.index(x) for x in cds(g)], [(c[0], c[1][0]) for c in g.calls]))
        return f, i, ans


def more(g, seed):
    r = random.Random(seed)
    if not specs_simple(g):
        return []
    out = []
    for _ in range(25):
        try:
            f, args, ans = random_call(g, r)
        except RuntimeError as e:
            f, args, ans = "crash", (g.cpu, g.what, [c[0] for c in g.calls]), ["did not end"]
        out.append((f, args, ans[0]))
        if f == "crash":
            break
    return out


def specs_simple(g):
    """no board in a state where 3.1 has already made a mess"""
    return g.r(g.lib + 40) < 0xF0000000 and not g.r(g.lib + 34, 1)


def fault(f, args, x, y):
    if f in ("adddos", "addboot") and len(x) == len(y) and all(p == q or "dos-642" in str(p) for p, q in zip(x, y)):
        if [(c[1] + ":" if c[0] == "dos-642" else c) for c in x[10]] == [(c[1] if c[0] == "dos-642" else c) for c in y[10]]:
            return "the handler is started with a name without colon"
    return None


def main():
    end = time.time() + (int(sys.argv[3]) if len(sys.argv) > 3 else 30)
    total, bad, why, shown = collections.Counter(), collections.Counter(), collections.Counter(), 0
    while time.time() < end:
        specs = [random_board() for _ in range(rnd.choice((0, 1, 1, 2, 3, 4, 5, 6, 9)))]
        ram, empty, cpu = [], rnd.choice((0xFF, 0xFF, 0)), rnd.choice(("68020", "68030") if z3mod else ("68EC020", "68020", "68030") if a1200 else ("68000", "68020", "68030"))
        if z3mod and rnd.random() < .6:
            n, m = rnd.choice((1, 4, 8, 16, 64)), rnd.choice((0, 0, 1, 16, 32, 128))
            ram = [(0x08000000 - n * MB, n * MB)] + ([(0x08000000, m * MB)] if m else [])
        elif a1200 and rnd.random() < .4:
            ram = [(0x08000000, rnd.choice((1, 2, 8, 32, 128)) * MB)]
        old = rnd.getrandbits(32) if rnd.random() < .5 else None
        mir = None                      # a processor card's memory that shows up more than once
        if (z3mod or a1200) and not (ram and ram[-1][0] == 0x08000000) and rnd.random() < .3:
            each = rnd.choice((1, 2, 4, 16, 64))
            mir = (0x08000000, each * rnd.choice((1, 2, 4)) * MB, each * MB)
        # there is only one memory: the original with everything first, then ours, from the same random numbers
        res, answers = [], []
        machines.clear()
        seed = rnd.getrandbits(40)
        for p in sys.argv[1:3]:
            try:
                g = start(p, specs, ram, empty, cpu, mir, old)
                res.append(state(g))
                answers.append(more(g, seed))
            except RuntimeError as e:
                res.append({"boards": "NO END: " + str(e)})
        for k in res[0]:
            total[k] += 1
            if res[0].get(k) != res[1].get(k):
                r = known(k, res[0].get(k), res[1].get(k), *machines, *(int(x.get("flags, map, next", (0, 0, "0"))[2], 16) for x in res))
                if r:
                    why[r] += 1
                else:
                    bad[k] += 1
                    if shown < 6:
                        shown += 1
                        if "NO END" in str(res[1]):
                            print("REPLAY", repr((specs, ram, empty, cpu)))
                        print("%s: %s ram %s empty %02x" % (k, " ".join("%02x/%02x@%s%s" % (s[0], s[2], s[8] if isinstance(s[8], tuple) else hex(s[8]), "r" if s[9] else "")
                                                                         for s in specs), [(hex(a), n >> 20) for a, n in ram], empty), mir)
                        print("   original", str(res[0].get(k))[:900])
                        print("   ours    ", str(res[1].get(k))[:900])
        if len(answers) == 2 and res[0]["boards"] == res[1]["boards"]:
            for (f, args, x), (f2, args2, y) in zip(*answers):
                total[f + "()"] += 1
                if f == "crash":
                    why["both crash: %s" % (args,)] += 1
                if x != y or args != args2:
                    r = fault(f, args, x, y)
                    if r:
                        why[r] += 1
                        if r[0] == "!":
                            break           # from here on the two are in different states
                        continue
                    bad[f + "()"] += 1
                    if shown < 6:
                        shown += 1
                        print("%s%s\n   original %s\n   ours     %s" % (f, args, str(x)[:700], str(y)[:700]))
                    break
    for k in total:
        print("%-22s %7d %s" % (k, total[k], "%d DIFFER" % bad[k] if bad[k] else "same"))
    if why:
        print("known faults of the original:", dict(why))
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
