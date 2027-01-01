#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""rommaker.py - put a Kickstart together from OpenKick's modules, and those of your own 3.1 ROM if you like, and write it for an EPROM, a KickSmash, SoftKick or an emulator.

  rommaker.py                             the window: which Amiga, how is the ROM used, make it
  rommaker.py RECIPE | --all              the window with every setting
  rommaker.py new MACHINE RECIPE          a recipe for A4000, A1200, CD32 or A2000 (A500, A600): everything of ours, as in a release
  rommaker.py show RECIPE                 the modules, their sizes, what is left, and what the checks say
  rommaker.py make RECIPE DIR             check, write the files the recipe names, read them back
  rommaker.py formats                     what can be written

  --rom FILE     your 3.1 ROM, for its modules; not needed without       --parts DIR    the drawer with OpenKick's built modules
  --anyway       make: write although the checks warn (never with errors)

Needs Python 3 and nothing else; packing a module also needs IDESCSI's tools/pack.py. README.md has the rest.
What it writes with modules of 3.1 inside is for yourself, not to be handed on. Nothing of a ROM is in this program or in a recipe.
"""
import hashlib
import json
import os
import struct
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))         # OpenKick; okrom and what else both use is in its tools
HOME = ROOT                                                                # where a drawer 'roms' may lie
if getattr(sys, "frozen", False):                                          # the .exe (mkexe.py): unpacked there, 'roms' beside the .exe
    ROOT, HOME = sys._MEIPASS, os.path.dirname(sys.executable)
sys.path[:0] = [os.path.dirname(os.path.abspath(__file__)), os.path.join(ROOT, "tools")]
PARTS = os.path.join(ROOT, "modules" if os.path.exists(os.path.join(ROOT, "modules", "exec.mod")) else "out")       # built modules: with the program (mkpcfolder.py), or make's
import check060
import kickroms
import m68klen
import okrom
import packrom

SIZE, HALF = okrom.HALF * 2, okrom.HALF
MACHINES = {"A4000": "A4000", "A1200": "A1200", "A2000": "A2000, A500, A600", "CD32": "CD32"}
CPUS = {"68000": "68000 or better", "68020": "68020 or better"}
EVERY = tuple(MACHINES)

# what we have in place of 3.1's: module -> (file, machines, lowest CPU, remark). The first one that fits is taken
OURS = {
    "exec": [("exec.mod", EVERY, "68000", "")],
    "utility.library": [("utility.020", EVERY, "68020", ""), ("utility.000", EVERY, "68000", "")],
    "mathieeesingbas.lib": [("singbas.mod", EVERY, "68020", ""), ("singbas.000", EVERY, "68000", "")],
    "mathffp.library": [("mathffp.mod", EVERY, "68000", "")],
    "keymap.library": [("keymap.mod", EVERY, "68000", "")],
    "dos.library": [("dos.mod", EVERY, "68000", "")],
    "filesystem": [("ffs.mod", EVERY, "68000", "DOS\\0 to DOS\\7")],
    "ramlib": [("ramlib.mod", EVERY, "68000", "")],
    "ramdrive": [("ramdrive.mod", EVERY, "68000", "RAD:")],
    "graphics.lib": [("graphics.raw", EVERY, "68000", "")],
    "layers.library": [("layers.raw", EVERY, "68000", "")],
    "intuition.library": [("intuition.raw", EVERY, "68000", "")],
    "gadtools.library": [("gadtools.library", EVERY, "68000", "")],
    "workbench.library": [("workbench.library", EVERY, "68000", "")],
    "wbtask": [("wbtask.mod", EVERY, "68000", "")],
    "romboot": [("strap.mod", EVERY, "68000", "the insert-disk screen, with the boot menu inside")],
    "bonus": [("burst.mod", ("A4000",), "68020", "burst mode for the A4000's memory")],
    "card.resource": [("card.mod", ("A1200", "A2000"), "68000", "PCMCIA slot of an A600 or A1200")],
    "carddisk.device": [("carddisk.mod", ("A1200", "A2000"), "68000", "PCMCIA slot of an A600 or A1200")],
    "ram-handler": [("ram.mod", EVERY, "68000", "")],
    "audio.device": [("audio.raw", EVERY, "68000", "")],
    "timer.device": [("timer.raw", EVERY, "68000", "")],
    "input": [("input.raw", EVERY, "68000", "keyboard.device, gameport.device and input.device")],
    "console.device": [("console.raw", EVERY, "68000", "")],
    "con-handler": [("conhand.mod", EVERY, "68000", "")],
    "shell": [("shell.mod", EVERY, "68000", "with chaining, pipes and a line editor (L:Shell-Edit)")],
    "misc.resource": [("misc.mod", EVERY, "68000", "")],
    "potgo.resource": [("potgo.mod", EVERY, "68000", "")],
    "filesystem.resource": [("filesysres.mod", EVERY, "68000", "")],
    "cia.resource": [("cia.mod", EVERY, "68000", "")],
    "disk.resource": [("disk.mod", EVERY, "68000", "")],
    "trackdisk.device": [("trackdisk.mod", EVERY, "68000", "")],
    "battclock.resource": [("battclock.mod", EVERY, "68000", "")],
    "battmem.resource": [("battmem.mod", EVERY, "68000", "")],
    "icon.library": [("icon.raw", EVERY, "68000", "")],
    "scsi.device": [("scsi-4813.mod", ("A4000",), "68020", "from IDESCSI, for the A4000's IDE port"),
                    ("scsi-4813g.mod", ("A1200", "A2000", "CD32"), "68020", "from IDESCSI, for the port of a TF1230/TF1232, else the one an A600 or A1200 has"),
                    ("scsi-4813g0.mod", ("A2000",), "68000", "from IDESCSI, for the port of an A600")],
    "expansion": [("expansion-z3.mod", ("A4000",), "68020", ""), ("expansion-12.mod", ("A1200", "CD32"), "68020", ""),
                  ("expansion.mod", ("A2000",), "68000", "")],
}
# modules 3.1 does not have, in the order they are put in
NEW = {
    "openkick.boot": [("boot.mod", EVERY, "68000", "starts what the list on the boot disk names")],
    "openkick.noclick": [("noclick.mod", EVERY, "68000", "empty floppy drives do not click")],
    "okicon.library": [("okicon.library", EVERY, "68000", "colour icons; only taken into RAM when one is shown")],
    "openkick.diskretry": [("diskretry.mod", ("A4000",), "68020", "only for a TF4060: starts again when it misses its disk")],
}
SPARE = {"card.resource": "PCMCIA slot", "carddisk.device": "PCMCIA slot", "bonus": "", "scsi.device": "IDE port", "battclock.resource": "clock",
         "battmem.resource": "battery memory", "ramdrive": "RAD:", "mathffp.library": "", "bootmenu": "our romboot has one inside",
         "trackdisk.device": "floppy drives. A Startup-Sequence with \"AddBuffers DF0:\" then asks for the disk DF0: take that line out"}
# the images of a release (tools/release.sh) as a new recipe has them: (module, machines, use or None, packed, place).
# "A500" is the image for an A2000 with a 68000 in it
PRESET = [
    ("layers.library", ("A1200",), None, False, "up"),
    ("ram-handler", ("A4000", "A1200"), None, False, "up"),
    ("ram-handler", ("A2000",), None, False, "down"),
    ("con-handler", ("A4000", "A1200", "A2000"), None, False, "up"),
    ("audio.device", ("A4000", "A2000"), None, False, "up"),
    ("battclock.resource", ("A2000",), None, False, "up"),
    ("ramlib", ("A1200",), None, False, "up"),
    ("misc.resource", ("A4000",), None, False, "down"),
    ("misc.resource", ("A1200", "A500"), None, False, "up"),
    ("cia.resource", ("A1200",), None, False, "up"),
    ("filesystem.resource", ("A2000",), None, False, "up"),
    ("potgo.resource", ("A2000",), None, False, "up"),
    ("wbtask", ("A1200", "A2000"), None, False, "up"),
    ("bootmenu", EVERY, "out", False, None),
    ("card.resource", ("CD32",), "out", False, None),
    ("carddisk.device", ("CD32",), "out", False, None),
]
PACK_TRIED = ("icon.library", "gadtools.library", "workbench.library", "okicon.library", "trackdisk.device")                                  # packed on a real machine
PACK_BOOTED = ("graphics.lib", "layers.library", "console.device", "intuition.library")      # in an emulator only
PACKED_INSIDE = ("scsi-4813.mod", "scsi-4813g.mod", "scsi-4813g0.mod")                  # made by packmod.py: a small loader and the packed driver
# places in modules of ours that look like an address or a jump out of the module and were looked at: pictures, fonts, two halves of instructions, tables of jumps
SEEN = {"exec": 1, "graphics.lib": 6, "romboot": 12, "carddisk.device": 1, "shell": 1}

SIZES = (512, 1024)
FORMATS = {
    "emulator": dict(title="Emulator, or a program that burns .rom files itself", tail=".rom", swap=False, split=False, sizes=SIZES),
    "kicksmash": dict(title="KickSmash: a flash bank, or two merged ones (1 MB)", tail="-kicksmash.rom", swap=False, split=False, sizes=SIZES),
    "softkick": dict(title="SoftKick: started from disk", tail="-softkick.rom", swap=False, split=False, sizes=(512,)),
    "eprom": dict(title="One EPROM: A500, A600, A2000 (27C400, 1 MB: 27C800)", tail=".bin", swap=True, split=False, sizes=SIZES),
    "eproms": dict(title="Two EPROMs, high and low: A1200, A3000, A4000 (27C400)", tail=".bin", swap=True, split=True, sizes=SIZES),
    "cd32": dict(title="One EPROM for a CD32, with its extended ROM (27C800)", tail=".bin", swap=True, split=False, sizes=(1024,)),
    "custom": dict(title="Own choice of size, byte order and halves", tail=".bin", swap=False, split=False, sizes=SIZES),
}
SOCKETS = {"A1200": ("U6A", "U6B"), "A4000": ("U175", "U176")}


def key(name):
    """a module's name without version and machine"""
    return name.split("_", 1)[0]


