#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""dostest.py [GROUP...] - tests/doscmp.c under 3.1's dos.library and with ours patched in (out/dospatch), in Copperline, every group in a machine of its own.
dostest.py ref     3.1 alone, twice, to see which answers are never the same
deep (a small stack), speed (calls a second), fspeed (files, as much in a second) and async (stops 3.1) are not in the list: their answers differ.
A group is a word for doscmp, or "rpat 7 300": random questions with seed and count. Answers: out/dos/ref-GROUP.txt, ours-GROUP.txt. Asks 3.1 again only for a new doscmp.
SHOW: how many differences are printed (12). MODEL="A500Plus 68000": another machine. PATCH: the names of the calls to patch, all by default."""
import concurrent.futures as cf
import difflib
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b

FIXED = "path split num item args find pat date sdate behind limit fault field shell".split()
SYS = "obj cliname seg dlist dlock clash held clis pkt time misc".split()      # tests/dossys.c
FILE = "names lock file more error link multi exall buf vbuf fmt odd".split() + ["rbuf 1 300", "rbuf 2 300", "rbuf 3 300", "mix 1 400", "mix 2 400", "mix 3 400"]     # tests/dosfile.c
NAME = "var varmem varfs assign gdp report ask start st7 st8 st9 st20 texts notext".split() + ["rep%d" % i for i in range(1, 18)]       # tests/dosname.c
LOAD = "load cut inner over".split() + ["rload 1 150", "rload 2 150", "rload 3 150"]       # tests/dosload.c
PROC = "kid kidcli kidend kidbad crproc runcmd sysraw sysinit asyraw asyinit newcli runpkt sysnull sysreal runmsg zero opts endzero argerr argeof numbers syscon".split()       # tests/dosproc.c
MATCH = "rec notify nmsg match flags bufs chain mpkt mfail mbreak links".split()       # tests/dosmatch.c
RANDOM = ["rmatch %d 60" % i for i in range(1, 5)] + ["%s %d %d" % (g, s, n) for g, n in (("rpath", 600), ("rnum", 600), ("ritem", 500), ("rargs", 500), ("rpat", 300), ("npat", 600), ("rdate", 500), ("rsdate", 500)) for s in (1, 2)]
ROM = os.environ.get("ROM", os.path.join(b.OUT, "..", "roms", {"A500Plus": "A2000.40.63.rom", "A1200": "A1200.40.68.rom"}.get(os.environ.get("MODEL", "").split(" ")[0], "A4000.40.68.rom")))
OUT = os.path.join(b.OUT, "dos")
END = "\nended"
# IPrefs opens locale.library, which puts its own calls in the place of dos.library's DateToStr, StrToDate and -978 (tests/dosvec.c): so, no IPrefs
START = "C:SetPatch QUIET\nMakeDir RAM:T RAM:ENV\nAssign T: RAM:T\nAssign ENV: RAM:ENV\nExecute Test:autorun\n"


def plain(sysdir):
    with open(os.path.join(sysdir, "S", "Startup-Sequence"), "w", newline="\n") as f:
        f.write(START)


def script():
    """tests/dosshell.txt with every command's output and return codes in Test:out.txt"""
    bare = ("failat", "if", "else", "endif", "stack", "endcli")
    out = "Echo >Test:out.txt \"shell\"\n"
    for l in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "dosshell.txt")).read().split("\n"):
        w = l.split()
        if not w or w[0] == ";":
            continue
        if w[0].lower() in bare:
            out += l + "\n"
            continue
        cmd, _, rest = l.strip().partition(" ")
        out += "%s >>Test:out.txt %s\n" % (cmd, rest)
        if cmd != "Date" and "*Nended" not in l:
            out += "Echo >>Test:out.txt \"-- %s: $RC $Result2\"\n" % cmd
    return out


