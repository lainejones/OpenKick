#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""fstest.py make | ref | [ours] [TYPE...] [:GROUP...] - tests/fscmp.c in Copperline: a disk in memory, 3.1's file system from the ROM against out/ffs.mod, the same packets.
make: 3.1 formats and fills one disk of each type (0 to 5) -> out/fs/DOSn.adf. ref: 3.1 twice, does it agree with itself? Default: 3.1 against ours, all types and groups.
NEW=1: types 0 to 5 against 3.2's file system, too. SHOW=n lines, LIMIT=seconds."""
import concurrent.futures as cf
import difflib
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
import fscheck

ROM = os.path.join(b.OUT, "..", "roms", "A4000.40.68.rom")
OUT = os.path.join(b.OUT, "fs")
WRITE = "files grow longw dirs attrs links full label modes repair swap rndw rndl watched notify notdisk notkind records lost".split()
EXPECT = "notify notdisk notkind records lost".split()      # 3.1 and 3.2.3 have faults here: compared with tests/fsnotify/, looked through line by line; only the disk with 3.1
REF32 = os.environ.get("REF32", os.path.join(b.OUT, "..", "roms", "FastFileSystem47"))        # 3.2's, for DOS\\6 and DOS\\7
GROUPS = "info walk locate read exall locks odd states held".split() + ["rnd 1", "rnd 2"]


KNOWN = [("state 80 ", "state 82 "), ("ReadLink: 11 err 233", "ReadLink: 12 err 233"), ("very long: yes", "very long: no")]


def known(t):
    """what differs on purpose (docs/filesystem.md): reading only, a link's length one short in 3.1, a name of 255 characters; a file of a disk that is gone cannot be closed in 3.1"""
    for old, new in KNOWN:
        t = t.replace(old, new)
    t = re.sub(r'close: 0 218\n(@.*\n(?:   volume "Another".*\n)?)   volume "TestDisk" task 0 locks 1\n', r"close: 1 0\n\1", t)
    return re.sub(r'(very long: no\n) "TestDisk".*\n', r"\1", t)


def ordered(t):
    """after writing the blocks lie elsewhere, and a drawer is listed by block numbers: the lines of the walk in the order of the alphabet"""
    t = t.replace('open 1006 "soft1": 0 err 203', 'open 1006 "soft1": 0 err 233')      # so that a file can be saved through a link: docs/filesystem.md
    t = re.sub(r"(rename .*: -1 err) \d+", r"\1 0", t)            # it worked: while somebody watches 3.1 leaves the last error there
    t = re.sub(r"\n   ", "\x01", t)
    t = re.sub(r"(?m)(^(?:examine|next|end:|unlock:|parent:).*\n)+", lambda m: "\n".join(sorted(m.group(0).split("\n")[:-1])) + "\n", t).replace("\x01", "\n   ")
    a, w, z = t.partition("== info\n")
    h, s, q = a.partition("== walk\n")           # drawers in another order, too
    a = h + s + "\n".join(sorted(re.sub(r"\n   ", "\x01", q).split("\n"))).replace("\x01", "\n   ") + "\n"
    return re.sub(r"(used) \d+|(date) 17\d\d\d \d+ \d+", r"\1\2 -", a) + w + re.sub(r"(date) 17\d\d\d \d+ \d+", r"\1 -", z)


def plain(sysdir):
    open(os.path.join(sysdir, "S", "Startup-Sequence"), "w", newline="\n").write("C:SetPatch QUIET\nMakeDir RAM:T RAM:ENV\nAssign T: RAM:T\nAssign ENV: RAM:ENV\nExecute Test:autorun\n")


def one(side, img, groups, tag=""):
    name = "fs-%s-%s-%s" % (side, os.path.basename(img), tag or groups[0])
    new = side == "ref" and (os.path.basename(img)[:4] in ("DOS6", "DOS7") or bool(os.environ.get("NEW")))
    files = [os.path.join(b.OUT, "fscmp")] + ([REF32] if new else []) + ([os.path.join(b.OUT, "ffs.mod")] if side == "ours" else []) + ([img] if os.path.exists(img) else [])
    src = "Test:" + os.path.basename(img) if os.path.exists(img) else img
    run = "Stack 30000\nFailAt 30\nTest:fscmp >Test:out.txt %s %s %s\n" % ("Test:ffs.mod" if side == "ours" else "Test:" + os.path.basename(REF32) if new else "rom", src, " ".join(groups))
    t = b.boot(ROM, name, run, files, 900, prepare=plain, done=("out.txt", "\nended"), limit=int(os.environ.get("LIMIT", "50")))
    p = os.path.join(t, "out.txt")
    return t, open(p, encoding="latin1").read() if os.path.exists(p) else "(nothing)\n"


