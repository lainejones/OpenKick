# SPDX-License-Identifier: MPL-2.0
"""keymapcmp.py ORIGINAL OURS [SECONDS] [SEED] [CPU] - the same calls to two keymap.library modules, results and memory
compared: the default keymap, then random keymaps. amitools' Python (WSL). Ends with 1 if anything differs.
KEYMAPS=DRAWER in the environment: the keymap files in it as well."""
import collections
import glob
import os
import random
import struct
import sys
import time

from keymaprig import DATA, Lib, hunk

limit = float(sys.argv[3]) if len(sys.argv) > 3 else 40
rng = random.Random(int(sys.argv[4]) if len(sys.argv) > 4 else 1)
cpu = sys.argv[5] if len(sys.argv) > 5 else "68000"
A, B = Lib(sys.argv[1], cpu), Lib(sys.argv[2], cpu)
IN, OUT, EVT = 0x50000, 0x51000, 0x52000
count, bad, shown = collections.Counter(), collections.Counter(), collections.Counter()
scratch = collections.defaultdict(set)


def both(what, lvo, regs, note="", dump=False):
    r = []
    for l in (A, B):
        l.mem.w_block(OUT, b"\xcc" * 80)
        try:
            x = l.call(lvo, regs)
        except Exception as e:
            print("%s: bad access in %s: %s" % (what, "the original" if l is A else "ours", note), flush=True)
            sys.exit(2)
        if lvo == 42 and x[0] & 0x8000:
            x[0] |= 0xFFFF0000
        # MapANSI leaves unfinished work in the buffer when it is too small: not compared
        r.append((x[0], b"" if lvo == 48 and x[0] == 0xFFFFFFFF else l.mem.r_block(OUT, 80)))
        if lvo == 48 and 0 <= x[0] < 40:        # nor what it leaves behind the result
            r[-1] = (x[0], r[-1][1][:2 * x[0]])
        for i in range(1, 15):
            want = regs.get(i, 0xDADA0000 + i)
            if x[i] != want and i != 14:
                scratch[(what, l is A)].add(("d%d" % i) if i < 8 else "a%d" % (i - 8))
    count[what] += 1
    if r[0] != r[1]:
        bad[what] += 1
        if shown[what] < 6:
            shown[what] += 1
            print("%s: %s\n   original %08x %s\n   ours     %08x %s" % (what, note, r[0][0], r[0][1][:12].hex(), r[1][0], r[1][1][:12].hex()))
            if dump and MAP and "dead" in what and "small" in what:
                for x in r:
                    for i in range(0, 2 * min(x[0], 40), 2):
                        print("      %s %02x %02x: %s" % ("original" if x is r[0] else "ours", x[1][i], x[1][i + 1], info(x[1][i] & 127)))
    return r[0]


def poke(a, d):
    A.mem.w_block(a, bytes(d))


def raw(what, code, q, prev, km, buf=30, cls=1, sub=0):
    poke(EVT, struct.pack(">IBBHH4BII", 0, cls, sub, code, q, *prev, 0, 0))
    return both(what, 42, {8: EVT, 9: OUT, 1: buf, 10: km}, "code %02x q %04x prev %s buf %d %s" % (code, q, bytes(prev).hex(), buf, info(code & 127) + (" / prev1 " + info(prev[0]) + " / prev2 " + info(prev[2]) if deadkey(code) else "") if km else ""))


def ansi(what, s, km, buf=30):
    poke(IN, bytes(s) + b"\xee" * 8)
    regs = {8: IN, 0: len(s), 9: OUT, 1: buf, 10: km}
    if "default" in what:
        return both(what, 48, regs, "%s buf %d" % (bytes(s), buf))
    # (double dead keys: one character a call, a dead key before it would change what the next pair means)
    # random maps: the original often names keys that give something else (double dead keys) or that do not exist (no dead
    # key for a character in a table). Different answers are typed; ours must be right, or none where the original is wrong
    ok, n, raws = [], [], []
    for l in (A, B):
        l.mem.w_block(OUT, b"\xcc" * 80)
        n.append(l.call(48, regs)[0])
        raws.append(bytes(l.mem.r_block(OUT, 2 * n[-1])) if n[-1] < 40 else b"")
        ok.append(typed(bytes(l.mem.r_block(OUT, 2 * n[-1])), km) == bytes(s) if 0 < n[-1] < 40 else None)
    count[what] += 1
    if n[0] == n[1] and raws[0] == raws[1]:
        return
    if any(x == 0xFFFFFFFF for x in n) and buf < 30:         # too long, but was it going to be right?
        for i, l in enumerate((A, B)):
            n[i] = l.call(48, dict(regs) | {1: 30})[0]
            raws[i] = bytes(l.mem.r_block(OUT, 2 * n[i])) if n[i] < 40 else b""
            ok[i] = typed(raws[i], km) == bytes(s) if 0 < n[i] < 40 else None
    if "2 dead" not in what and ok[0] and raws[0] != raws[1]:
        ok[1] = False                           # single dead keys: where the original is right, ours is the same
    kind = "%s / ours %s" % tuple({True: "right", False: "wrong", None: "no answer"}[x] for x in ok)
    if ok[1] is False and not ok[0] and any(c & 128 for c in raws[1][::2]):
        kind = "ours names a release after a dead key"      # what comes next depends on the dead key still remembered
        ok[1] = None
    pairs[kind] += 1
    if ok[1] is False or (ok[0] and not ok[1]):
        bad[what] += 1
        print(what, bytes(s), kind, bytes(B.mem.r_block(OUT, 24)).hex(), [hex(x) for x in n])
        for i in range(0, 2 * n[1], 2):
            print("      %02x %02x: %s" % (raws[1][i], raws[1][i + 1], info(raws[1][i] & 127)))
        print("      original", raws[0].hex(), [info(raws[0][i] & 127)[:40] for i in range(0, len(raws[0]), 2)])
        print("      gives", typed(raws[1], km))