def ask(side, group):
    model = os.environ.get("MODEL", "")
    name = ("%s-%s%s" % (side, group, "-" + model if model else "")).replace(" ", "_")
    if side == "ours" and os.environ.get("OURROM"):
        name = "rom-" + name
    keep, prog = os.path.join(OUT, name + ".txt"), os.path.join(b.OUT, "dossys" if group in SYS + ["async"] else "dosfile" if group in FILE or group.split()[0] in ("rbuf", "mix", "peek", "again", "fspeed", "raw") else "dosname" if group in NAME + ["nspeed", "loop", "st10", "st11", "st21"] else "dosmatch" if group.split()[0] in MATCH + ["enter"] + ["rmatch", "mspeed"] else "dosproc" if group in PROC + ["pspeed", "initfn"] else "dosload" if group in LOAD or re.match(r"f\d+$", group) or group.split()[0] in ("rload", "lspeed") else "doscmp")
    if side in ("ref", "fast") and os.path.exists(keep) and os.path.getmtime(keep) > max(os.path.getmtime(q) for q in [prog] + ([os.path.join(b.OUT, "dospatch")] if side == "fast" else [])):
        return open(keep, encoding="latin1").read()
    how = {}
    test = os.path.basename(prog)
    if model:
        m, cpu = model.split()
        how = dict(cpu=cpu, fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % m), ('motherboard = "8M"\n', "")])
    rom = os.environ.get("OURROM") if side == "ours" else None          # a ROM with our dos.library: nothing to patch
    ours = side == "ours" and not rom or side == "fast"         # fast: patched into 3.1, with the buffers of the ROM
    run = "Stack 30000\nFailAt 30\n%sTest:%s >Test:out.txt %s\n" % ("Test:dospatch >Test:patch.txt %s\n" % ("FAST" if group[:3] == "mix" or group == "nspeed" or side == "fast" or os.environ.get("FAST") else os.environ.get("PATCH", "")) if ours else "", test, group)
    if group == "deep":
        run = run.replace("Stack 30000", "Stack 4096")
    if group == "shell":            # a script of 3.1's own commands instead
        run = run.replace("Test:doscmp >Test:out.txt shell\n", script())
    t = b.boot(rom or ROM, "dos-" + name, run, [prog] + ([os.path.join(b.OUT, "dospatch")] if ours else []), 900, prepare=plain, done=("out.txt", END), limit=int(os.environ.get("LIMIT", "80")), **how)
    patch = os.path.join(t, "patch.txt")
    if ours and (not os.path.exists(patch) or " was " not in open(patch, encoding="latin1").read()):
        return "ours was not in there\n"
    p = os.path.join(t, "out.txt")
    x = open(p, encoding="latin1").read() if os.path.exists(p) else "(no output)\n"
    if END in x or side == "ours":
        open(keep, "w", encoding="latin1").write(x)
    return x


