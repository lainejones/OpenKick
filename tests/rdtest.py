#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""ramdrive.device beside 3.1's: python tests/rdtest.py run TAG ROM, results in out/rd/TAG.txt; rdtest.py diff TAG1 TAG2 [-v]. Six machines at once: the commands; the contents over
a reset; the same after RAD: was formatted and filled as a disk. MODEL="A500Plus 68000" as in boottest.py"""
import concurrent.futures, difflib, os, sys
sys.path.insert(0, os.path.dirname(__file__))
import boottest
DRV = "Device = ramdrive.device\nUnit = %d\nFlags = 0\nSurfaces = 2\nBlocksPerTrack = 11\nReserved = 2\nInterleave = 0\nBuffers = 5\nBufMemType = 1\nLowCyl = 0\nHighCyl = 9\nDosType = 0x444F5301\nStackSize = 4000\nPriority = 5\nGlobVec = -1\nActivate = 0\n"
HEAD = "Stack 20000\nIf NOT EXISTS Test:two\nMount >Test:m.txt Test:RAD\nMount >>Test:m.txt Test:RAE\nWhich >>Test:m.txt Mount\nEndIf\n"
RUNS = {"cmds": "Test:rdcmp >Test:a.txt cmds\nEcho >>Test:a.txt finished\n",
        "more": "Mount Test:R2\nMount Test:R3\nMount Test:R4\nMount Test:R5\nMount Test:R6\nTest:rdcmp >Test:a.txt more\nEcho >>Test:a.txt finished\n",
        "reset": "If EXISTS Test:two\nTest:rdcmp >Test:b.txt after\nTest:rdcmp >Test:c.txt kill0\nTest:rdcmp >Test:d.txt kill\nEcho >Test:a.txt finished\nElse\nTest:rdcmp >Test:0.txt reset\nEcho >Test:two x\nTest:rdcmp >Test:1.txt reboot\nEndIf\n",
        "foreign": "If EXISTS Test:two\nTest:rdcmp >Test:b.txt after\nEcho >Test:a.txt finished\nElse\nTest:rdcmp >Test:0.txt reset\nTest:rdcmp >Test:1.txt foreign\nEcho >Test:two x\nTest:rdcmp >Test:c.txt reboot\nEndIf\n",
        "two": "If EXISTS Test:two\nTest:rdcmp >Test:b.txt sums\nEcho >Test:a.txt finished\nElse\nFormat <Test:nl >NIL: DRIVE RAD: NAME Empty QUICK NOICONS\nFormat <Test:nl >NIL: DRIVE RAE: NAME Two QUICK NOICONS\nEcho >RAD:file x\nEcho >RAE:file x\nWait 1\nTest:rdcmp >Test:0.txt sums\nEcho >Test:two x\nTest:rdcmp >Test:1.txt reboot\nEndIf\n",
        "spy": "Format <Test:nl >NIL: DRIVE RAD: NAME Empty QUICK NOICONS\nFormat <Test:nl >NIL: DRIVE RAE: NAME Two QUICK NOICONS\nTest:rdcmp >Test:b.txt spy\nEcho >Test:a.txt finished\n",
        "remrad": "FailAt 30\nIf EXISTS Test:two\nTest:rdcmp >Test:b.txt sums\nCD RAD:\nDir >>Test:b.txt RAD:\nRemRAD >>Test:b.txt\nEcho >>Test:b.txt \"in use: $RC\"\nCD SYS:\nRemRAD >>Test:b.txt\nEcho >>Test:b.txt \"RemRAD: $RC\"\nRemRAD >>Test:b.txt RAE: FORCE\nEcho >>Test:b.txt \"RAE: $RC\"\nInfo >>Test:b.txt\nTest:rdcmp >Test:c.txt boot\nTest:rdcmp >Test:d.txt after\nEcho >Test:a.txt finished\nElse\nFormat <Test:nl >Test:0.txt DRIVE RAD: NAME Empty QUICK NOICONS\nFormat <Test:nl >Test:0.txt DRIVE RAE: NAME Two QUICK NOICONS\nEcho >RAD:file x\nEcho >RAE:file x\nWait 1\nEcho >Test:two x\nTest:rdcmp >Test:1.txt reboot\nEndIf\n",
        "disk": "If EXISTS Test:two\nTest:rdcmp >Test:b.txt boot\nType >>Test:b.txt RAD:file\nList >>Test:b.txt RAD: LFORMAT \"%N %L\"\nAssign >>Test:b.txt VOLUMES\nEcho >Test:a.txt finished\nElse\nFormat <Test:nl >Test:0.txt DRIVE RAD: NAME Empty QUICK NOICONS\nEcho >RAD:file \"still here\"\nCopy >NIL: C:List RAD:\nWait 1\nEcho >Test:two x\nTest:rdcmp >Test:1.txt reboot\nEndIf\n"}


def one(a):
    tag, rom, k = a
    how = {}
    if os.environ.get("MODEL"):
        model, cpu = os.environ["MODEL"].split()
        how = dict(cpu=cpu, fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % model), ('motherboard = "8M"', "")])
    os.makedirs("out/rd", exist_ok=True)
    for u, n in enumerate(("RAD", "RAE")):
        open("out/rd/" + n, "w", newline="\n").write(DRV % u)
    for u, (a, b) in {2: ("LowCyl = 0", "LowCyl = 2"), 3: ("Surfaces = 2", "Surfaces = 1"), 4: ("BufMemType = 1", "BufMemType = 3"), 5: ("HighCyl = 9", "HighCyl = 90000"), 6: ("Flags = 0", "Flags = 3")}.items():
        open("out/rd/R%d" % u, "w", newline="\n").write((DRV % u).replace(a, b))
    open("out/rd/nl", "w", newline="\n").write("\n")
    t = boottest.boot(rom, "rd-%s-%s" % (tag, k), HEAD + RUNS[k], ["out/rdcmp", "out/rd/RAD", "out/rd/RAE", "out/rd/nl"] + ["out/rd/R%d" % u for u in range(2, 7)], 400, done=("a.txt", "finished"), limit=int(os.environ.get("LIMIT", "45")), **how)
    r = "== run %s\n" % k
    for f in "m01abcd":
        p = "%s/%s.txt" % (t, f)
        r += "".join("  " + l + "\n" for l in open(p, encoding="latin-1").read().split("\n") if l) if os.path.exists(p) else ""
    return r


if __name__ == "__main__":
    if sys.argv[1] == "run":
        with concurrent.futures.ThreadPoolExecutor(6) as ex:
            r = "".join(ex.map(one, [(sys.argv[2], sys.argv[3], k) for k in (sys.argv[4:] or RUNS)]))
        open("out/rd/%s.txt" % sys.argv[2], "w", encoding="utf8", newline="\n").write(r)
        print("finished:", r.count("finished"), "of %d" % len(sys.argv[4:] or RUNS))
    else:
        a, b = (open("out/rd/%s.txt" % t, encoding="utf8").read().split("\n") for t in sys.argv[2:4])
        d = list(difflib.unified_diff(a, b, lineterm="", n=1))[2:]
        print("%d lines differ" % sum(l[0] in "+-" for l in d))
        if "-v" in sys.argv:
            print("\n".join(d))
