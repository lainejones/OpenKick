#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""rommakertest.py ROMDIR PARTS [MODULESDIR] - tests of rommaker.py without an emulator, about 10 s. ROMDIR has the four 3.1 images, PARTS OpenKick's
built modules, MODULESDIR (if given) the modules as amitools split them. RELEASE=drawer: what tools/release.sh made, to compare with."""
import os
import random
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
import rommaker as rm
import kickroms
import okrom

TOOLS = os.path.join(rm.ROOT, "tools")

romdir, parts = map(os.path.abspath, sys.argv[1:3])
release = os.environ.get("RELEASE")
amitools = sys.argv[3] if len(sys.argv) > 3 else None
ROMS = {"A4000": "A4000.40.68", "A2000": "A2000.40.63", "A1200": "A1200.40.68", "CD32": "CD32.40.60"}
# CRC32 of dumps of the real 3.1 chips, from WinUAE's rommgr.cpp: 391773-01 and 391774-01 (A1200), and the A4000's pair
CHIPS = {"A1200": (0x08DBF275, 0x16C07BF8), "A4000": (0xB2AF34F8, 0xE65636A3)}
bad = 0


def expect(what, ok):
    global bad
    print(("ok    " if ok else "WRONG ") + what)
    bad += not ok


def stops(what, word, f, *a, **k):
    try:
        f(*a, **k)
        expect(what + ": should have stopped", False)
    except SystemExit as e:
        expect("%s: stops (%s)" % (what, str(e)[:90]), word in str(e))


rom = {m: os.path.join(romdir, f + ".rom") for m, f in ROMS.items()}
data = {m: open(p, "rb").read() for m, p in rom.items()}
tmp = tempfile.mkdtemp(prefix="rommaker")

for m, d in data.items():
    k, items = okrom.split_rom(d)
    if m != "CD32":                                             # there a module lies across the middle: okrom moves it
        expect("%s: split and rebuilt" % m, bytes(okrom.assemble(k["base"], len(d), items)[0]) == d)
    if amitools:
        t = os.path.join(amitools, ROMS[m])
        subprocess.run([sys.executable, os.path.join(TOOLS, "okrom.py"), "split", rom[m], os.path.join(tmp, m)], check=True, capture_output=True)
        a, b = sorted(os.listdir(t)), sorted(os.listdir(os.path.join(tmp, m)))
        expect("%s: the same %d files as amitools" % (m, len(a)), a == b and all(
            open(os.path.join(t, f), "rb").read() == open(os.path.join(tmp, m, f), "rb").read() for f in a))
    b = rm.Build({**rm.recipe_new(m), "modules": []}, rom[m], parts)
    if m != "CD32":
        expect("%s: a recipe without changes gives the ROM back" % m, bytes(b.image()[0]) == d)
    hi, lo = [c for _, c in rm.produce(rm.spec({"format": "eproms", "twice": False}), d)]
    if m in CHIPS:
        expect("%s: the two halves are the chips Commodore made" % m, (zlib.crc32(hi), zlib.crc32(lo)) == CHIPS[m])
    for how, x in (("byte-swapped", kickroms.swab(d)), ("twice in a file", d + d), ("swapped and twice", kickroms.swab(d + d))):
        expect("%s: read %s" % (m, how), kickroms.plain(x) == d)

# the images of a release
for name, m in (("a4000", "A4000"), ("a1200", "A1200"), ("a2000", "A2000"), ("a500", "A2000"), ("cd32", "CD32")):
    r = rm.recipe_read(os.path.join(HERE, "..", "recipes", name + ".json"))
    b = rm.Build(r, rom[m], parts)
    img, where = b.image()
    if release:
        expect("%s: the same image as tools/release.sh makes" % name, bytes(img) == open(os.path.join(release, "OpenKick-%s.rom" % name), "rb").read())
    expect("%s: checks" % name, not [x for x in b.check(img, where) if x[0] != "note"])
    expect("%s: nothing of 3.1 is left in it" % name, not [x for x in b.rows if x["use"] == "3.1"])
    expect("%s: a new recipe is the same" % name, rm.recipe_new(m, r["cpu"])["modules"] == r["modules"])
    p = os.path.join(tmp, name + ".json")
    rm.recipe_write(p, b.to_recipe())
    expect("%s: saved, read, the same image" % name, rm.Build(rm.recipe_read(p)).image()[0] == img)
    open(os.path.join(tmp, name + ".rom"), "wb").write(img)
    look, rm.Build.look_for_rom = rm.Build.look_for_rom, lambda self: None
    bare = rm.Build(r, None, parts)
    i2, w2 = bare.image()
    expect("%s: the same image without a 3.1 ROM" % name, not bare.rom and i2 == img and not [x for x in bare.check(i2, w2) if x[0] != "note"])
    stops("%s: a module of 3.1 without a ROM" % name, "none here", rm.Build({**r, "modules": []}, None, parts).image)
    rm.Build.look_for_rom = look

# every format, there and back, with random data in both halves; and a fault in any file is noticed
rnd = random.Random(1)
image, front = rnd.randbytes(rm.SIZE), rnd.randbytes(rm.SIZE)
low = os.path.join(tmp, "low.bin")
open(low, "wb").write(front)
n = wrong = 0
for f, d in rm.FORMATS.items():
    for size in d["sizes"]:
        for lower in ("file",) if f == "cd32" else ("copy", "blank", "file") if size == 1024 else ("copy",):
            for twice in (False, True) if f in ("eproms", "custom") else (False,):
                for swap, split in ((0, 0), (0, 1), (1, 0), (1, 1)) if f == "custom" else ((0, 0),):
                    s = rm.spec({"format": f, "size": size, "low": lower, "low file": low, "twice": twice, "swap": swap, "split": split})
                    chips = [c for _, c in rm.produce(s, image)]
                    a, b = rm.seen(s, chips)
                    n += 1
                    wrong += a != image or b != (image if size == 512 else rm.lower(s, image))
                    i = rnd.randrange(len(chips))
                    hurt = bytearray(chips[i])
                    hurt[rnd.randrange(len(hurt))] ^= 1
                    chips[i] = bytes(hurt)
                    wrong += (a, b) == rm.seen(s, chips)
expect("%d kinds of output read back, a changed bit is noticed in each" % n, not wrong)
one = rm.produce(rm.spec({"format": "cd32", "low file": low}), image)
two = rm.produce(rm.spec({"format": "eproms", "size": 1024, "low": "file", "low file": low}), image)
expect("the CD32's one chip: the high chip's file, then the low one's", [c for _, c in one] == [two[0][1] + two[1][1]])
ext = os.path.join(HERE, "..", "..", "modules", "CD32", "ext.rom")               # a dump of one's own, not in the repository
if os.path.exists(ext):
    chip = rm.produce(rm.spec({"format": "cd32", "low file": ext}), data["CD32"])[0][1]
    expect("Commodore's two parts written that way: the checksum of their own chip 391640-03", zlib.crc32(chip) == 0xA4FBC94A)
stops("the CD32's one chip without the extended ROM", "extended ROM", rm.spec, {"format": "cd32", "low": "copy"})
stops("... or without its file", "which file", rm.produce, rm.spec({"format": "cd32"}), image)

new = lambda m, **k: {**rm.recipe_new(m), **k}
stops("A1200 ROM with an A4000 recipe", "the recipe for", rm.Build, new("A4000"), rom["A1200"], parts)
stops("an OpenKick image as the ROM", "not one of the ROMs", rm.Build, new("A4000"), os.path.join(tmp, "a4000.rom"), parts)
stops("a ROM with one changed byte", "not one of the ROMs", kickroms.find, data["A4000"][:-30] + b"x" + data["A4000"][-29:])
stops("an encrypted ROM", "encrypted", kickroms.plain, b"AMIROMTYPE1" + data["A4000"])
stops("modules not built", "is not there", rm.Build(new("A4000"), rom["A4000"], tmp).image)
stops("unknown module", "has no module", rm.Build, new("A4000", modules=[{"name": "nix.library", "use": "ours"}]), rom["A4000"], parts)
stops("1 MB for SoftKick", "not possible", rm.spec, {"format": "softkick", "size": 1024})
full = rm.Build(new("A1200", modules=[{"name": x, "use": "ours"} for x in ("expansion", "dos.library", "intuition.library", "shell", "openkick.boot")]), rom["A1200"], parts)
stops("too much", "does not fit", full.image)
b = rm.Build(new("A4000", modules=[]), rom["A4000"], parts)
b.row("exec")["place"] = "up"
stops("exec in the upper half", "", b.image)
b = rm.Build(new("A4000", modules=[{"name": "cia.resource", "use": "ours"}]), rom["A4000"], parts)
expect("our cia.resource with 3.1's timer.device: error", any(x == "error" and "timer.device" in t for x, t in b.check()))
b = rm.Build(new("A4000", modules=[{"name": "disk.resource", "use": "ours"}]), rom["A4000"], parts)
expect("our disk.resource with 3.1's cia.resource: error", any(x == "error" and "cia.resource" in t for x, t in b.check()))
b = rm.Build(new("A4000", modules=[{"name": "dos.library", "use": "out"}, {"name": "shell", "use": "3.1", "packed": True}]), rom["A4000"], parts)
found = b.check()
expect("dos.library left out: warning; shell packed: error", {x for x, _ in found} == {"warning", "error"})
b = rm.Build(new("A4000", modules=[{"name": "keymap.library", "use": "file", "file": os.path.join(parts, "icon.raw")}]), rom["A4000"], parts)
expect("the wrong module for a place: error", ("error", "keymap.library: calls itself icon.library, 3.1's is keymap.library") in b.check())
b = rm.Build(new("A2000", cpu="68000"), rom["A2000"], parts)
expect("68000: nothing that needs a 68020", b.plain_code(b.row("utility.library"))[0] == okrom.hunk_read(os.path.join(parts, "utility.000"))[0]
       if b.row("utility.library")["use"] == "ours" and rm.ours("scsi.device", "A2000", "68000")[0] == "scsi-4813g0.mod" else False)
b = rm.Build(new("A4000", outputs=[{"format": "emulator"}], name="A4000.40.68"), rom["A4000"], parts)
b.fit()
stops("the ROM itself as the output file", "would be overwritten", rm.write_all, b, romdir, True, lambda x: None)
expect("the ROM is untouched", open(rom["A4000"], "rb").read() == data["A4000"])
print("%d wrong" % bad)
sys.exit(bool(bad))
