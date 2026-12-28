#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""ctest.py [GROUP...] - do our C: commands answer like 3.1's? (Copperline, all groups at once)
ctest.py show ref|ours GROUP[:CASE]...      the answers of one side

tests/ccmd/cases/GROUP.txt, the format of tests/shell/cases (see shelltest.py). Both sides run on the same ROM and disk; for ours out/c/* lies in
Test:, which the path has in front of C: (the last lines of the output show which command it was). A case asks 3.1's command where it writes C:NAME. Intended differences: tests/ccmd/intended.txt.
ROM=: another ROM than 3.1's. REF=old: 3.1's answers of the last run are good enough. MODEL="A1200 68EC020" / "A500Plus 68000"."""
import concurrent.futures as cf
import difflib
import glob
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
import shelltest as s

HERE = os.path.dirname(os.path.abspath(__file__))
CASES = os.path.join(HERE, "ccmd", "cases")
ROM = os.environ.get("ROM", os.path.join(os.path.dirname(HERE), "roms", "A4000.40.68.rom"))
AUTORUN = """Path Test: C: SYS:Utilities SYS:System RESET
Resident >NIL: Assign REMOVE
Resident >NIL: Execute REMOVE
Stack 8000
Test:shellcmp Test:cases Test:out.txt Test:notes.txt
Echo "*nend of" "the test" >>Test:out.txt
"""


def run(side, group):
    name, how = "c-%s-%s" % (side, group), {}
    if os.environ.get("MODEL"):
        model, cpu = os.environ["MODEL"].split()
        how = dict(cpu=cpu, fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % model), ('motherboard = "8M"\n', "")])
        name += "-" + cpu
    p = os.path.join(b.OUT, "boot", name, "test", "out.txt")
    if side == "ref" and os.environ.get("REF") == "old" and os.path.exists(p):
        return open(p, encoding="latin1").read()
    extra = os.path.join(b.OUT, "ccases", group)
    os.makedirs(extra, exist_ok=True)
    with open(os.path.join(extra, "cases"), "w", newline="\n", encoding="latin1") as f:
        f.write(open(os.path.join(CASES, group + ".txt"), encoding="latin1", newline="").read().replace("\r", ""))
    how.setdefault("machine", [])
    if group.startswith("floppy"):                          # a floppy of its own, 880 KB FFS
        adf = os.path.join(b.OUT, "ccases", name + ".adf").replace("\\", "/")
        shutil.copy(os.path.join(b.OUT, "ctest.adf"), adf)
        how["machine"] = how["machine"] + [("[memory]", '[floppy]\ndrives = 2\n\n[floppy.df1]\npath = "%s"\nwrite_protected = false\n\n[memory]' % adf)]
    ours = sorted(glob.glob(os.path.join(b.OUT, "c", "*"))) if side == "ours" else []
    b.boot(ROM, name, AUTORUN, [os.path.join(b.OUT, "shellcmp"), os.path.join(b.OUT, "fakevol"), os.path.join(extra, "cases")] + ours, 900,
           done=("out.txt", s.DONE), limit=int(os.environ.get("LIMIT", "60")), **how)
    return open(p, encoding="latin1").read() if os.path.exists(p) else "(no output)\n"


def lines(text):
    """without what is never the same twice: free memory"""
    return s.split(re.sub(r"(?<=[ \n])\d{5,}(?=[ \n])", lambda m: "#" * len(m.group()), text))


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "show":
        want = [(w.split(":") + [""])[:2] for w in sys.argv[3:]]
        with cf.ThreadPoolExecutor(12) as ex:
            names = sorted({g for g, c in want})
            got = dict(zip(names, ex.map(lambda g: run(sys.argv[2], g), names)))
        for g, c in want:
            for k, v in s.split(got[g]).items():
                if c in ("", k):
                    print("==== %s\n%s" % (k, "\n".join(v)))
        return 0
    want = sys.argv[1:] or sorted(f[:-4] for f in os.listdir(CASES) if f.endswith(".txt"))
    intended = {}
    for line in open(os.path.join(HERE, "ccmd", "intended.txt"), encoding="utf-8"):
        m = re.match(r"(\w+): (.*?) = (.*)", line)
        if m:
            intended[m.group(1), m.group(2)] = m.group(3)
    root = os.path.dirname(HERE)
    late = [n for n in (os.path.basename(p)[:-2] for p in glob.glob(os.path.join(root, "src", "c", "*.c")))
            if not os.path.exists(os.path.join(root, "out", "c", n)) or os.path.getmtime(os.path.join(root, "out", "c", n)) < os.path.getmtime(os.path.join(root, "src", "c", n + ".c"))]
    if late:
        sys.exit("not built, 3.1's would run instead: " + " ".join(late))
    with cf.ThreadPoolExecutor(12) as ex:
        got = {(k, g): ex.submit(run, k, g) for k in ("ref", "ours") for g in want}
    bad = known = n = 0
    if "leak" in want:                             # what three rounds of all commands cost
        for k in ("ref", "ours"):
            got[k, "leak"].result()
            d = os.path.join(b.OUT, "boot", "c-%s-leak%s" % (k, "-" + os.environ["MODEL"].split()[1] if os.environ.get("MODEL") else ""), "test")
            try:
                x, y = (int(open(os.path.join(d, f)).read()) for f in ("l1", "l2"))
                print("memory gone after three rounds, %s: %d bytes" % (k, x - y))
                bad += k == "ours" and x - y > 0
            except (OSError, ValueError) as e:
                print("memory not measured, %s: %s" % (k, e))
                bad += 1
    for g in want:
        x, y = (lines(got[k, g].result()) for k in ("ref", "ours"))
        for k, z in (("3.1's", x), ("ours", y)):
            if not any(s.DONE in line for v in z.values() for line in v):
                print("#### %s: %s did not get to the end" % (g, k))
                bad += 1
        for c in x:
            if c == "(before the first)":
                continue
            n += 1
            a, z = x[c], y.get(c, ["(missing)"])
            if a == z:
                continue
            if (g, c) in intended:
                known += 1
                if not os.environ.get("ALL"):
                    continue
            else:
                bad += 1
            print("#### %s: %s%s" % (g, c, "  (intended: %s)" % intended[g, c] if (g, c) in intended else ""))
            for line in list(difflib.unified_diff(a, z, "3.1", "ours", lineterm="", n=2))[2:int(os.environ.get("LINES", "50"))]:
                print("  " + line)
    print("%d cases, %d different, %d different as intended" % (n, bad, known))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
