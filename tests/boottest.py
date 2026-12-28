#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""boottest.py REFERENCE.rom [TEST.rom ...] - boot ROMs side by side in Copperline.

Each ROM gets its own emulator, its own copy of the OS 3.1 boot disk and its
own Test: drawer under out/boot/, so they can run at the same time. In every
machine User-Startup runs resdump and a few file commands before Workbench
opens; the results are then compared with those of the first ROM. A picture of
the screen is kept as out/boot/<rom>.png.

Copperline leaves scsi.device out of the system when its drives are host drawers, also
with the original ROM: this test says nothing about scsi.device. See ideuae.py.
"""
import rig
import concurrent.futures as cf
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "out")
EXE = rig.get("COPPERLINE")
DISK = rig.get("OK31")
CFG = os.path.join(os.path.dirname(os.path.abspath(__file__)), "a4000-ok31.toml")
SECONDS = 60                                  # emulated; Workbench is up well before
LANES = 4

AUTORUN = """FailAt 30
Stack 20000
Test:resdump >Test:res.txt
Echo "rc $RC" >>Test:res.txt
Copy C:Copy RAM:big
Copy RAM:big Test:big
Version exec.library >Test:cmd.txt
Version graphics.library >>Test:cmd.txt
Version intuition.library >>Test:cmd.txt
List RAM:big LFORMAT "%n %l" >>Test:cmd.txt
Eval 1234 * 56 >>Test:cmd.txt
Echo "finished" >>Test:cmd.txt
"""


def watched(cmd, path, text, logfile, limit=300, wait=0.5):
    """run until the file has the text (and wait seconds more), or the emulator ends by itself"""
    with open(logfile, "w") as f:
        p = subprocess.Popen(cmd, stdout=f, stderr=subprocess.STDOUT)
        end = time.time() + limit
        while p.poll() is None and time.time() < end:
            time.sleep(0.5)
            if os.path.exists(path) and text in open(path, encoding="latin1").read():
                time.sleep(wait)
                break
        if p.poll() is None:
            p.kill()
            p.wait()
    return open(logfile).read()


def boot(rom, name, autorun, files, seconds=SECONDS, prepare=None, args=(), cpu=None, fpu=True, done=None, machine=(), limit=300):
    """run one machine; gives back its Test: drawer. done = (file in Test:, text): stop when the text is there. machine: (old, new) changes to
    the A4000's configuration"""
    lane = os.path.join(OUT, "boot", name)
    shutil.rmtree(lane, onerror=lambda f, x, e: (os.path.exists(x) and (os.chmod(x, 0o777), f(x))))
    shutil.copytree(DISK, os.path.join(lane, "sys"))
    if prepare:
        prepare(os.path.join(lane, "sys"))
    test = os.path.join(lane, "test")
    os.makedirs(test)
    for f in files:
        shutil.copy(f, test)
    with open(os.path.join(test, "autorun"), "w", newline="\n") as f:
        f.write(autorun)
    cfg = open(CFG).read()
    cfg = cfg.replace("@ROM@", os.path.abspath(rom).replace("\\", "/")).replace("@SYS@", os.path.join(lane, "sys").replace("\\", "/"))
    cfg = cfg.replace("@TEST@", test.replace("\\", "/"))
    for old, new in machine:
        assert old in cfg, old
        cfg = cfg.replace(old, new)
    if cpu:
        cfg = cfg.replace('model = "68030"\nfpu = true', 'model = "%s"\nfpu = %s' % (cpu, str(fpu).lower()))
    toml = os.path.join(lane, "machine.toml")
    open(toml, "w").write(cfg)
    png = os.path.join(OUT, "boot", name + ".png")
    if os.path.exists(png):
        os.remove(png)
    try:
        cmd = [EXE, "--config", toml, "--noaudio", "--serial", "off", "--warp-until", str(seconds),
               "--screenshot-after", str(seconds), png, *args, os.path.abspath(rom)]
        if done:
            log = watched(cmd, os.path.join(test, done[0]), done[1], os.path.join(lane, "emulator.log"), limit, *done[2:])
        else:
            p = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
            log = p.stdout + p.stderr
    except subprocess.TimeoutExpired:
        log = "emulator timed out"
    open(os.path.join(lane, "emulator.log"), "w").write(log)
    return test


def run(rom):
    name = os.path.splitext(os.path.basename(rom))[0]
    how = {}
    if os.environ.get("MODEL"):                 # MODEL="A1200 68EC020": another machine, without fast RAM
        model, cpu = os.environ["MODEL"].split()
        name += "-" + cpu
        how = dict(cpu=cpu, fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % model), ('motherboard = "8M"\n', "")])
    test = boot(rom, name, AUTORUN, [os.path.join(OUT, "resdump")], **how)
    png = os.path.join(OUT, "boot", name + ".png")

    def get(f):
        f = os.path.join(test, f)
        return open(f, encoding="latin1").read() if os.path.exists(f) else ""
    a, b = os.path.join(test, "big"), os.path.join(DISK, "C", "Copy")
    same = os.path.exists(a) and open(a, "rb").read() == open(b, "rb").read()
    return name, get("res.txt"), get("cmd.txt"), same, os.path.exists(png)


def residents(res):
    """(address, everything else) of each module line"""
    return [(m.group(1), m.group(2)) for m in re.finditer(r"^\$(\w{8}) (pri.*?)\s*$", res, re.M)]


def modules(r):
    """what must be there: priority and name -> version number"""
    out = {}
    for x in r:
        pri, ver, name = re.match(r"pri +(-?\d+) v(\d+) +(\S.*?)(?:  |$)", x[1]).groups()
        out.setdefault((int(pri), name), []).append(int(ver))
    return {k: sorted(v) for k, v in out.items()}


def fits(r, q):
    """the same modules as the reference, none with a lower version (ours may be higher)"""
    a, b = modules(r), modules(q)
    a = {k: v for k, v in a.items() if k in b or not k[1].startswith("openkick.")}     # modules 3.1 does not have
    return a.keys() == b.keys() and all(len(a[k]) == len(b[k]) and all(x >= y for x, y in zip(a[k], b[k])) for k in b)


def replaced(r, q):
    """id strings that the reference does not have"""
    old = {x[1] for x in q}
    return [re.split(r"  +", x[1], maxsplit=3)[-1] for x in r if x[1] not in old]


def main():
    roms = sys.argv[1:]
    if not roms:
        sys.exit(__doc__)
    with cf.ThreadPoolExecutor(LANES) as ex:
        got = list(ex.map(run, roms))
    ref = got[0]
    fails = 0
    for name, res, cmd, same, png in got:
        bad = []
        if "finished" not in cmd:
            bad.append("the startup script did not finish")
        if "OK\n" not in res.split("exec", 1)[0]:
            bad.append("ROM checksum on the machine")
        if not same:
            bad.append("file copy")
        if not png:
            bad.append("no picture")
        if cmd != ref[2]:
            bad.append("commands gave other output than under " + ref[0])
        r, q = residents(res), residents(ref[1])
        if not r or not fits(r, q):
            bad.append("other residents than " + ref[0])
        moved = len(set(r) - set(q))
        names = [[x[1].split()[2] + x[1].split()[3] for x in z] for z in (r, q)]
        order = "" if names[0] == names[1] else ", start order differs"
        fails += bool(bad)
        print("%-22s %s  %d residents, %d at another address%s%s"
              % (name, "FAIL" if bad else "ok  ", len(r), moved, order,
                 "".join("\n    ours: " + x for x in replaced(r, q)) + "".join("\n    " + b for b in bad)))
    print("%d of %d passed" % (len(got) - fails, len(got)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
