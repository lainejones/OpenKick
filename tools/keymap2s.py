# SPDX-License-Identifier: MPL-2.0
"""keymap2s.py MODULE OUT.S - writes the default keymap of a keymap.library as assembler source: every key's type and
characters, read through the public structure (libraries/keymap.h). amitools' Python (WSL)."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests"))
from keymaprig import Lib

lib = Lib(sys.argv[1])
m = lib.mem
km = lib.call(36, {})[0]
P = [m.r32(km + 4 * i) for i in range(8)]
lib.ndead = 1                                   # characters in a table for dead keys: the plain one and one per dead key
for i in range(0x40):
    if m.r8(P[0] + i) & 0x20:
        a = m.r32(P[1] + 4 * i)
        for k in range(1 << bin(m.r8(P[0] + i) & 15).count("1")):
            if m.r8(a + 2 * k) & 8:
                assert m.r8(a + 2 * k + 1) < 16, "double dead keys: not written yet"
                lib.ndead = max(lib.ndead, 1 + m.r8(a + 2 * k + 1))
out = ["| The US keymap (\"usa\"), in the format of libraries/keymap.h. Made by tools/keymap2s.py: change that, not this.", "\t.text", "\t.even"]
tables, longs, types = [], {}, {}
ch = lambda b: "'%c" % b if 33 <= b < 127 and b not in (39, 34, 92) else "0x%02x" % b
by = lambda bs: "\t.byte\t" + ", ".join(ch(b) for b in bs)
for code in range(0x78):
    hi = code >= 0x40
    i, t = code & 0x3F, P[4 if hi else 0]
    typ, e = m.r8(t + i), P[5 if hi else 1] + 4 * i
    types[code] = typ
    n = 1 << bin(typ & 15).count("1")
    if typ & 0x80:
        longs[code] = "\t.long\t0"
    elif typ & 0x40:
        a = m.r32(e)
        ent = [(m.r8(a + 2 * k), m.r8(a + 2 * k + 1)) for k in range(n)]
        text, head = b"", []
        for ln, off in ent:
            s = bytes(m.r8(a + off + k) for k in range(ln))
            at = text.find(s)
            if at < 0:
                at, text = len(text), text + s
            head += [ln, 2 * n + at]
        tables += ["k%02x:\t.byte\t%s" % (code, ", ".join(map(str, head))), by(text)]
        longs[code] = "\t.long\tk%02x" % code
    elif typ & 0x20:
        a = m.r32(e)
        ent = [(m.r8(a + 2 * k), m.r8(a + 2 * k + 1)) for k in range(n)]
        head, body = [], []
        for f, v in ent:
            if f & 1:
                body.append(bytes(m.r8(a + v + k) for k in range(lib.ndead)))
                v = 2 * n + lib.ndead * (len(body) - 1)
            head += [f, v]
        tables += ["k%02x:\t.byte\t%s" % (code, ", ".join(map(str, head)))] + [by(b) for b in body]
        longs[code] = "\t.long\tk%02x" % code
    else:
        longs[code] = by(m.r_block(e, 4))
out += ["\t.globl\t_k_usamap", "_k_usamap:", "\t.long\tlotypes, lomap, locaps, lorep, hitypes, himap, hicaps, hirep"]
for name, a, b in (("lo", 0, 0x40), ("hi", 0x40, 0x78)):
    out.append(name + "map:")
    out += ["%s\t\t| %02x" % (longs[c], c) for c in range(a, b)]
for name, a, b, k in (("lo", 0, 0x40, 0), ("hi", 0x40, 0x78, 4)):
    out.append(name + "types:")
    out += ["\t.byte\t" + ", ".join("0x%02x" % types[c] for c in range(r, min(r + 16, b))) for r in range(a, b, 16)]
    for w, p in (("caps", P[k + 2]), ("rep", P[k + 3])):
        out.append("%s%s:\t.byte\t%s" % (name, w, ", ".join("0x%02x" % x for x in m.r_block(p, (b - a) // 8))))
out += tables + ["\t.even"]
open(sys.argv[2], "w", newline="\n").write("\n".join(out) + "\n")
