#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""romamitest.py ROMDIR PARTS PROGRAM [ROUNDS] [SEED] - the Amiga's RomMaker against rommaker.py: the same recipes have to give the same
answers and the same files. PROGRAM: out/rommaker-pc, or out/RomMaker with vamos (environment variable VAMOS = its path). Under Linux or WSL.

Packed modules may differ: the two packers are different programs. Those images are taken apart, unpacked and compared.
Last, damaged recipes and modules: the program must refuse them or do its work, never crash (build rommaker-pc with its sanitizers for that)."""
import concurrent.futures as cf
import json
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
import rommaker as rm
import okrom
import packrom

romdir, parts, prog = map(os.path.abspath, sys.argv[1:4])
rounds, seed = int((sys.argv + [40])[4]) if len(sys.argv) > 4 else 40, int(sys.argv[5]) if len(sys.argv) > 5 else 1
VAMOS = os.environ.get("VAMOS")
ROMS = {"A4000": "A4000.40.68.rom", "A2000": "A2000.40.63.rom", "A1200": "A1200.40.68.rom", "CD32": "CD32.40.60.rom"}
rnd = random.Random(seed)
tmp = tempfile.mkdtemp(prefix="romami")
bad = 0
sys.path.insert(0, os.path.join(os.environ.get("IDESCSI") or os.path.join(rm.ROOT, "..", "IDESCSI"), "tools"))
import pack


def first_difference(a, b):
    x, y = a.splitlines() + [""] * 200, b.splitlines() + [""] * 200
    return next(("PC:    %s\nAmiga: %s" % (i, j) for i, j in zip(x, y) if i != j), "the same text")


def expect(what, ok, more=""):
    global bad
    if not ok or not what.startswith("random"):
        print(("ok    " if ok else "WRONG ") + what + ("" if ok else "\n" + more))
    bad += not ok


def ami(args, cwd):
    if VAMOS:                                                   # everything it needs lies in its own drawer
        cmd = [VAMOS, "-q", "-s", "4", "-m", "8192", "-V", "work:" + tmp, "--cwd", "work:" + os.path.relpath(cwd, tmp), prog]
        args = [a.replace(tmp + "/", "work:") for a in args]
    else:
        cmd = [prog]
    home = tempfile.mkdtemp(dir=tmp)                             # vamos keeps its RAM: there; several at a time must not share it
    p = subprocess.run(cmd + args, cwd=cwd, env={**os.environ, "HOME": home}, stdin=subprocess.DEVNULL, capture_output=True, timeout=600)
    out = p.stdout.decode("latin1") + p.stderr.decode("latin1")
    shutil.rmtree(home, ignore_errors=True)
    return p.returncode, out.replace("work:", tmp + "/")


def pc(args, cwd):
    p = subprocess.run([sys.executable, os.path.join(HERE, "..", "rommaker.py")] + args, cwd=cwd, capture_output=True, text=True)
    return p.returncode, p.stdout + re.sub(r"(?m)^(okrom|packrom): ", "RomMaker: ", p.stderr)


def plain(text):
    text = re.sub(r"Build it \(make\), or say where the built modules are \(--parts\)", "Say where the built modules are", text)
    text = text.replace("(--anyway writes", "(ANYWAY writes").replace("stub (make)", "stub").replace("RomMaker: okrom: ", "RomMaker: ")
    return text.replace("\\", "/").rstrip() + "\n"


def unpacked(path, packed):
    """an image -> its modules, the packed ones unpacked: {name: (code, relocations)}; sizes of the packed ones"""
    d = open(path, "rb").read()
    out, size = {}, {}
    for line in open(path.replace(".rom", ".txt"), encoding="latin1"):
        m = re.match(r"([0-9a-f]{6}) ([0-9a-f]{6}) (\S+)\s+(\S+?)(, packed)?$", line)
        if not m:
            continue
        a, b = int(m[1], 16), int(m[2], 16)
        code = d[a:b]
        if m[5]:
            head = len(okrom.hunk_read(os.path.join(parts, "packed.stub"))[0])
            n = okrom.be32(code, head)
            size[m[3]] = len(code)
            at = head + 10
            end = max(i for i in (okrom.be32(code, 14) - 0xF80000 - a,))
            code = (pack.unpack(code[at:end], n), code[okrom.be32(code, 14) - 0xF80000 - a:].rstrip(b"\0"), code[10:14], code[head:at])
        else:
            code = len(code)
        out[m[3]] = code
    return out, size


def both(what, recipe, cmd, cwd, packed=False):
    """run both; compare what they say and write"""
    name = os.path.splitext(os.path.basename(recipe))[0]
    a, b = os.path.join(cwd, name + cmd + ".pc"), os.path.join(cwd, name + cmd + ".ami")
    if cmd == "make":
        ra, rb = pc(["make", recipe, a, "--anyway"], cwd), ami([recipe, "MAKE", b, "ANYWAY"], cwd)
    else:
        ra, rb = pc(["show", recipe], cwd), ami([recipe, "SHOW"], cwd)
    ta, tb = plain(ra[1]).replace(a, "DIR"), plain(rb[1]).replace(b, "DIR")
    fine = (ra[0] != 0) == (rb[0] != 0)
    fa = sorted(os.listdir(a)) if os.path.isdir(a) else []
    fb = sorted(os.listdir(b)) if os.path.isdir(b) else []
    fine = fine and fa == fb
    gain = 0
    if not packed:
        fine = fine and ta == tb and all(open(os.path.join(a, f), "rb").read() == open(os.path.join(b, f), "rb").read() for f in fa)
    elif os.path.exists(os.path.join(a, name + ".rom")) and os.path.exists(os.path.join(b, name + ".rom")):
        x, y = unpacked(os.path.join(a, name + ".rom"), True), unpacked(os.path.join(b, name + ".rom"), True)
        fine = fine and x[0] == y[0]
        gain = [y[1][k] - x[1][k] for k in x[1]]
    elif "known fault with modules over 64 KB" in ta and os.path.exists(os.path.join(b, name + ".rom")):
        r = rm.Build(rm.recipe_read(recipe))                    # only ours can pack this one: against the modules themselves
        y = unpacked(os.path.join(b, name + ".rom"), True)
        rows = {(q["item"][1] if q["item"] else q["name"]): q for q in r.rows}
        fine = all(y[0][k][0][:len(r.plain_code(rows[k])[0])] == bytes(r.plain_code(rows[k])[0]) for k in y[1])
        alone.extend(k for k in y[1] if len(r.plain_code(rows[k])[0]) > 65536)
    more = "%s   exit codes %d %d, files %s %s\n%s" % (recipe, ra[0], rb[0], fa, fb, first_difference(ta, tb))
    shutil.rmtree(a, ignore_errors=True)
    shutil.rmtree(b, ignore_errors=True)
    return what, fine, more, gain


# the program and its files where vamos can see them
os.makedirs(os.path.join(tmp, "roms"))
os.makedirs(os.path.join(tmp, "parts"))
for f in os.listdir(parts):                                     # the modules only: OpenKick's out/ also has every emulator run in it
    if os.path.isfile(os.path.join(parts, f)) and os.path.getsize(os.path.join(parts, f)) < 1 << 18:
        shutil.copy(os.path.join(parts, f), os.path.join(tmp, "parts"))
for m, f in ROMS.items():
    shutil.copy(os.path.join(romdir, f), os.path.join(tmp, "roms", f))
    k, items = okrom.split_rom(open(os.path.join(romdir, f), "rb").read())
    os.makedirs(os.path.join(tmp, "split", m))
    for _, name, d, rel in items:
        okrom.hunk_write(os.path.join(tmp, "split", m, name), d, rel)
jobs = []
alone = []                                                      # packed by ours only
work = os.path.join(tmp, "work")
os.makedirs(work)


def recipe(name, machine, modules, outputs, cpu="68020", rom=None):
    p = os.path.join(work, name + ".json")
    rm.recipe_write(p, {"name": name, "machine": machine, "cpu": cpu, "rom": rom or os.path.join(tmp, "roms", ROMS[machine]), "parts": os.path.join(tmp, "parts"),
                        "modules": modules, "outputs": outputs})
    return p


every = [{"format": "emulator"}, {"format": "kicksmash", "size": 1024}, {"format": "softkick"}, {"format": "eprom"}, {"format": "eprom", "size": 1024, "low": "blank"},
         {"format": "eproms"}, {"format": "custom", "swap": False, "split": True, "twice": True}]
for f in ("a4000", "a1200", "a2000", "a500", "cd32"):
    r = rm.recipe_read(os.path.join(HERE, "..", "recipes", f + ".json"))
    p = recipe(f, r["machine"], r["modules"], every, r["cpu"])
    jobs += [(f + ": make", p, "make", True), (f + ": show", p, "show", True)]
sizes = [{"format": "eproms", "size": 1024, "low": "file", "low file": os.path.join(tmp, "roms", ROMS["A1200"])}, {"format": "eproms", "twice": False},
         {"format": "custom", "size": 1024, "swap": True, "split": False}]
jobs.append(("3.1 as it is", recipe("stock", "A4000", [], sizes), "make", False))
heavy = ("graphics.lib", "gadtools.library", "workbench.library", "layers.library", "console.device", "icon.library", "trackdisk.device")
for m in ROMS:
    jobs.append(("%s: seven modules packed" % m, recipe("heavy" + m, m, [{"name": n, "use": "3.1", "packed": True} for n in heavy], every[:1]), "make", True))
for i in range(rounds):                                         # anything goes: wrong modules in wrong places, too much, nothing
    machine = rnd.choice(list(ROMS))
    names = [okrom_name.split("_")[0] for okrom_name in os.listdir(os.path.join(tmp, "split", machine))]
    mods, seen = [], set()
    for _ in range(rnd.choice((0, 1, 3, 6, 12))):
        n = rnd.choice(names + list(rm.OURS) * 2 + list(rm.NEW) * 3)
        if n in seen:
            continue
        seen.add(n)
        e = {"name": n, "use": rnd.choice(("3.1", "ours", "ours", "file", "out")) if n in rm.OURS or n in rm.NEW else rnd.choice(("3.1", "3.1", "3.1", "file", "out"))}
        if e["use"] == "file":
            m2 = rnd.choice(list(ROMS))
            same = [f for f in os.listdir(os.path.join(tmp, "split", m2)) if f.split("_")[0] == n]
            e["file"] = os.path.join(tmp, "split", m2, same[0] if same and rnd.random() < .8 else rnd.choice(os.listdir(os.path.join(tmp, "split", m2))))
        if rnd.random() < .4:
            e["place"] = rnd.choice(("up", "down"))
        if i % 4 == 0 and rnd.random() < .4 and e["use"] != "out":
            e["packed"] = True
        mods.append(e)
    outs = rnd.sample(every + sizes, rnd.choice((1, 1, 2)))
    if outs[0]["format"] != "emulator":
        outs = [{"format": "emulator"}] + outs
    p = recipe("r%03d" % i, machine, mods, outs, rnd.choice(("68000", "68020", "68020")))
    jobs.append(("random %d" % i, p, rnd.choice(("make", "make", "show")), any(m.get("packed") for m in mods)))

lanes = 6
gains = []
with cf.ThreadPoolExecutor(lanes) as ex:
    for what, fine, more, gain in ex.map(lambda j: both(j[0], j[1], j[2], work, j[3]), jobs):
        expect(what, fine, more)
        gains += gain or []
print("%d random recipes; packed modules against pack.py: %s bytes" % (rounds, sorted(gains)))
print("over 64 KB and packed by ours only: %s" % sorted(set(alone)))

for m in ROMS:                                                  # NEW, and what one writes the other reads
    a, b = os.path.join(work, "new-pc.json"), os.path.join(work, "new-ami.json")
    for x in (a, b):
        if os.path.exists(x):
            os.remove(x)
    opt = [os.path.join(tmp, "roms", ROMS[m]), os.path.join(tmp, "parts")]
    ra, rb = pc(["new", m, a, "--rom", opt[0], "--parts", opt[1]], work), ami([b, "NEW", m, "ROM", opt[0], "PARTS", opt[1]], work)
    same = open(a).read() == open(b).read() if os.path.exists(b) else False
    expect("new %s: the same recipe" % m, same, ra[1] + rb[1] + (open(b).read() if os.path.exists(b) else ""))
for f in ("a4000", "a1200", "a2000", "a500", "cd32"):           # no 3.1 ROM: the program finds none either, it has no drawer "roms" beside it
    r = rm.recipe_read(os.path.join(HERE, "..", "recipes", f + ".json"))
    made = []
    for n, path in (("with", os.path.join(tmp, "roms", ROMS[r["machine"]])), ("without", "")):
        p = os.path.join(work, "%s-%s.json" % (f, n))
        rm.recipe_write(p, {**r, "name": "bare", "rom": path, "parts": os.path.join(tmp, "parts"), "outputs": every[:1]})
        x = ami([p, "MAKE", os.path.join(work, f + n)], work)
        made.append(open(os.path.join(work, f + n, "bare.rom"), "rb").read() if x[0] == 0 else x[1])
    expect("%s: the same image without a 3.1 ROM" % f, made[0] == made[1], str(made)[:300])
x = ami([os.path.join(tmp, "roms", ROMS["A4000"]), "SHOW"], work)
expect("a ROM is not a recipe", x[0] == 20 and "line 1" in x[1], x[1])
x = ami([recipe("wrong", "A4000", [], every[:1], rom=os.path.join(tmp, "roms", ROMS["A1200"])), "SHOW"], work)
expect("the ROM of another machine", x[0] == 20 and "the recipe for" in x[1], x[1])
own = recipe("A4000.40.68", "A4000", [], every[:1])
x = ami([own, "MAKE", os.path.join(tmp, "roms")], work)
expect("the ROM as the output file", x[0] == 20 and "would be overwritten" in x[1], x[1])
expect("the ROM is untouched", all(open(os.path.join(romdir, f), "rb").read() == open(os.path.join(tmp, "roms", f), "rb").read() for f in ROMS.values()))

if not VAMOS:
    good = open(os.path.join(work, "a4000.json"), "rb").read()
    mod = open(os.path.join(parts, "utility.020"), "rb").read()

    def hurt(d, r):
        d = bytearray(d)
        for _ in range(r.choice((1, 1, 3))):
            i = r.randrange(min(len(d), 60) if r.random() < .3 else len(d))
            how = r.randrange(4)
            if how == 0:
                d[i] = r.randrange(256)
            elif how == 1:
                del d[i:i + r.randrange(1, 40)]
            elif how == 2:
                d[i:i] = d[i:i + r.randrange(1, 400)] * r.choice((1, 1, 30))
            else:
                d[i:i + 4] = r.choice((b"\xff\xff\xff\xff", b"\x7f\xff\xff\xff", b"\0\0\0\0", b"\x3f\xff\xff\xfc"))
        return bytes(d)

    def one(i):
        r = random.Random(seed * 100000 + i)
        d = os.path.join(work, "f%d" % i)
        os.makedirs(d)
        p = os.path.join(d, "x.json")
        if i % 2:
            open(p, "wb").write(hurt(good, r))
        else:
            f = os.path.join(d, "x.mod")
            open(f, "wb").write(hurt(mod, r))
            j = json.loads(good)
            j["rom"], j["parts"] = os.path.join(tmp, "roms", ROMS["A4000"]), os.path.join(tmp, "parts")
            j["modules"] = [{"name": "utility.library", "use": "file", "file": f, "packed": bool(i % 4)}]
            open(p, "w").write(json.dumps(j))
        rc, out = ami([p, "SHOW"], d)
        shutil.rmtree(d)
        return rc in (0, 10, 20) and "Sanitizer" not in out and "runtime error" not in out, out
    with cf.ThreadPoolExecutor(lanes) as ex:
        res = list(ex.map(one, range(rounds * 5)))
    expect("%d damaged recipes and modules: no crash" % len(res), all(x for x, _ in res), next((o for x, o in res if not x), "")[:3000])
if bad:
    print("kept: " + tmp)
else:
    shutil.rmtree(tmp)
print("%d wrong" % bad)
sys.exit(bool(bad))