def typed(keys, km):
    """what MapRawKey of the original makes of the keys MapANSI named"""
    quiet = next(c for c in MAP if MAP[c][0] & 0x60 != 0x20)          # a key that is not dead
    text, prev = b"", [quiet, 0, quiet, 0]
    for i in range(0, len(keys), 2):
        poke(EVT, struct.pack(">IBBHH4BII", 0, 1, 0, keys[i], keys[i + 1], *prev, 0, 0))
        n = A.call(42, {8: EVT, 9: OUT + 0x100, 1: 30, 10: km})[0]
        text += bytes(A.mem.r_block(OUT + 0x100, n & 31))
        if not keys[i] & 128:
            prev = [keys[i], keys[i + 1]] + prev[:2]
    return text


def info(code):
    return "type %02x %s" % MAP[code] if code in MAP else ""


def deadkey(code):
    return MAP[code & 127][0] & 0x60 == 0x20


MAP = {}
pairs = collections.Counter()
QUALS = [0, 1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80]


def rq():
    return sum(rng.choice(QUALS) for _ in range(rng.randrange(4))) & 0xFFFF


def newmap(alphabet, twodead):
    """a random keymap that keeps to the rules"""
    MAP.clear()
    pool = bytearray()
    tables = DATA + 0x800
    types, longs = bytearray(120), bytearray(480)
    nd = rng.randrange(1, 4 if twodead else 6)
    size = 4 * nd + nd + 1 if twodead else nd + 1
    c = lambda: rng.choice(alphabet)
    for code in range(0x78):
        t = rng.choice((0x80, 0, 1, 2, 3, 4, 5, 6, 7, 7, 7, 0x40, 0x41, 0x42, 0x47, 0x43, 0x44, 0x46, 0x20, 0x21, 0x22, 0x23, 0x27, 0x27, 0x24))
        # "up" doubles the combinations; a plain key has room for four
        if rng.random() < 0.1 and t != 0x80 and (t & 0x60 or bin(t).count("1") < 2):
            t |= 8
        n = 1 << bin(t & 15).count("1")
        types[code] = t
        a = tables + len(pool)
        if t & 0x40:
            head, text = [], bytearray()
            for i in range(n):
                s = [c() for _ in range(rng.choice((0, 1, 1, 2, 3, 4)))]
                head += [len(s), 2 * n + len(text)]
                text += bytes(s)
            pool += bytes(head) + text
        elif t & 0x20:
            head, body = [], bytearray()
            for i in range(n):
                k = rng.randrange(4)
                if k == 0:
                    head += [8, rng.randrange(1, nd + 1) + (rng.randrange(5) << 4 if twodead else 0)]
                elif k == 1:
                    head += [0, c()]
                else:
                    head += [1, 2 * n + len(body)]
                    body += bytes(c() for _ in range(size))
            if 2 * n + len(body) > (127 if rng.random() < 0.95 else 255):       # from 128 on the offset is negative
                head, body = [0, 65] * n, b""
            pool += bytes(head) + body
        else:
            longs[4 * code:4 * code + 4] = bytes(c() for _ in range(4))
        if t & 0x60:
            struct.pack_into(">I", longs, 4 * code, a)
            MAP[code] = (t, bytes(pool[a - tables:]).hex())
        else:
            MAP[code] = (t, longs[4 * code:4 * code + 4].hex())
        pool += b"\0" * (len(pool) & 1)
    T, M, C = DATA + 0x100, DATA + 0x200, DATA + 0x500
    caps = bytes(rng.randrange(256) for _ in range(15))
    poke(DATA, struct.pack(">8I", T, M, C, C, T + 64, M + 256, C + 8, C + 8))
    poke(T, types)
    poke(M, longs)
    poke(C, caps)
    poke(tables, pool)
    return DATA