def need(cpu):
    return list(CPUS).index(cpu)


def sha(d):
    return hashlib.sha256(d).hexdigest()


# ---------------------------------------------------------------- recipes

def recipe_read(path):
    try:
        with open(path, encoding="utf-8") as f:
            r = json.load(f)
        assert r["openkick recipe"] == 1 and r["machine"] in MACHINES
    except (OSError, ValueError, KeyError, TypeError, AssertionError) as e:
        okrom.die("%s is not a recipe this version can read (%s)" % (path, e or "version or machine"))
    r = {"name": os.path.splitext(os.path.basename(path))[0], "cpu": "68020", "modules": [], "outputs": [{"format": "emulator"}], **r}
    here = os.path.dirname(os.path.abspath(path))
    for k in ("rom", "parts"):
        if r.get(k):
            r[k] = os.path.normpath(os.path.join(here, r[k]))
    for m in r["modules"] + r["outputs"]:
        for k in ("file", "low file"):
            if m.get(k):
                m[k] = os.path.normpath(os.path.join(here, m[k]))
    return r


def recipe_write(path, r):
    """paths are written relative to the recipe where they can be"""
    here = os.path.dirname(os.path.abspath(path))

    def near(p):
        try:
            return os.path.relpath(p, here).replace("\\", "/")
        except ValueError:                                      # another drive
            return p.replace("\\", "/")

    def out(o):
        return {k: near(v) if k in ("rom", "parts", "file", "low file") and v else v for k, v in o.items()}

    top = {"openkick recipe": 1}
    for k in ("name", "machine", "cpu", "rom", "parts"):
        if r.get(k):
            top[k] = out({k: r[k]})[k]
    lines = ["  %s: %s" % (json.dumps(k), json.dumps(v)) for k, v in top.items()]
    for k in ("modules", "outputs"):
        lines.append('  "%s": [\n%s\n  ]' % (k, ",\n".join("    " + json.dumps(out(o)) for o in r[k])) if r[k] else '  "%s": []' % k)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("{\n" + ",\n".join(lines) + "\n}\n")


