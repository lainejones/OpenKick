#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""halfcheck.py FILE.s ... - looks for a second fault of amiga-gcc 6.5 in its assembler output (-S): a 16 or 8 bit value is loaded into the lower part of a data
register (move.w a0,d0), whose upper half still holds something else, such as what the caller left there, and then all 32 bits are used as an index or in a sum:

    move.w a0,d0 / addq.l #2,d0 / lsl.l #2,d0 / move.l (0,a2,d0.l),d7        (graphics, BltBitMap: planes[i] with a WORD i)

or is shifted to the right with all 32 bits (or divided), which brings what was in the upper half down into the value:

    move.w (68,a4),d0 / asr.l d1,d0 / cmp.w (10,a2),d0                       (intuition, the screen under the pointer: WORD v, by; v >> by)

Follows the jumps. For each register: GOOD (upper half made by ext.l, moveq, mulu ...), LONG (a 32 bit value, or unknown), MIXED (a short value loaded over a LONG).
Prints where a MIXED one is used whole; exit code 1 if there are any. A person has to read them. Help: use int or LONG for what counts and indexes."""
import re
import sys

GOOD, LONG, MIXED = 0, 1, 2
SPLIT = re.compile(r",(?![^(]*\))")


def value(st, a):
    if re.fullmatch(r"[da]\d", a):
        return st[a]
    return GOOD if a[0] == "#" else LONG


def step(st, op, args, hit):
    """st after the instruction; hit(reg) for a MIXED one used whole"""
    a = SPLIT.split(args) if args else []
    for r in re.findall(r"(d\d)\.l", args):
        if st[r] == MIXED:
            hit(r)
    dst = a[-1] if a else ""
    base, _, size = op.partition(".")
    if op in ("jsr", "bsr", "jbsr"):
        for r in ("d0", "d1", "a0", "a1"):
            st[r] = LONG
        return
    if base in ("add", "sub", "cmp", "cmpa", "adda", "suba") and size == "l":
        for r in a:
            if r in st and st[r] == MIXED and not (base == "sub" and a[0] == a[1]):
                hit(r)
                st[r] = LONG
    if (base in ("asr", "lsr", "ror") and size == "l" or base in ("divu", "divs", "divul", "divsl")) and dst in st and st[dst] == MIXED:
        hit(dst)
        st[dst] = LONG
    if base in ("cmp", "cmpa", "tst", "btst", "cmpi", "movem", "pea", "link", "unlk") or dst not in st:
        return
    if op == "moveq" or base in ("ext", "extb", "swap", "mulu", "muls", "clr") and (base != "clr" or size == "l") and size != "w" or base in ("mulu", "muls") or op in ("exg", "swap"):
        st[dst] = GOOD
    elif base in ("sub", "eor") and size == "l" and a[0] == a[-1]:
        st[dst] = GOOD
    elif base in ("move", "movea") and size == "l":
        st[dst] = value(st, a[0])
    elif base == "lea":
        st[dst] = LONG
    elif base in ("move", "movea") and dst[0] == "a":
        st[dst] = GOOD                              # the sign fills it
    elif base == "move" and size in ("w", "b"):
        if st[dst] == LONG:
            st[dst] = MIXED
    elif base == "and" and size == "l" and re.fullmatch(r"#(0x[\da-fA-F]+|\d+)", a[0]) and int(a[0][1:], 0) < 65536:
        st[dst] = GOOD
    elif base == "and" and size == "l" and a[0][0] == "d" and st[a[0]] == GOOD:
        st[dst] = GOOD                              # the mask is a small constant in a register
    elif size == "l" and base in ("add", "sub", "addq", "subq", "or", "eor", "and", "not", "neg", "adda", "suba") and len(a) == 2 and a[0] in st:
        st[dst] = max(st[dst], LONG)


def check(name, fn, code):
    """code: (line number, label or None, op, args)"""
    at = {c[1]: i for i, c in enumerate(code) if c[1]}
    regs = ["%s%d" % (t, n) for t in "da" for n in range(8)]
    states = [None] * (len(code) + 1)
    work = [(0, dict.fromkeys(regs, LONG))]
    hits = {}
    while work:
        i, new = work.pop()
        while i < len(code):
            old = states[i]
            if old is not None:
                j = {r: max(old[r], new[r]) for r in regs}
                if j == old:
                    break
                new = j
            states[i] = dict(new)
            n, _, op, args = code[i]
            new = dict(new)
            if op:
                step(new, op, args, lambda r: hits.setdefault(n, (r, op, args)))
                if op in ("rts", "rte") or op == "jmp" or op in ("jra", "bra") and args not in at:
                    break
                if re.match(r"(j|b|db)[a-z]{2,3}(\.[bwsl])?$", op) and op[:3] not in ("jsr", "bsr") and not op.startswith(("bts", "bse", "bcl", "bch")) and op != "jmp":
                    t = args.split(",")[-1]
                    if t in at:
                        work.append((at[t], dict(new)))
                    if op.split(".")[0] in ("jra", "bra"):
                        break
            i += 1
    for n in sorted(hits):
        r, op, args = hits[n]
        print("%s:%d %s: %s in %s %s" % (name, n, fn, r, op, args))
    return len(hits)


bad = 0
for f in sys.argv[1:]:
    code, fn = [], "?"
    for n, l in enumerate(open(f, encoding="latin1"), 1):
        l = l.split("|")[0].rstrip()
        m = re.match(r"([\w.$]+):", l)
        if m:
            if m.group(1)[0] == "_":
                bad += check(f, fn, code) if code else 0
                code, fn = [], m.group(1)
            code.append((n, m.group(1), None, ""))
            continue
        m = re.match(r"\s+([a-z]+[.\w]*)\s*(.*)$", l)
        if m:
            code.append((n, None, m.group(1), m.group(2).strip()))
    bad += check(f, fn, code) if code else 0
sys.exit(1 if bad else 0)