def main():
    a = sys.argv[1:]
    os.makedirs(OUT, exist_ok=True)
    mode = a.pop(0) if a[:1] and a[0] in ("make", "ref", "ours") else "ours"
    types = [x for x in a if x[0] != ":"] or list("012345")
    groups = [x[1:].replace("_", " ") for x in a if x[0] == ":"] or GROUPS
    if groups == ["write"]:
        groups = WRITE[:9] + ["repair 0", "repair 1", "repair 2"] + ["rndw 1", "rndw 2", "rndw 3", "watched 1", "watched 2"] + EXPECT
    with cf.ThreadPoolExecutor(8) as ex:
        if mode == "make":
            for n, (t, x) in zip(types, ex.map(lambda n: one("ref", "DOS" + n, ["make", "longs"] if n in "67" else ["make"]), types)):
                f = os.path.join(t, "DOS%s.adf" % n)
                print("DOS%s: %s" % (n, x.strip().replace("\n", " | ")[:600]))
                if os.path.exists(f):
                    open(os.path.join(OUT, "DOS%s.adf" % n), "wb").write(open(f, "rb").read())
            return 0
        nm = lambda g: g.replace(" ", "")
        jobs = [(n, g) for n in types for g in groups]
        img = lambda n: os.path.join(OUT, "DOS%s.adf" % n)
        refname = lambda j: os.path.join(OUT, "ref%s-%s-%s.txt" % ("47" if os.environ.get("NEW") else "", j[0], j[1].replace(" ", "")))

        def ref(j):                     # 3.1 is asked again only when the program or the disk is another one
            f = refname(j)
            if mode != "ref" and os.path.exists(f) and os.path.getmtime(f) > max(os.path.getmtime(p) for p in (img(j[0]), os.path.join(b.OUT, "fscmp"))):
                return "", open(f, encoding="latin1").read()
            r = one("ref", img(j[0]), W(j[1]), nm(j[1]))
            if "\nended" in r[1]:
                open(f, "w", encoding="latin1").write(r[1])
            return r
        W = lambda g: ["w"] + g.split() + ["walk", "info", "save"] if g.split()[0] in WRITE else [g]
        y = {j: ex.submit(one, "ref" if mode == "ref" else "ours", img(j[0]), W(j[1]), nm(j[1]) + ("-2" if mode == "ref" else "")) for j in jobs}
        x = {j: ex.submit(ref, j) if j[1] != "lost" else ex.submit(lambda: ("", "")) for j in jobs}
        bad = 0
        for j in jobs:
            p, q = x[j].result()[1], y[j].result()[1]
            if j[1] == "repair 2":      # what is in use on a disk that cannot be repaired
                p, q = (re.sub(r" used -?\d+", " used -", z) for z in (p, q))
            if j[1] in EXPECT:
                e = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fsnotify", j[1] + ".txt")
                if os.environ.get("LEARN"):
                    open(e, "w", newline="\n").write(q.split("== walk")[0])
                p = (open(e).read() if os.path.exists(e) else "") + "== walk" + (q if j[1] == "lost" else p).partition("== walk")[2]       # 3.1 does not come back from "lost"
            o = ordered if j[1].split()[0] in WRITE else (lambda x: x)
            d = [l for l in difflib.unified_diff(o(known(p)).split("\n"), o(known(q)).split("\n"), lineterm="", n=0) if l[:1] in "+-" and l[:3] not in ("+++", "---")]
            old = os.path.join(b.OUT, "boot", "fs-ref-DOS%s.adf-%s" % (j[0], nm(j[1])), "test", "after.adf")
            if d and all(" used " in l for l in d) and os.path.exists(old) and any("free in the bitmap" in x for x in fscheck.check(open(old, "rb").read())[0]):
                d = []          # 3.1 has given blocks away that are in use
            # a block more or less for the directory cache; blocks that 3.1 has lost count of
            u = [[int(n) for n in re.findall(r" used (\d+)", l)] for l in d if " used " in l]
            if len(u) == len(d) and max(sum(u, [])) - min(sum(u, [])) <= 2 if d else False:
                print("   used: %s" % sorted(set(sum(u, []))))
                d = []
            whole = "\nended" in p and "\nended" in q
            bad += bool(d) or not whole
            print("DOS%s %-8s %5d lines  %s%s" % (j[0], j[1], p.count("\n"), "%d DIFFERENT" % len(d) if d else "the same", "" if whole else "  NOT FINISHED"), flush=True)
            if j[1].split()[0] in WRITE:
                for side, r in (("3.1", x[j].result()[0]), ("ours", y[j].result()[0])):
                    f = os.path.join(r, "after.adf") if r else ""
                    if f and os.path.exists(f):
                        faults = fscheck.check(open(f, "rb").read())[0]
                        bad += bool(faults) and side == "ours"
                        for l in faults[:6]:
                            print("   DISK of %s: %s" % (side, l[:200]))
                    elif r:
                        print("   no disk from " + side)
            for l in d[:int(os.environ.get("SHOW", "8"))]:
                print("   " + l[:220])
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