t0 = time.time()
A0, B0 = A.call(36, {})[0], B.call(36, {})[0]
for code in range(0x78):                        # the default keymap
    for q in (0, 1, 4, 8, 9, 0x10, 0x11, 0x18, 0x19):
        raw("default raw", code, q, (0, 0, 0, 0), 0)
        for d in range(0x23, 0x28):
            raw("default dead", code, q, (d, 0x10, 0, 0), 0)
for c in range(256):
    ansi("default ansi", [c], 0)
for i in range(300):
    ansi("default text", [rng.choice(b"ab\x9bA~01 T\xe9\xff\x7f") for _ in range(rng.randrange(8))], 0, rng.randrange(12))
maps = 0
for path in sorted(glob.glob(os.environ.get("KEYMAPS", "") + "/*")) if "KEYMAPS" in os.environ else []:      # real keymap files
    if path.endswith(".info"):
        continue
    try:
        code, rel = hunk(path)
    except (AssertionError, SystemExit, struct.error):
        print("not a keymap of one hunk:", os.path.basename(path))
        continue
    code = bytearray(code)
    for r in rel:
        struct.pack_into(">I", code, r, struct.unpack_from(">I", code, r)[0] + DATA)
    poke(DATA, code)
    MAP.clear()
    km = DATA + 14                              # behind the node of struct KeyMapNode
    P = [A.mem.r32(km + 4 * i) for i in range(8)]
    dead = []
    for c in range(0x78):
        t = A.mem.r8(P[4 * (c > 63)] + (c & 63))
        e = P[4 * (c > 63) + 1] + 4 * (c & 63)
        MAP[c] = (t, "")
        if t & 0x60 == 0x20:
            dead += [(c, q) for q, i in ((0, 0), (1, 1), (0x10, 2)) if A.mem.r8(A.mem.r32(e) + 2 * i) & 8 and i < 1 << bin(t & 15).count("1")]
    name = os.path.basename(path)
    for c in range(0x78):
        for q in (0, 1, 4, 8, 9, 0x10, 0x11, 0x18, 0x19):
            raw("map raw", c, q, (0, 0, 0, 0), km)
            for d in dead:
                raw("map dead", c, q, (*d, 0, 0), km)
    for c in range(256):
        ansi("map ansi", [c], km)
    maps += 1
if maps:
    print("%d keymap files" % maps)
n = 0
while time.time() - t0 < limit:
    small = rng.random() < 0.5
    twodead = rng.random() < 0.4
    km = newmap(b"abcdA" if small else bytes(range(256)), twodead)
    k = "2 dead " if twodead else ""
    deads = [c for c in MAP if MAP[c][0] & 0x20] or [0]
    for i in range(120):
        code = rng.randrange(0x78) | (0x80 if rng.random() < 0.2 else 0)
        if rng.random() < 0.3:
            code = rng.choice(deads)
        p = [rng.choice(deads), rq() & 0xFF, rng.choice(deads), rq() & 0xFF]
        t = MAP[code & 127][0]
        kind = "nop" if t & 128 else "string" if t & 64 else k + "dead" if t & 32 else "plain"
        raw("raw %s%s%s" % (kind, " downup" if t & 8 else "", " up" if code & 128 else ""), code, rq(), p, km, rng.choice((30, 30, 30, 0, 1, 2, 3)),
            1 if rng.random() < 0.95 else rng.randrange(256), rng.randrange(2))
    for i in range(12 if small else 30):
        ansi("ansi " + k + ("small" if small else "full"), [rng.choice(b"abcdA" if small else bytes(range(256))) for _ in range(1 if twodead else rng.randrange(1, 6))], km, rng.choice((30, 30, 2, 5)))
    n += 1
for l in (A, B):
    l.call(30, {8: 0x12345678})
both("set/ask default", 36, {})
print("%d random keymaps, %.0f s" % (n, time.time() - t0))
for w in sorted(count):
    print("%-28s %7d calls  %s" % (w, count[w], "same" if not bad[w] else "%d DIFFER" % bad[w]))
print("different answers, original:", dict(pairs))
for l in (True, False):
    print("registers changed by", "original:" if l else "ours:", {k[0]: sorted(v) for k, v in scratch.items() if k[1] == l and v and k[0].startswith("default")})
sys.exit(1 if bad else 0)
