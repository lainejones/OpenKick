#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""libraries and devices from disk (ramlib): python tests/ldtest.py run TAG ROM [SCENE ...]: what tests/ldcmp.c says, in out/ld/TAG.txt; ldtest.py diff TAG1 TAG2 [-v]. An emulator for each scene."""
import concurrent.futures, difflib, os, re, subprocess, sys
sys.path.insert(0, os.path.dirname(__file__))
import boottest
SCENES = "state order path bad again quick device window task memory old rom romver nest flush tag prio long little leak".split()
# place: (version, name inside, more)
LIBS = {"libs/libs.library": (4, 0, ""), "cur/cur.library": (4, 0, ""), "cur/libs/curlibs.library": (4, 0, ""), "prog.library": (4, 0, ""), "libs/proglibs.library.no": (4, 0, ""),
        "cur/both.library": (2, 0, ""), "libs/both.library": (6, 0, ""), "both.library": (4, 0, ""), "libs/sub/deep.library": (4, 0, ""), "libs/fail.library": (4, 0, "-DFAIL"), "libs/notag.library": (4, 0, "-DNOTAG"),
        "libs/asdev.library": (4, 0, "-DTYPE=3"), "libs/other.library": (4, "quite.library", ""), "libs/bare.library": (4, 0, "-DFLAGS=0"), "libs/ver.library": (4, 0, ""), "libs/ver.new": (9, "ver.library", ""),
        "libs/needs.library": (4, 0, "-DNEEDS='\"libs.library\"'"), "libs/needsno.library": (4, 0, "-DNEEDS='\"nowhere.library\"'"), "libs/gadtools.library": (60, 0, ""), "libs/mathffp.library": (61, 0, ""),
        "libs/tagname.library": (4, 0, "-DTAGNAME='\"real.library\"'"), "libs/othertag.library": (4, "real.library", "-DTAGNAME='\"othertag.library\"'"),
        "libs/tagver.library": (4, 0, "-DTAGVER=9"), "libs/libver.library": (9, 0, "-DTAGVER=4"), "libs/tagtype.library": (4, 0, "-DTAGTYPE=3"), "libs/libtype.library": (4, 0, "-DTYPE=3 -DTAGTYPE=9"),
        "libs/big1.library": (4, 0, "-DBIG=65000"), "libs/big2.library": (4, 0, "-DBIG=65000"), "libs/big3.library": (4, 0, "-DBIG=65000"), "libs/quick.library": (4, 0, "-DQUICK"), "libs/stay.library": (4, 0, "-DSTAY"), "devs/one.device": (4, 0, "-DTYPE=3"), "devs/sub/deep.device": (4, 0, "-DTYPE=3"), "cur/cur.device": (4, 0, "-DTYPE=3"),
        "prog.device": (4, 0, "-DTYPE=3"), "devs/fail.device": (4, 0, "-DTYPE=3 -DFAIL"), "devs/notag.device": (4, 0, "-DNOTAG -DTYPE=3")}


def make():
    """the little libraries, in out/ld/files"""
    s = "set -e; export PATH=/opt/amiga/bin:$PATH\n"
    for p, (v, n, more) in LIBS.items():
        n = n or os.path.basename(p)
        more += "" if "-DTYPE" in more else " -DTYPE=9"
        more += "" if "FLAGS" in more else " -DFLAGS=0x80"
        s += "mkdir -p out/ld/files/%s; m68k-amigaos-gcc -nostdlib -s -DVER=%d -DNAME='\"%s\"' %s -o out/ld/files/%s tests/tinylib.S &\n" % (os.path.dirname(p) or ".", v, n, more, p)
    open("out/ld/make.sh", "w", newline="\n").write(s + "wait\n")
    subprocess.run(["wsl", "-e", "bash", "out/ld/make.sh"], check=True, env=dict(os.environ, MSYS_NO_PATHCONV="1"))
    open("out/ld/files/libs/text.library", "w").write("this is no program\n")
    open("out/ld/files/libs/empty.library", "w").close()


def one(tag, rom, scene):
    script = "Stack 20000\nCopy >NIL: Test:pack/#? Test: ALL\nAssign LIBS: Test:libs ADD\nAssign DEVS: Test:devs ADD\nTest:ldcmp >Test:a.txt %s\n" % scene
    import shutil
    def prepare(sys_):
        shutil.copytree("out/ld/files", sys_ + "/ldfiles")
    how = {}
    if os.environ.get("MODEL"):                 # MODEL="A500Plus 68000": another machine
        model, cpu = os.environ["MODEL"].split()
        how = dict(cpu=cpu, fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % model), ('motherboard = "8M"', 'fast = "4M"' if "FASTMEM" in os.environ else "")])
    t = boottest.boot(rom, "ld-%s-%s" % (tag, scene), script.replace("Test:pack/#?", "SYS:ldfiles/#?"), ["out/ldcmp"], 400, prepare=prepare, done=("a.txt", "\nended"), limit=int(os.environ.get("LIMIT", "60")), **how)
    p = t + "/a.txt"
    return open(p, encoding="latin-1").read() if os.path.exists(p) else ""


def scenes(tag):
    s = open("out/ld/%s.txt" % tag, encoding="utf8").read()
    return {x.split("\n")[0]: x.split("\n")[1:] for x in s.split("== ")[1:]}


if __name__ == "__main__":
    if sys.argv[1] == "run":
        os.makedirs("out/ld/files", exist_ok=True)
        make()
        todo = sys.argv[4:] or SCENES
        with concurrent.futures.ThreadPoolExecutor(8) as ex:
            r = list(ex.map(lambda x: one(sys.argv[2], sys.argv[3], x), todo))
        open("out/ld/%s.txt" % sys.argv[2], "w", encoding="utf8", newline="\n").write("".join(r))
        print("not finished:", [s for s, x in zip(todo, r) if "\nended" not in x] or "none")
    else:
        a, b = scenes(sys.argv[2]), scenes(sys.argv[3])
        for k in a:
            d = [l for l in difflib.unified_diff(a[k], b.get(k, []), lineterm="", n=2)][2:]
            print("%-8s %s" % (k, "the same" if not d else "%d lines differ" % sum(l[0] in "+-" for l in d)))
            if "-v" in sys.argv:
                print("\n".join(d))