def ours(name, machine, cpu):
    """(file, remark) of our module for this machine, or None"""
    for f, machines, low, remark in OURS.get(name) or NEW.get(name) or ():
        if machine in machines and need(low) <= need(cpu):
            return f, remark
    return None


def recipe_new(machine, cpu="68020"):
    """the image of a release for this machine"""
    mods = [{"name": n, "use": "ours"} for n in [*OURS, *NEW] if ours(n, machine, cpu)]
    for name, machines, use, packed, place in PRESET:
        if machine in machines or ("A500" in machines and machine == "A2000" and need(cpu) == need("68000")):
            m = next((m for m in mods if m["name"] == name), None)
            if m is None:
                m = {"name": name}
                mods.append(m)
            m.update({k: v for k, v in (("use", use), ("packed", packed), ("place", place)) if v})
    pair = "eprom" if machine == "A2000" else "eproms"
    return {"name": "openkick-" + machine.lower(), "machine": machine, "cpu": cpu, "rom": "", "parts": "", "modules": mods,
            "outputs": [{"format": "emulator"}, {"format": pair}]}


# ---------------------------------------------------------------- one image

class Build:
    """a recipe with its files. Every module is a row; what a row says is what ends up in the ROM.

    row: name, use ('3.1', 'ours', 'file', 'out'), packed, place (None, 'up', 'down'), file"""

    def __init__(self, recipe, rom=None, parts=None):
        self.recipe = recipe
        self.machine, self.cpu = recipe["machine"], recipe["cpu"]
        self.parts = parts or recipe.get("parts") or PARTS
        self.rom = rom or recipe.get("rom")
        if not rom and not (self.rom and os.path.isfile(self.rom)):             # a recipe from another machine: look here
            self.rom = self.look_for_rom()
        if self.rom:
            d = kickroms.plain(self.read(self.rom))
            self.known, self.items = okrom.split_rom(d)
        else:                                                   # its modules' names and places are known, and that is enough for ours
            self.known = next(k for k in kickroms.ROMS if k["machine"] == self.machine)
            d, self.items = b"", [[m[0], m[2], b"", []] for m in self.known["mods"]]
        self.base = self.known["base"]
        if self.known["machine"] != self.machine:
            okrom.die("%s is for the %s, the recipe for the %s" % (self.known["title"], MACHINES[self.known["machine"]], MACHINES[self.machine]))
        self.original = d
        self.cache = {}
        self.rows = [dict(name=key(i[1]), use="3.1", packed=False, place=None, file=None, item=i) for i in self.items]
        self.rows += [dict(name=n, use="out", packed=False, place=None, file=None, item=None) for n in NEW if ours(n, self.machine, self.cpu)]
        order = []
        for m in recipe["modules"]:
            try:
                name, use = m["name"], m["use"]
            except (KeyError, TypeError):
                okrom.die("a module in the recipe has no 'name' or 'use'")
            if use not in ("3.1", "ours", "file", "out") or m.get("place") not in (None, "up", "down"):
                okrom.die("%s: 'use' is 3.1, ours, file or out; 'place' is up or down" % name)
            r = self.row(name)
            if r is None:
                if use != "file" and name not in NEW:
                    okrom.die("the %s has no module '%s'; one more needs \"use\": \"file\"" % (self.known["title"], name))
                r = dict(name=name, item=None)
                self.rows.append(r)
            if use == "3.1" and r["item"] is None:
                okrom.die("3.1 has no '%s'" % name)
            r.update(use=use, packed=bool(m.get("packed")), place=m.get("place"), file=m.get("file"))
            order.append(name)
        # new ones go in as the recipe lists them
        new = [r for r in self.rows if r["item"] is None]
        new.sort(key=lambda r: order.index(r["name"]) if r["name"] in order else len(order))
        self.rows = [r for r in self.rows if r["item"] is not None] + new

    @staticmethod
    def read(path):
        try:
            with open(path, "rb") as f:
                return f.read()
        except OSError as e:
            okrom.die("cannot read %s (%s)" % (path, e.strerror))

    def look_for_rom(self):
        d = os.path.join(HOME, "roms")
        want = {k["sha256"] for k in kickroms.ROMS if k["machine"] == self.machine}
        for f in sorted(os.listdir(d)) if os.path.isdir(d) else ():
            p = os.path.join(d, f)
            if os.path.isfile(p) and os.path.getsize(p) in (SIZE, 2 * SIZE) and not self.read(p).startswith(b"AMIROMTYPE1") \
                    and sha(kickroms.plain(self.read(p))) in want:
                return p
        return None

    def row(self, name):
        return next((r for r in self.rows if r["name"] == name), None)

    def to_recipe(self):
        """the rows as a recipe again"""
        mods = []
        for r in self.rows:
            if r["use"] == ("3.1" if r["item"] else "out") and not r["packed"] and not r["place"]:
                continue
            m = {"name": r["name"], "use": r["use"]}
            for k in ("packed", "place", "file"):
                if r.get(k) and (k != "file" or r["use"] == "file"):
                    m[k] = r[k]
            mods.append(m)
        return {**self.recipe, "rom": self.rom, "parts": self.parts, "modules": mods}

    # ---- the code of a row

    def plain_code(self, r, use=None):
        """(code, relocations) before packing"""
        use = use or r["use"]
        if use == "3.1":
            if not self.rom:
                okrom.die("%s: 3.1's is in your own 3.1 ROM only, and there is none here" % r["name"])
            return r["item"][2], r["item"][3]
        if use == "ours":
            hit = ours(r["name"], self.machine, self.cpu)
            if not hit:
                okrom.die("there is no %s of ours for the %s with a %s" % (r["name"], self.machine, self.cpu))
            path = os.path.join(self.parts, hit[0])
        else:
            path = r["file"]
            if not path:
                okrom.die("%s: which file?" % r["name"])
        if not os.path.isfile(path):
            okrom.die("%s: %s is not there. Build it (make), or say where the built modules are (--parts)" % (r["name"], path))
        k = (path, os.path.getmtime(path), os.path.getsize(path))
        if k not in self.cache:
            self.cache[k] = okrom.hunk_read(path)
        return self.cache[k]

    def code(self, r, use=None, packed=None):
        d, rel = self.plain_code(r, use)
        if not (r["packed"] if packed is None else packed):
            return d, rel
        k = (sha(d), tuple(rel))
        if k not in self.cache:
            stub = os.path.join(self.parts, "packed.stub")
            if not os.path.isfile(stub):
                okrom.die("packing needs %s (make)" % stub)
            self.cache[k] = packrom.packed(okrom.hunk_read(stub), d, rel, r["name"])
        return self.cache[k]

    def why_not_packed(self, r, use=None):
        """None if this module can lie packed in the ROM"""
        d, rel = self.plain_code(r, use)
        tags = list(okrom.tags(d, 0))
        if len(tags) != 1:
            return "it has %d ROMTags, the unpacker starts one" % len(tags)
        if tags[0]["flags"] & 2 or not tags[0]["flags"] & 0x85:      # single task; neither at the start nor when it is opened
            return "it is not started by InitResident() once there is memory"
        return None

    # ---- the whole

    def parts_list(self):
        """what okrom.assemble() wants: [[offset, name, code, relocations]], and the rows in the same order"""
        used = [r for r in self.rows if r["use"] != "out"]
        items = [[r["item"][0] if r["item"] else 0, r["item"][1] if r["item"] else r["name"], *self.code(r)] for r in used]
        new = [i[1] for i, r in zip(items, used) if not r["item"]]
        up, down = self.places(items, used)
        if new:
            okrom.place_new(items, new, SIZE, up, down)
        return items, used, up, down

    @staticmethod
    def places(items, used):
        return tuple({i[1] for i, r in zip(items, used) if r["place"] == w} for w in ("up", "down"))

    def halves(self):
        """({row name: 0 or 1}, bytes left in both halves)"""
        items, used, up, down = self.parts_list()
        where = {r["name"]: int(i[1] in up or i[0] >= HALF and i[1] not in down) for i, r in zip(items, used)}
        return where, okrom.room(items, up, down)

    def image(self):
        items, used, up, down = self.parts_list()
        if items[0][0] != 0 or key(items[0][1]) != "exec":
            okrom.die("exec has to be the first module: it brings the ROM's start")
        where, left = self.halves()
        if min(left) < 0:
            okrom.die("it does not fit: " + self.space(left))
        return okrom.assemble(self.base, SIZE, items, up, down, True)

    @staticmethod
    def space(left):
        return ", ".join("%s half: %s bytes %s" % (n, format(abs(x), ","), "free" if x >= 0 else "TOO MANY") for n, x in zip(("lower", "upper"), left))

    def fit(self):
        """move as few modules as possible (up to three) to the other half so that both halves have room -> list of names moved, None if that is impossible"""
        where, left = self.halves()
        if min(left) >= 0:
            return []
        if sum(left) < 0:
            return None
        big = [((len(self.code(r)[0]) + 3) & ~3, r) for r in self.rows if r["use"] != "out" and r["name"] != "exec"]
        big = [(n if where[r["name"]] else -n, r) for n, r in big]              # what moving it does to the upper half

        def good(delta):
            return left[1] + delta >= 0 and left[0] - delta >= 0

        def cost(rs):
            return sum(abs(n) for n, _ in rs)
        best = min(([x] for x in big if good(x[0])), key=cost, default=None)
        if not best:
            pairs = ([x, y] for i, x in enumerate(big) for y in big[:i] if good(x[0] + y[0]))
            best = min(pairs, key=cost, default=None)
        if not best:
            trios = ([x, y, z] for i, x in enumerate(big) for j, y in enumerate(big[:i]) for z in big[:j] if good(x[0] + y[0] + z[0]))
            best = min(trios, key=cost, default=None)
        for _, r in best or ():
            to = "down" if where[r["name"]] else "up"
            natural = r["item"] and (r["item"][0] >= HALF) == (to == "up")
            r["place"] = None if natural else to
        return [r["name"] for _, r in best] if best else None

    # ---- checks

    def check(self, image=None, where=None):
        """[(level, text)], level 'error', 'warning' or 'note'"""
        out = []

        def say(level, text):
            out.append((level, text))
        changed = [r for r in self.rows if r["use"] in ("ours", "file")]
        use = {r["name"]: r["use"] for r in self.rows}
        if use.get("cia.resource") == "ours" and use.get("timer.device") == "3.1":
            say("error", "our cia.resource needs our timer.device: 3.1's does not start with it")
        if use.get("disk.resource") == "ours" and use.get("cia.resource") == "3.1":
            say("error", "our disk.resource needs our cia.resource: with 3.1's no floppy can be read")
        for r in self.rows:
            if r["use"] == "out" and r["item"]:
                if r["name"] in SPARE:
                    say("note", "%s is left out%s" % (r["name"], ": " + SPARE[r["name"]] if SPARE[r["name"]] else ""))
                else:
                    say("error" if r["name"] == "exec" else "warning", "%s is left out: 3.1 is not known to start without it" % r["name"])
            if r["packed"] and r["use"] != "out":
                why = self.why_not_packed(r)
                if why:
                    say("error", "%s cannot lie packed in the ROM: %s" % (r["name"], why))
                elif r["name"] in PACK_BOOTED:
                    say("note", "%s packed: started in an emulator so far, never on a real machine" % r["name"])
                elif r["name"] not in PACK_TRIED:
                    say("warning", "%s packed: nobody has tried that yet. Boot it in an emulator first" % r["name"])
        for r in changed:
            d, rel = self.plain_code(r)
            mine = list(okrom.tags(d, 0))
            if not mine:
                say("error", "%s: no ROMTag, exec would not find it" % r["name"])
            if r["item"]:
                old = [t for t in okrom.tags(*self.lying(r["item"]))]
                for t, u in zip(mine, old):
                    if r["use"] == "ours":                      # its name and time are meant
                        if t["ver"] < u["ver"]:
                            say("warning", "%s: version %d, 3.1's is %d" % (r["name"], t["ver"], u["ver"]))
                        continue
                    if t["name"] != u["name"]:
                        say("error", "%s: calls itself %s, 3.1's is %s" % (r["name"], t["name"], u["name"]))
                    elif t["ver"] < u["ver"]:
                        say("warning", "%s: version %d, 3.1's is %d" % (r["name"], t["ver"], u["ver"]))
                    if (t["pri"], t["flags"] & 7) != (u["pri"], u["flags"] & 7):
                        say("warning", "%s: started at another time than 3.1's (priority %d, 3.1's %d)" % (r["name"], t["pri"], u["pri"]))
            if r["use"] == "ours" and ours(r["name"], self.machine, self.cpu)[0] in PACKED_INSIDE:
                say("note", "%s: the driver inside is packed, so its instructions are not checked here" % r["name"])
                continue
            at = 0x1000000 - HALF                               # anywhere: only the jumps that leave it count here
            hits = list(okrom.suspicious(r["name"], d, rel, at, {o for o, _ in m68klen.walk(d)}, r["use"] == "ours"))
            if r["use"] == "ours" and len(hits) <= SEEN.get(r["name"], 0):
                hits = []
            for text in hits:
                say("warning", "address leaves its module: " + text)
            for o, text in check060.bad(d):
                if check060.surely(text):
                    say("warning", "%s +$%05x: %s, which a 68060 lacks" % (r["name"], o, text))
        if image is None:
            return out
        for p in okrom.problems(image, self.base):
            say("error", p)
        # the same modules in the image as in the recipe, every byte, with its addresses right
        items, used, _, _ = self.parts_list()
        code = {i[1]: i for i in items}
        for off, end, name in where:
            back = bytearray(image[off:end])
            for o in code[name][3]:
                struct.pack_into(">I", back, o, (okrom.be32(back, o) - self.base - off) & 0xFFFFFFFF)
            if bytes(back) != bytes(code[name][2]):
                say("error", "%s is not in the image as it should be" % name)
        # what exec will find
        found = list(okrom.tags(image, self.base))
        for off, end, name in where:
            n = len(list(okrom.tags(code[name][2], 0)))
            m = sum(off <= t["at"] < end for t in found)
            if n != m:
                say("error", "%s: %d ROMTags, in the image %d" % (name, n, m))

        def order(tags, common):
            return [t["name"] for t in sorted(tags, key=lambda t: -t["pri"]) if t["name"] in common and t["flags"] & 5]
        before = list(okrom.tags(self.original, self.base)) if self.rom else []
        both = {t["name"] for t in found} & {t["name"] for t in before}
        a, b = order(before, both), order(found, both)
        late = [y for x, y in zip(a, b) if x != y]
        if late:
            say("note", "modules with the same priority start in another order than in 3.1: " + ", ".join(late))
        left = okrom.room(items, *self.places(items, used))
        say("note", self.space(left))
        return out

    def lying(self, item):
        """a 3.1 module as it lies in the ROM, with its address"""
        off, _, d, _ = item
        return self.original[off:off + len(d)], self.base + off


