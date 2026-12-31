#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""shelltest.py REFERENCE.rom OURS.rom [GROUP...] - what does the Shell of two ROMs answer to the same lines? (Copperline, about 15 s)
shelltest.py show ROM GROUP            the answers of one ROM

tests/shell/cases/GROUP.txt, each group in a machine of its own, all at the same time; tests/shell/shellcmp.c plays the console. MODEL="A1200 68EC020" or
"A500Plus 68000" (the A2000's ROM): another machine. Differences that are intended are listed in tests/shell/intended.txt as 'GROUP: case name = reason'.
Groups extra*: what 3.1 does not have; ours is compared with tests/shell/GROUP.expect (NEW=1 writes that file: read it before you believe it).
GERMAN=DRAWER: a system with Locale/Catalogs/deutsch and Locale/Languages/deutsch.language; the Shells speak German then (IPrefs from the test disk).
DOS=1: puts out/dospatch into the second one. REF=old: the reference's answers of the last run are good enough.

Lines of a group: @case NAME, then @file NAME (the lines after it go into the file), @type NAME (shows a file), and one of these, with the lines
after it as what is typed: @con ARGS (NewShell on the test console), @exec STRING (dos Execute() with the console as input), @execstr STRING
(without input), @sys STRING (System()), @boot STRING (System() with the BootShell), @asys STRING (asynchronous). ^C ^D ^E ^F alone on
a line is that signal, ^\\ an end of file.
In the results, what is read by the Shell or a command is «so»."""
import concurrent.futures as cf
import difflib
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

HERE = os.path.dirname(os.path.abspath(__file__))
CASES = os.path.join(HERE, "shell", "cases")
sys.stdout.reconfigure(encoding="utf-8", errors="replace")
AUTORUN = """Path Test: ADD
Stack 20000
Test:shellcmp Test:cases Test:out.txt Test:notes.txt
Echo "*nend of" "the test" >>Test:out.txt
"""


def german(sys_):
    """the language files of a system that is there anyway, and locale.prefs for them"""
    g = os.environ["GERMAN"]
    if not os.path.exists(os.path.join(b.OUT, "de", "deutsch.prefs")):
        import deutsch
        deutsch.prefs()
    for d in ("Locale/Catalogs/deutsch/Sys", "Locale/Languages"):
        shutil.copytree(os.path.join(g, d), os.path.join(sys_, d), dirs_exist_ok=True)
    os.makedirs(os.path.join(sys_, "Prefs/Env-Archive/Sys"), exist_ok=True)
    shutil.copy(os.path.join(b.OUT, "de", "deutsch.prefs"), os.path.join(sys_, "Prefs/Env-Archive/Sys/locale.prefs"))


def run(rom, group):
    name = "sh-%s-%s" % (os.path.splitext(os.path.basename(rom))[0], group)
    how = {}
    if os.environ.get("MODEL"):
        model, cpu = os.environ["MODEL"].split()
        how = dict(cpu=cpu, fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % model), ('motherboard = "8M"\n', "")])
        name += "-" + cpu
    if os.environ.get("REF") == "old" and rom == sys.argv[1]:
        p = os.path.join(b.OUT, "boot", name, "test", "out.txt")
        if os.path.exists(p):
            return open(p, encoding="latin1").read(), ""
    lane = os.path.join(b.OUT, "shcases")
    os.makedirs(lane, exist_ok=True)
    extra = os.path.join(lane, group)
    os.makedirs(extra, exist_ok=True)
    with open(os.path.join(extra, "cases"), "w", newline="\n", encoding="latin1") as f:
        f.write(open(os.path.join(CASES, group + ".txt"), encoding="latin1", newline="").read().replace("\r", ""))
    auto, dos = AUTORUN, []
    if os.environ.get("DOS") and rom == sys.argv[2]:        # our dos.library's calls in that ROM's dos.library
        auto, dos = "Test:dospatch >Test:patch.txt %s\n" % os.environ.get("PATCH", "") + AUTORUN, [os.path.join(b.OUT, "dospatch")]
    if os.environ.get("GERMAN"):
        auto, how["prepare"] = "Run >NIL: C:IPrefs\nWait 3\n" + auto, german
    t = b.boot(rom, name, auto, dos + [os.path.join(b.OUT, "shellcmp"), os.path.join(b.OUT, "shprobe"), os.path.join(extra, "cases")], 900,
               done=("out.txt", DONE), limit=int(os.environ.get("LIMIT", "45")), **how)

    def get(n):
        p = os.path.join(t, n)
        return open(p, encoding="latin1").read() if os.path.exists(p) else ""
    return get("out.txt") or "(no output)\n", get("notes.txt")


DONE = "end of the test"


def split(text):
    """-> {case: lines}"""
    out, name = {}, "(before the first)"
    for line in text.split("\n"):
        if line.startswith("==== "):
            name = line[5:]
        else:
            out.setdefault(name, []).append(line)
    return out


def pieces(lines):
    """what was written, without the order: two processes that write to one window at the same time mix as they like. Only for cases that start one"""
    text = "\n".join(lines)
    if not re.search(r"Run|NewShell|asynchronous|\[CLI ", text):
        return None
    text = re.sub(r"(\x0f[^>|\n]*[>|] ?|«[^»]*»|\\0f[^>|\n]*[>|] ?|Process \d+ ending)", r"\n\1\n", text)
    return sorted(t.strip() for t in text.split("\n") if t.strip())


def groups():
    return sorted(f[:-4] for f in os.listdir(CASES) if f.endswith(".txt"))


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    if sys.argv[1] == "show":
        out, notes = run(sys.argv[2], sys.argv[3])
        print(out + (("\n" + notes) if os.environ.get("NOTES") else ""))
        return 0
    roms, want = sys.argv[1:3], sys.argv[3:] or groups()
    intended = {}
    p = os.path.join(HERE, "shell", "intended.txt")
    if os.path.exists(p):
        for line in open(p, encoding="utf-8"):
            m = re.match(r"(\w+): (.*?) = (.*)", line)
            if m:
                intended[m.group(1), m.group(2)] = m.group(3)
    with cf.ThreadPoolExecutor(12) as ex:
        got = {(r, g): ex.submit(run, r, g) for r in roms for g in want if not (g.startswith("extra") and r == roms[0])}
    bad = known = order = n = 0
    for g in want:
        y = got[roms[1], g].result()[0]
        if g.startswith("extra"):
            expect = os.path.join(HERE, "shell", g + ".expect")
            if os.environ.get("NEW"):
                open(expect, "w", encoding="utf-8", newline="\n").write(y)
            x = open(expect, encoding="utf-8").read()
        else:
            x = got[roms[0], g].result()[0]
            y = re.sub(r"(?m)^-> .*\n", "", y)              # the hints that 3.1 does not give
        if os.environ.get("DOS") or os.environ.get("WHOLE"):                           # our requesters come with their text in one piece; the start has a line more
            x, y = (re.sub(r"(?m)^Test:dospatch .*\n", "", re.sub(r"<requester: [%s ]*>", "<requester>", re.sub(r"(?m)^\[CLI [35]\]$", "[CLI N]", q)).replace("Command-00-T01 236", "Command-00-T01 205").replace("end 40 'args [tick", "end 39 'args [tick")) for q in (x, y))
        x, y = split(x), split(y)
        if not any("end of the test" in line for v in y.values() for line in v):
            print("#### %s: ours did not get to the end" % g)
            bad += 1
        for c in x:
            if c == "(before the first)":
                continue
            n += 1
            a, z = x[c], y.get(c, ["(missing)"])
            if a == z:
                continue
            if pieces(a) and pieces(a) == pieces(z):
                order += 1
                continue
            if (g, c) in intended:
                known += 1
                if not os.environ.get("ALL"):
                    continue
            else:
                bad += 1
            print("#### %s: %s%s" % (g, c, "  (intended: %s)" % intended[g, c] if (g, c) in intended else ""))
            for line in list(difflib.unified_diff(a, z, "3.1", "ours", lineterm="", n=2))[2:int(os.environ.get("LINES", "40"))]:
                print("  " + line)
    print("%d cases, %d different, %d different as intended, %d with the output of two processes in another order" % (n, bad, known, order))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