def alike(line):
    if line.startswith("dos.library 40."):
        return "dos.library"
    line = re.sub(r"  segs 2 (bptr bptr|ptr ptr) ", "  segs 2 brom brom ", line)          # two empty ones: in the ROM, or in memory with ours patched in
    if os.environ.get("OURROM"):                                        # what lies in the ROM there and in memory when patched in
        line = re.sub(r"( seg 1 segs 2 glob )[0-9a-f]+", r"\1N", re.sub(r" 24=f\w+ 28=f\w+ 32=f\w+", " functions", re.sub(r"^arg str \d+ ", "arg str N ", line)))
    """what we answer better on purpose: when a buffer cannot be written, IoErr() tells why and Close() says no; VFWritef() counts, as VFPrintf() does"""
    line = re.sub(r"^((?:0 [01]|2 \d): .*), then .*", r"\1", line)               # opts: 3.1 loses what was left of the input when the command itself read on
    line = re.sub(r"^([13] (?:FPutC|Flush) .*?)err 219", r"\1err 77", line)      # endzero: 3.1 tries to go back in the file by a wrong distance
    if os.environ.get("MODEL"):                                         # little memory: addresses look like small numbers there
        line = re.sub(r"(?<![-\w#])(1[5-9]|2[1-9]|3[0-2])\d{3}\b(?!\")|\bbptr names\b|\bbptr\b", "ptr", line)
        line = re.sub(r"(chip rest 4: )1[ef][0-9a-f]{3}\b", r"\1ptr", re.sub(r"( hunks, before .* )(other|\?)$", r"\1ptr", line)).replace(" d1=pseg", "")
        line = re.sub(r" lost 51\d{3} ", " lost N ", line)
        line = re.sub(r"(wait|exit) (ptr|0)( ptr| 0)?\b", r"\1 N", line)
    line = re.sub(r"^(  (?:303/303|232/232) flags \w+ found \w+) buf '.*?'(?= in last)", r"\1", line)              # MatchFirst(): what does not fit is cut off and gets its zero
    line = re.sub(r"behind( [02]\d)+", "behind", line)
    if re.match(r"\d+ at \S+( \d)? '|fine '", line):                    # after the first error there is nothing more
        line = re.sub(r"( (?!232)\d+/\d+)( \d+/\d+)+", r"\1", line)
    line = re.sub(r"(  (?!303|0)\d+/\d+ flags [\da-f]+ .*) in last 1", r"\1 in last 0", line)
    line = re.sub(r"(  end err 77 base 0 last) 1", r"\1 0", line)
    line = re.sub(r"^     0 flags 12 .*", "     0 flags 12", line)          # the first part: 3.1 examines it for itself
    line = line.replace("225 at obj10 'TST:#?': 114/114", "225 at obj10 'TST:#?': TST:obj10 TST:obj11 TST:obj12 TST:obj13 TST:obj14 232/232 232/232 232/232")       # 3.1 on a 68000, this one answer
    if " con " not in line:                                                 # a process has flags too
        line = re.sub(r"(?<= flags )[\da-f]+(?= |$)", lambda m: "%x" % (int(m[0], 16) & ~16), line)       # 3.1 says "no memory" when a drawer is not there
    line = re.sub(r"^((?: ?Match(?:First|Next|End)|type:).*? err \d+) \|.*", r"\1 |", line) # fewer packets
    if line.startswith("VFWritef:"):
        return re.sub(r": -?\d+ err", ": N err", line)
    if line in ("both: 0 err 0 |", "both: 0 err 205 |"):
        return "both"
    if re.search(r": no err (0|235)$|^empty file: no err 212|, 0 longs: no err 212|bytes less: 0 err|^   no err (0|103|235) stack|^   no err 212 stack 4321 at 0", line):     # a file that is not whole or not right: 3.1 often gives no reason
        return re.sub(r" err \d+", " err N", line)
    if line.startswith("  on the stack: code"):                         # a new process: 3.1 leaves traces in the registers; for BCPL programs' sake RunCommand() sets most of them
        w = re.sub(r" (d5|d6|a1|a4)=.*?(?= [ad]\d=|$)", "", line)
        return w if "d1=pseg" in line else re.sub(r" (d[1-7]|a[1-6])=.*?(?= [ad]\d=|$)", "", line)
    if line.startswith('  "') and " type 13 " in line:                  # with NP_Arguments 3.1 starts the program one step deeper
        return re.sub(r"base -?\d+", "base N", line) if '"Initial CLI"' in line else re.sub(r"base (-?\d+), a7 (-8, return -4|-12, return -8)", "base, a7", line)
    line = re.sub(r" lost (200|208|360|368|52192|52200) ", " lost N ", line)          # a buffer more or less
    line = re.sub(r"^(  changed: .*?); cli.*", r"\1", line)
    if re.match(r"  in .* out .* err \w+ con ", line):                    # NP_Error: 3.1 takes no notice of it, nor of NP_CloseError; arguments of no length: 3.1 loses 8 bytes
        line = re.sub(r" err \w+ con ", " err E con ", re.sub(r"flags [35]a ", "flags 1a ", line))
    line = re.sub(r"(error closed 1: freed )(208|264)", r"\1N", line)
    if line.startswith("  code: d0 "):                                  # the exit code: what else is in the registers and on the stack
        return re.sub(r" a7 .*", "", line)
    if re.match(r"    arg[147]: ", line):                             # what lies where the packet points: addresses
        return "    where it points"
    line = re.sub(r"^  init: (\d+|(-\d+)) err the packet", r"  init: N\2 err the packet", re.sub(r"^  init: \d+ err kid", "  init: N err kid", line))      # not negative: that is all it says; the error is then not looked at
    line = re.sub(r"\bres2 (0|\d{6,})\b", "res2 N", line) if "segs 2" in line else line
    line = re.sub(r"memory lists \d; trap (my trap|ptr)", "memory lists N; trap", line)
    line = line.replace("buf 0 pos -1 end 0;", "buf 0 pos -1 end -1;")
    line = re.sub(r"(size \d+ fast rest 4: )7[0-9a-f]{6}\b", r"\1(the first program)", line)      # a part of a program with overlays
    if re.search(r": R\d+=\d+", line):                                 # InternalLoadSeg(): the size of our buffer, one more try at the end of the file, the order of the frees
        w = line.split(": ", 1)
        return w[0] + ": " + " ".join(sorted(re.sub(r"^R\d+", "R", q) for q in w[1].split() if not re.match(r"R\d+=0$", q)))
    line = re.sub(r"\|in unit (77|0)(!!!)?\"", r'|in any drive\2"', line)     # a unit that nobody knows
    line = re.sub(r"\|in device CON(!!!)?\"", r'|in any drive\1"', line)      # 3.1 looks for a port of 0 and finds CON:
    line = line.replace("|Ram Disk|in device RAM", "|in any drive")           # 3.1 does not know RAM: again
    m = re.match(r"GetVar \S+ -?\d+ ([0-9a-f]+): ", line)
    if m and int(m.group(1), 16) & 0x800:                               # not ended with a zero: 3.1 counts one too many, or what lies behind it
        return re.sub(r": -?\d+ err", ": N err", line)
    if re.match(r"(Set|Delete)Var .*fails?: |other error: |DeleteVar: |DeleteVar (alpha|text global): 0 |SetVar sub/deep", line):     # global variables: 3.1 often says yes, or no with error 0
        return re.sub(r": -?\d+ err -?\d+", ": N err N", line)
    if "Write(" in line and "7() 27()" in line:
        return re.sub(r"^(Close[^:]*): -?\d+ err", r"\1: N err", re.sub(r" err \d+ \|", " err N |", line))
    return line