# ---------------------------------------------------------------- output

def spec(o):
    """an entry of 'outputs' with everything filled in"""
    if o.get("format") not in FORMATS:
        okrom.die("unknown format '%s'. Known: %s" % (o.get("format"), ", ".join(FORMATS)))
    f = FORMATS[o["format"]]
    one = o["format"] == "cd32"                                 # its one chip on 32 bits: all high words, then all low ones
    s = dict(format=o["format"], size=o.get("size", 1024 if one else 512), low=o.get("low", "file" if one else "copy"), joined=one, swap=f["swap"], split=f["split"], twice=o.get("twice", o["format"] == "eproms"))
    s["low file"] = o.get("low file")
    if o["format"] == "custom":
        s["swap"], s["split"] = bool(o.get("swap")), bool(o.get("split"))
    if s["size"] not in f["sizes"]:
        okrom.die("%s: %s KB is not possible, only %s" % (o["format"], s["size"], " or ".join(map(str, f["sizes"]))))
    if s["low"] not in ("copy", "blank", "file"):
        okrom.die("%s: 'low' is copy, blank or file" % o["format"])
    if one and s["low"] != "file":
        okrom.die("cd32: a CD32 needs its own extended ROM (512 KB) in front of the image: choose \"own file\" (in a recipe 'low': 'file' and 'low file')")
    if s["size"] == 1024 or not s["split"]:
        s["twice"] = False
    return s


