#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""clinit.py [ref] [CASE...] - CliInit(), which dos.library's first Shell calls when the machine starts: 3.1's against ours. Both run in an otherwise original 3.1 ROM
with a Shell that writes down what the system looks like before and after (tests/clinit.c). A case is a boot disk with something else on it, or not on it.
ref: 3.1 alone. MODEL="A500Plus 68000", SHOW as in dostest.py. Answers: out/dos/clinit-*.txt. Uses the emulator Copperline."""
import concurrent.futures as cf
import difflib
import os
import re
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

ROOT = os.path.join(b.HERE, "..")
OUT = os.path.join(b.OUT, "dos")
MODELS = {"A4000": "A4000.40.68", "A500Plus": "A2000.40.63"}


def drop(*names):
    def f(d):
        for n in names:
            p = os.path.join(d, n)
            if os.path.isdir(p):
                shutil.rmtree(p)
            elif os.path.exists(p):
                os.remove(p)
    return f


def put(d, name, text):
    p = os.path.join(d, name)
    drop(name)(d)
    with open(p, "w", newline="\n") as f:
        f.write(text)


ROOM = {"A4000": "--drop mathieeesingbas.lib --drop ramdrive".split(), "A500Plus": "--drop mathieeesingbas.lib --drop ramdrive --drop card.resource --drop carddisk.device --drop audio.device --drop mathffp.library".split()}      # for a Shell with more in it

CASES = {
    "all": lambda d: None,
    "nothing": lambda d: drop(*os.listdir(d))(d),
    "nostart": drop("S/Startup-Sequence"),
    "rootscript": lambda d: [drop("S")(d), put(d, "Startup-Sequence", "Echo hello\n")],        # S: is then the disk itself
    "nos": drop("S"), "noc": drop("C"), "nolibs": drop("Libs"), "nodevs": drop("Devs"), "nofonts": drop("Fonts"), "nol": drop("L"),
    "empty": lambda d: put(d, "S/Startup-Sequence", ""),
    "flag8": lambda d: None, "flag4000": lambda d: None, "flag10": lambda d: None, "flag20": lambda d: None, "flag10000": lambda d: None, "flag20000": lambda d: None, "flag40000": lambda d: None, "flag80000": lambda d: None, "flag100000": lambda d: None,        # expansion's: set DOSFLAG, clear SILENTSTART, set the two KICKBACKs
    "adf1": lambda d: None, "adf2": lambda d: None,         # a floppy with the boot block of 1.3 and of 2.0
    "files": lambda d: [put(d, n, "no drawer\n") for n in ("C", "Libs", "Fonts", "L", "Devs", "S")],
}


WHOLE = bool(os.environ.get("WHOLE"))        # ours = our whole dos.library in the ROM (out/dos.mod), not only its CliInit() in the Shell


def build(ours, model, poke=0):
    """the ROM with the Shell that looks"""
    whole, ours = ours and WHOLE, ours and not WHOLE
    tag = ("ours" if ours else "ref") + ("%x" % poke if poke else "")
    src = open(os.path.join(ROOT, "src", "shell", "shell.c"), encoding="latin1").read()
    assert src.count("b->fn = CliInit(NULL);") == 1 and src.count("static void shell(struct Shell *b") == 1
    src = src.replace("b->fn = CliInit(NULL);", "b->fn = clinit((struct Base *)b);").replace("static void shell(struct Shell *b", '#include "../../tests/clinit.c"\n\nstatic void shell(struct Shell *b')
    tmp = os.path.join(ROOT, "src", "shell", "clinit-%s.tmp.c" % tag)
    open(tmp, "w", newline="\n", encoding="latin1").write(src)
    try:
        subprocess.run(["wsl", "-e", "bash", "-lc", "export PATH=/opt/amiga/bin:$PATH; cd '%s' && make -s out/clinit-%s.mod POKE=-DPOKE=%d" % (subprocess.run(["wsl", "-e", "wslpath", os.path.abspath(ROOT).replace("\\", "/")], capture_output=True, text=True).stdout.strip(), tag, poke)], check=True)
    finally:
        os.remove(tmp)
    rom = os.path.join(b.OUT, "clinit-%s-%s.rom" % ("whole%x" % poke if whole else tag, model))
    more = "--swap dos.library=out/dos.mod --drop bonus".split() + ([] if model == "A500Plus" else "--drop audio.device --up bootmenu --swap gadtools.library=out/gadpk.mod".split()) if whole else []
    r = subprocess.run([sys.executable, "tools/okrom.py", "build", "modules/%s/layout.txt" % MODELS[model], rom, "--swap", "shell=out/clinit-%s.mod" % tag, "--pack"] + ROOM[model] + more, cwd=ROOT, capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stdout + r.stderr)
    return rom



def alike(l):
    if WHOLE and l.startswith(" no tasks console seg 0 restart 0 "):           # before CliInit(): no table yet; what 3.1 has there is no table either
        return " root:"
    if WHOLE:                                    # the version; 3.1 has no console port of its own before the first window; the stack of a BCPL handler
        l = re.sub(r"^dos.library 40\.\d+", "dos.library", re.sub(r"'DF0' 1 10 (2400|4096)", "'DF0' 1 10 N", l))
    l = re.sub(r"\bgv [1-9]\d+", "gv its own", re.sub(r"time \d+", "time", re.sub(r"root: tasks (?:\d{3,}|0:).*", "root:", l)))
    if l.startswith(" tasks:"):                                                     # in the order in which they last ran
        return " tasks: " + ";".join(sorted(q.strip() for q in l[7:].split(";")))
    return re.sub(r"(COS|standard output)(: port of 'CON' port 1 buf 1 pos).*", r"\1\2", l)


def main():
    a = sys.argv[1:]
    ref = a[:1] == ["ref"]
    names = a[1:] if ref else a
    names = names or list(CASES)
    m = os.environ.get("MODEL", "A4000 68030").split()
    hows = {} if m[0] == "A4000" else dict(cpu=m[1], fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % m[0]), ('motherboard = "8M"\n', "")])
    os.makedirs(OUT, exist_ok=True)
    sides = ["ref"] if ref else ["ref", "ours"]
    roms = {(s, k): build(s == "ours", m[0], k) for s in sides for k in {int(c[4:], 16) if c[:4] == "flag" else 0 for c in names}}

    if any(c[:3] == "adf" for c in names):
        subprocess.run(["wsl", "-e", "bash", "-lc", "cd \"$(wslpath '%s')\" && printf 'Echo hello\\n' >clinit.ss && for i in 1 2; do rm -f clinit$i.adf; ~/amitools-venv/bin/xdftool clinit$i.adf create + format Floppy ffs + boot install boot$( [ $i = 1 ] && echo 1x || echo 2x3x ) + makedir S + makedir C + makedir Libs + write clinit.ss S/Startup-Sequence >/dev/null || exit 1; done" % b.OUT.replace("\\", "/")], check=True)

    def one(side, case):
        how = dict(hows)
        if case[:3] == "adf":
            adf = os.path.abspath(os.path.join(b.OUT, "clinit%s.adf" % case[3:])).replace("\\", "/")
            how["machine"] = how.get("machine", []) + [("bootpri = 6", "bootpri = -5"), ("[memory]", '[floppy]\ndrives = 1\n\n[floppy.df0]\npath = "%s"\nwrite_protected = true\n\n[memory]' % adf)]
        t = b.boot(roms[side, int(case[4:], 16) if case[:4] == "flag" else 0], "clinit-%s-%s-%s" % (side, case, m[0]), "", [], 60, prepare=CASES[case], done=("out.txt", "\nended"), limit=int(os.environ.get("LIMIT", "25")), **how)
        p = os.path.join(t, "out.txt")
        if not os.path.exists(p):               # Test: was not there
            p = os.path.join(t, "..", "sys", "out.txt")
        x = open(p, encoding="latin1").read() if os.path.exists(p) else "NOTHING\n"
        open(os.path.join(OUT, "clinit-%s-%s-%s.txt" % (side, case, m[0])), "w", encoding="latin1").write(x)
        return x
    bad = 0
    with cf.ThreadPoolExecutor(6) as ex:
        got = {(s, c): ex.submit(one, s, c) for c in names for s in sides}
        for c in names:
            x = got["ref", c].result()
            y = x if ref else got["ours", c].result()
            d = [q for q in difflib.unified_diff([alike(q) for q in x.split("\n")], [alike(q) for q in y.split("\n")], lineterm="", n=0) if q[:1] in "+-" and q[:3] not in ("+++", "---")]
            whole = "\nended" in x and "\nended" in y
            bad += bool(d) or not whole
            print("%-10s %3d lines  %s%s" % (c, x.count("\n"), "%d DIFFERENT" % len(d) if d else "the same", "" if whole else "  NOT FINISHED"))
            for q in d[:int(os.environ.get("SHOW", "12"))]:
                print("   " + q[:230])
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
