#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""envtest.py REFERENCE.rom TEST.rom - variables and PROGDIR: on both ROMs (envhome.c), with ENV: as a drawer and with an env-handler.

HANDLER=C:/x/env-handler  the handler (not in this repository); without it only the drawer
DOPUS=C:/x/DOpus          a drawer with Directory Opus 4: started from the Shell, in the background and like the Workbench does; pictures only
OS39=C:/x/Amikit         a disk with AmigaOS 3.9: its commands and Workbench, its Shell, its SetPatch with the ROM update are put on the test disk
WBRUN=C:/x/wbrun          OpenBench's out/wbrun, for the last of these
"""
import boottest
import concurrent.futures as cf
import difflib
import os
import shutil
import sys

OUT = boottest.OUT
HANDLER, DOPUS, WBRUN, OS39 = (os.environ.get(k) for k in ("HANDLER", "DOPUS", "WBRUN", "OS39"))
LEVEL = int(os.environ.get("LEVEL", 0)) if OS39 else 0      # 1: commands and libraries, 2: the Shell too, 3: and SetPatch
HOME = """Test:envhome all
Run >NIL: Test:envhome Run
Wait 2
CD RAM:
/Test/envhome cd
Test:envhome cdshell
CD Test:
envhome local
Path Test: ADD
CD RAM:
envhome path
Resident >NIL: Test:envhome PURE ADD
envhome resident
Resident >NIL: envhome REMOVE
"""
KEPT = 'MakeDir SYS:Prefs/Env-Archive/dir\nEcho "was kept" >SYS:Prefs/Env-Archive/kept\nEcho "also" >SYS:Prefs/Env-Archive/dir/kept2\n'


def case(rom, what):
    name = "env%s-%s-%s" % (LEVEL or "", what, os.path.splitext(os.path.basename(rom))[0])
    files, run, done, sec = [os.path.join(OUT, "envhome")], "FailAt 30\nStack 20000\n", ("end.txt", "end"), 60
    if what == "home":
        run += HOME
    elif what == "libs":
        run += "CD RAM:\nSYS:Home/envhome libs\nCD SYS:Home\nenvhome libs\n"
    elif what == "drawer":
        run += KEPT + "Copy >NIL: ENVARC: ENV: ALL\nTest:envhome >Test:env.txt env\n"
    elif what.startswith("handler"):
        files.append(HANDLER)
        run += KEPT + "Assign ENV:\nTest:%s%s\nWait 1\nTest:envhome >Test:env.txt env\n" % (os.path.basename(HANDLER), " ADDVOLNODE" if what == "handlervol" else "")
        run += "SetEnv >>Test:env.txt\nSetEnv fromshell abc\nGetEnv >>Test:env.txt fromshell\nEcho >>Test:env.txt \"$fromshell $kept\"\nCopy Test:autorun ENV:big\nType >NIL: ENV:big\nList >>Test:env.txt ENV: LFORMAT \"%n %l\"\nCopy >>Test:env.txt ENV:big RAM:big\nList >>Test:env.txt RAM:big LFORMAT \"%n %l\"\nList >>Test:env.txt ENV:Sys LFORMAT \"%n %l\"\n"
    elif what == "wbstart":                     # the Workbench starts it, from SYS:WBStartup, with the icon of another tool
        done, sec = None, 40
    else:
        done, sec = None, 40
        run += {"opushell": "CD RAM:\nSYS:DOpus/DirectoryOpus\n", "opurun": "Run >NIL: SYS:DOpus/DirectoryOpus\nWait 10\n", "opuwb": "Test:wbrun SYS:DOpus/DirectoryOpus\n", "opustart": ""}[what]
        files += [WBRUN] if what == "opuwb" else []

    def put(sys_, f):
        src = os.path.join(OS39, f)
        (shutil.copytree if os.path.isdir(src) else shutil.copy)(src, os.path.join(sys_, f), **({"dirs_exist_ok": True} if os.path.isdir(src) else {}))

    def prepare(sys_):
        if LEVEL:
            keep = open(os.path.join(sys_, "C", "SetPatch"), "rb").read()
            for f in ["C"] + ["Libs/" + x for x in ("workbench.library", "icon.library", "version.library", "wbstart.library", "asl.library", "datatypes.library", "iffparse.library")]:
                put(sys_, f)
            if LEVEL < 3:
                open(os.path.join(sys_, "C", "SetPatch"), "wb").write(keep)
            else:
                put(sys_, "Devs/AmigaOS ROM Update")
            if LEVEL > 1:
                put(sys_, "L/Shell-Seg")
                ss = os.path.join(sys_, "S", "Startup-Sequence")
                t = open(ss, encoding="latin1").read()
                open(ss, "w", encoding="latin1", newline="\n").write(t.replace("C:LoadWB", "C:LoadWB", 1))
        if what == "libs":                      # libraries that the loader has to find by PROGDIR:, their names changed so that the name fits the file
            home = os.path.join(sys_, "Home")
            os.makedirs(os.path.join(home, "libs"))
            shutil.copy(os.path.join(OUT, "envhome"), home)
            lib = open(os.path.join(sys_, "Libs", "amigaguide.library"), "rb").read()
            for i, f in enumerate(("libs/prog.library", "prog2.library", "prog3.library", "libs/prog4.library")):
                open(os.path.join(home, f), "wb").write(lib.replace(b"amigaguide.library\0", os.path.basename(f).encode().ljust(18, b"\0") + b"\0"))
            dev = open(os.path.join(sys_, "Devs", "clipboard.device"), "rb").read()
            open(os.path.join(home, "libs", "prog.device"), "wb").write(dev.replace(b"clipboard.device\0", b"prog.device".ljust(17, b"\0")))
        if what in ("wbstart", "opustart"):
            os.makedirs(os.path.join(sys_, "WBStartup"), exist_ok=True)
        if what == "wbstart":
            shutil.copy(os.path.join(OUT, "envhome"), os.path.join(sys_, "WBStartup"))
            shutil.copy(os.path.join(DOPUS, "DirectoryOpus.info"), os.path.join(sys_, "WBStartup", "envhome.info"))
        elif what == "opustart":
            shutil.copytree(DOPUS, os.path.join(sys_, "WBStartup"), dirs_exist_ok=True)
        elif what.startswith("opu"):
            shutil.copytree(DOPUS, os.path.join(sys_, "DOpus"))
    run += 'Echo "end" >Test:end.txt\n'
    test = boottest.boot(rom, name, run, files, seconds=sec, prepare=prepare, done=done)
    f = os.path.join(test, "home.txt" if what in ("home", "wbstart", "libs") else "env.txt")
    text = open(f, encoding="latin1").read() if os.path.exists(f) else "(nothing)\n"
    return text if os.path.exists(os.path.join(test, "end.txt")) or done is None else text + "(did not end)\n"


def main():
    roms = sys.argv[1:]
    cases = ["home", "libs", "drawer"] + (["handler", "handlervol"] if HANDLER else []) + (["opushell", "opurun", "opustart", "wbstart"] if DOPUS else []) + (["opuwb"] if DOPUS and WBRUN else [])
    cases = [c for c in cases if c in os.environ.get("ONLY", " ".join(cases)).split()]
    with cf.ThreadPoolExecutor(int(os.environ.get("JOBS", 8))) as ex:
        got = {(r, c): ex.submit(case, r, c) for c in cases for r in roms}
    bad = 0
    for c in cases:
        if c.startswith("opu"):
            print("%s: see out/boot/env-%s-*.png" % (c, c))
            continue
        a, b = (got[r, c].result().splitlines() for r in roms[:2])
        d = [x for x in difflib.unified_diff(a, b, "reference", "test", lineterm="", n=0)]
        print("%s: %d lines, %s" % (c, len(a), "same" if not d else "DIFFERENT"))
        print("\n".join(d[:80]))
        bad += bool(d)
    return bad


if __name__ == "__main__":
    sys.exit(main())