def lower(s, image):
    """the 512 KB in front of the image in a 1 MB ROM: $E00000-$E7FFFF"""
    if s["low"] == "copy":
        return bytes(image)
    if s["low"] == "blank":
        return b"\xff" * SIZE
    if not s["low file"]:
        okrom.die("1 MB with a lower half of your own: which file ('low file')?")
    d = Build.read(s["low file"])
    if len(d) != SIZE:
        okrom.die("%s has %d bytes, the lower half needs %d" % (s["low file"], len(d), SIZE))
    return d


def produce(s, image):
    """[(suffix, bytes)]"""
    d = bytes(image)
    if s["size"] == 1024:
        d = lower(s, image) + d
    chips = [("", d)]
    if s["split"] or s["joined"]:
        hi, lo = bytearray(len(d) // 2), bytearray(len(d) // 2)
        hi[0::2], hi[1::2], lo[0::2], lo[1::2] = d[0::4], d[1::4], d[2::4], d[3::4]
        chips = [("", bytes(hi + lo))] if s["joined"] else [("-hi", bytes(hi)), ("-lo", bytes(lo))]
    if s["twice"]:
        chips = [(n, c * 2) for n, c in chips]
    if s["swap"]:
        chips = [(n, kickroms.swab(c)) for n, c in chips]
    return chips


def seen(s, chips):
    """The files the other way round: what the CPU reads at $F80000-$FFFFFF and at $E00000-$E7FFFF, word by word through the chips' address and
    data lines. With 512 KB both are the image (that is also how the first of two copies is checked). On purpose not written with anything
    produce() uses."""
    def word(chip, n):
        n %= len(chip) // 2                                     # address lines the chip does not have
        a, b = chip[2 * n], chip[2 * n + 1]
        return b << 8 | a if s["swap"] else a << 8 | b          # a programmer puts the first byte on D0-D7

    def read(at):
        out = []
        for a in range(at, at + SIZE, 2):
            if s["split"]:                                      # 32 bits wide: A2 is the chips' A0; words at 0, 4, 8 on D31-D16
                out.append(word(chips[a >> 1 & 1], (a & 0xFFFFF) >> 2))
            elif s["joined"]:                                   # 32 bits wide out of one chip: A1 of the CPU's side is the chip's highest line
                out.append(word(chips[0], (a & 0xFFFFF) >> 2 | (a >> 1 & 1) << 18))
            else:
                out.append(word(chips[0], (a & 0xFFFFF) >> 1))
        return struct.pack(">%dH" % len(out), *out)
    return read(0xF80000), read(0xE00000)


def file_name(name, s, part):
    tail = FORMATS[s["format"]]["tail"]
    if s["format"] == "eprom":
        name += "-eprom"
    if s["format"] == "cd32":
        return name + "-u6a" + part + tail
    if s["format"] == "custom":
        name += "-custom"
    if s["size"] == 1024:
        name += "-1mb"
    return name + part + tail


def write_all(build, folder, anyway=False, say=print):
    """check, write, read back. Gives back the paths"""
    if not build.recipe["outputs"]:
        okrom.die("nothing to write: choose an output")
    name = build.recipe.get("name") or "openkick"
    if not name or any(c in name for c in '\\/:*?"<>|') or name.startswith("."):
        okrom.die("'%s' cannot be the name of a file" % name)
    image, where = build.image()
    found = build.check(image, where)
    for level, text in found:
        say("%-8s %s" % (level, text))
    if any(x == "error" for x, _ in found):
        okrom.die("nothing written: the checks found errors")
    if any(x == "warning" for x, _ in found) and not anyway:
        okrom.die("nothing written because of the warnings (--anyway writes all the same)")
    todo = []
    for o in build.recipe["outputs"]:
        s = spec(o)
        for part, d in produce(s, image):
            todo.append((os.path.join(folder, file_name(name, s, part)), s, part, d))
    paths = [t[0] for t in todo]
    if len(set(paths)) != len(paths):
        okrom.die("two outputs would have the same file name")
    keep = {os.path.realpath(p) for p in [build.rom] + [o["low file"] for o in build.recipe["outputs"] if o.get("low file")] if p}
    for p in paths:
        if os.path.realpath(p) in keep:
            okrom.die("%s would be overwritten: choose another name or drawer" % p)
    os.makedirs(folder, exist_ok=True)
    text = ["%s: %s, made by RomMaker" % (name, MACHINES[build.machine]),
            "Contains modules of your own Kickstart ROM: not to be handed on." if any(r["use"] == "3.1" for r in build.rows) else "No module of 3.1 is in it.", "",
            "image: checksum $%08x, sha256 %s" % (okrom.be32(image, SIZE - 24), sha(image)), ""]
    done = 0
    while done < len(todo):
        p, s, part, d = todo[done]
        group = [t for t in todo[done:done + 2] if t[1] is s]
        for q, _, _, e in group:
            with open(q, "wb") as f:
                f.write(e)
        high, low = seen(s, [Build.read(t[0]) for t in group])
        if high != bytes(image) or low != (lower(s, image) if s["size"] == 1024 else bytes(image)):
            for t in group:
                os.remove(t[0])
            okrom.die("%s: reading it back gave something else, file deleted" % p)
        for q, _, part, e in group:
            chip = "" if not part else ", %s chip%s" % ({"-hi": "HIGH", "-lo": "LOW"}[part],
                                                       " (%s)" % SOCKETS[build.machine][part == "-lo"] if build.machine in SOCKETS else "")
            line = "%s: %d KB%s%s, CRC32 %08X, sum of bytes %08X" % (os.path.basename(q), len(e) // 1024, chip, ", written twice" if s["twice"] else "", zlib.crc32(e), sum(e))
            text.append(line)
            say("written  " + line)
        done += len(group)
    text += ["", "modules (offset, end, name, whose):"]
    whose = {(r["item"][1] if r["item"] else r["name"]): (r["use"] + (", packed" if r["packed"] else "")) for r in build.rows}
    text += ["%06x %06x %-32s %s" % (off, end, n, whose[n]) for off, end, n in where] + [""] + ["%s: %s" % f for f in found]
    report = os.path.join(folder, name + ".txt")
    with open(report, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(text) + "\n")
    say("read back: every file gives the same image")
    return paths + [report]


# ---------------------------------------------------------------- commands

def show(build, say=print):
    where, left = build.halves()
    say("%-24s %-5s %-6s %-6s %8s %8s %8s" % ("module", "use", "packed", "half", "3.1", "ours", "in ROM"))
    for r in build.rows:
        n31 = len(r["item"][2]) if r["item"] and build.rom else ""
        try:
            mine = len(build.plain_code(r, "ours")[0]) if ours(r["name"], build.machine, build.cpu) else ""
        except SystemExit:
            mine = "missing"
        now = len(build.code(r)[0]) if r["use"] != "out" else ""
        say("%-24s %-5s %-6s %-6s %8s %8s %8s" % (r["name"], r["use"], "yes" if r["packed"] else "", ("lower", "upper")[where[r["name"]]] if r["name"] in where else "",
                                                  n31, mine, now))
    say(build.space(left))
    return left


def main(argv):
    opt, args = {}, []
    it = iter(argv)
    for a in it:
        if a in ("--rom", "--parts"):
            opt[a[2:]] = next(it, None) or sys.exit(a + " needs a path")
        elif a in ("--anyway", "--all"):
            opt[a[2:]] = True
        elif a in ("-h", "--help"):
            sys.exit(__doc__)
        elif a.startswith("-"):
            sys.exit("unknown option " + a)
        else:
            args.append(a)
    if not args or args[0] not in ("new", "show", "make", "formats"):
        if len(args) > 1:
            sys.exit(__doc__)
        if not args and not opt.get("all") and not opt.get("rom"):
            import rommaker_simple
            return rommaker_simple.main(opt.get("parts"))
        import rommaker_gui
        return rommaker_gui.main(args[0] if args else None, opt.get("rom"), opt.get("parts"))
    cmd, args = args[0], args[1:]
    if len(args) != {"new": 2, "show": 1, "make": 2, "formats": 0}[cmd]:
        sys.exit(__doc__)
    if cmd == "formats":
        for n, f in FORMATS.items():
            print("%-10s %-58s %s KB" % (n, f["title"], " or ".join(map(str, f["sizes"]))))
        return 0
    if cmd == "new":
        machine = {"A500": "A2000", "A600": "A2000"}.get(args[0].upper(), args[0].upper())
        if machine not in MACHINES:
            sys.exit("machines: A4000, A1200, CD32, A2000 (A500, A600)")
        if os.path.exists(args[1]):
            sys.exit(args[1] + " is there already")
        b = Build(recipe_new(machine), opt.get("rom"), opt.get("parts"))
        moved = b.fit()
        if moved is None:
            b.row("icon.library")["packed"] = True
            print("icon.library packed, so that it fits")
            moved = b.fit()
        if moved is None:
            print("not everything fits: pack modules or leave some out")
        elif moved:
            print("to the other half, so that it fits: " + ", ".join(moved))
        recipe_write(args[1], b.to_recipe())
        show(b)
        return 0
    b = Build(recipe_read(args[0]), opt.get("rom"), opt.get("parts"))
    if cmd == "show":
        left = show(b)
        found = b.check(*b.image()) if min(left) >= 0 else b.check()
        for level, text in found:
            print("%-8s %s" % (level, text))
        return 10 if min(left) < 0 or any(x == "error" for x, _ in found) else 0
    write_all(b, args[1], opt.get("anyway"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