def known(line):
    """answers we do not want: 3.1 steps over the zero of a date or a time that ends too early and takes what lies behind it, and it takes any number from 1000 up as a month"""
    if line.startswith("DoPkt of a task:"):         # 3.1 waits there for ever
        return True
    if re.match(r"20[59] at obj1\d '|\d+ at TST:a/? '|\d+ at x 'x/b'|packet 3 fails: 0 err 209 \| CopyDir", line):       # MatchFirst(): a drawer that has gone is stepped over; locks that 3.1 forgets
        return True
    if line == "  8 bytes lost" or line.startswith(("then mber", "then number", "30 later ", "  after: buf ", "  its input: port 0 buf 1 pos 0 end 6 \"hello.\" read 0", "  its input: port 0 buf 1 pos 0 end 6 \"hello.\" read 1")):    # a command that reads on behind its arguments: 3.1 then loses a part of the file
        return True
    # names of 255 and more characters are refused; a link without a device stays with its own directory; ExAll() with too small a buffer ends
    if line.startswith(("too long:", "ExNext 0:", "ExAllEnd:", "which: 0", "which: yes")) or ",10,1,buf)" in line or "ReadLink(" in line and re.match(r"(rel/real|:root|): ", line):
        return True
    m = re.search(r'sdate (".*?")? (".*?")? format (.)', line)
    if not m:
        return False
    date, time, form = m.groups()
    short = date and date[1:2].isdigit() and date.count("-") < 2 or time and time[1:2].isdigit() and ":" not in time
    return bool(short or date and form == "2" and re.match(r'"\d{4,}-', date))


def main():
    a = sys.argv[1:]
    twice = a[:1] == ["ref"]
    groups = a[1:] if twice else a
    groups = groups or FIXED + SYS + FILE + NAME + LOAD + PROC + MATCH + RANDOM
    os.makedirs(OUT, exist_ok=True)
    wrong = 0
    with cf.ThreadPoolExecutor(8) as ex:
        one = {g: ex.submit(ask, "fast" if os.environ.get("OURROM") else "ref", g) for g in groups}
        two = {g: ex.submit(ask, "again" if twice else "ours", g) for g in groups}
        for g in groups:
            x, y = one[g].result(), two[g].result()
            d = [q for q in difflib.unified_diff([alike(q) for q in x.split("\n")], [alike(q) for q in y.split("\n")], lineterm="", n=0) if q[:1] in "+-" and q[:3] not in ("+++", "---")]
            odd = sum(q[0] == "-" for q in d if known(q[1:]))
            d = [q for q in d if not known(q[1:])]
            whole = END in x and END in y
            n = sum(q[0] == "-" for q in d) or len(d)
            wrong += bool(d) or not whole
            print("%-14s %5d answers  %s%s" % (g, x.count("\n") - 3, ("the same" + (", %d known differences" % odd if odd else "")) if not d else "%d DIFFERENT" % n, "" if whole else "  NOT FINISHED"), flush=True)
            for q in d[:2 * int(os.environ.get("SHOW", "12"))]:
                print("   " + q[:230])
    print("%d of %d groups the same" % (len(groups) - wrong, len(groups)))
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
