#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""regtest.py ROM [REFERENCE] - out/regcmp in Copperline: what exec, dos, graphics and intuition calls leave in d1, a0, a1 and the flags, 3.1 and the ROM.
Told is only what 3.1 leaves intact and ours does not: something a program can count on. ALL=1: every difference."""
import concurrent.futures as cf, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
from fstest import plain
def run(j):
    n, rom, part = j; t = b.boot(rom, "reg-%s-%s" % (n, part), "Stack 20000\nTest:regcmp %s >Test:a.txt\nEcho >Test:done x\n" % part, [os.path.join(b.OUT, "regcmp")], 60, prepare=plain, done=("done", "x")); p = os.path.join(t, "a.txt")
    s = open(p, encoding="latin1").read() if os.path.exists(p) else ""; open(os.path.join(b.OUT, "reg-%s-%s.txt" % (n, part)), "w", encoding="latin1", newline="\n").write(s); return s.splitlines()
ref = sys.argv[2] if len(sys.argv) > 2 else os.path.join(b.OUT, "..", "roms", "A4000.40.68.rom"); parts = "edgi"; bad = 0
KNOWN = ("Wait ", "FPutC ", "UnLock 0", "ReadPixel out")          # docs/exec.md; the last one reads beside the bitmap
VOID = set("FreeMem FreeVec AddIntServer RemIntServer Cause Permit Signal SendIO InitSemaphore FreePooled DeletePool CacheClearU UnLock Delay InitRastPort RectFill BltClear SetFont CloseFont FreeSprite SetWindowTitles MoveWindow WindowToBack WindowToFront ClearPointer ShowTitle UnlockIBase UnlockPubScreen DisplayBeep FreeRemember".split())    # no result: neither d0 nor the flags mean anything
with cf.ThreadPoolExecutor(4) as x: r = list(x.map(run, [(n, rom, p) for p in parts for n, rom in (("ref", ref), ("our", sys.argv[1]))]))
for k, p in enumerate(parts):
    A, O = r[2 * k], r[2 * k + 1]; print("%s: %d and %d lines%s" % (p, len(A), len(O), "" if A[-1:] == O[-1:] == ["end"] and len(A) == len(O) else ", NOT FINISHED")); bad += A[-1:] != ["end"] or O[-1:] != ["end"]
    for a, o in zip(A, O):
        if a == o: continue
        x, y = [dict(zip(l[22:].split()[::2], l[22:].split()[1::2])) for l in (a, o)]; w = [q for q in ("d1", "a0", "a1") + (() if a.split()[0] in VOID else ("Z", "N")) if x.get(q) in ("right", "kept") and y.get(q) != x.get(q)]
        if a[:22] != o[:22] or x.get("d0") != y.get("d0") and a.split()[0] not in VOID or "LOST" in o and "LOST" not in a: w.append("RESULT")
        if w or os.environ.get("ALL"): k2 = a.startswith(KNOWN); bad += bool(w) and not k2; print("%s %s %-14s 3.1 %s\n%38sours %s" % ("k" if k2 else " ", a[:22], ",".join(w), a[22:], "", o[22:]))
print("%d calls leave less than 3.1, k = known ones not counted" % bad); sys.exit(bad != 0)
