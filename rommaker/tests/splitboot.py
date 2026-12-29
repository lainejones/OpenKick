#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""splitboot.py A4000.rom [SEED] - the proof that a ROM nobody knows is taken apart right: it is split without the table, every module but the first
is put at another address, and the result is started in Copperline next to the original (tests/boottest.py: same libraries, devices,
resources, tasks and commands). Two emulators."""
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, ".."), os.path.join(HERE, "..", "..", "tests")]
import romsplit as rs


def shuffled(rom, rnd):
    """the modules between what has to stay (the first, the jump in the middle, the end) in another order"""
    p = rom.parts[0]
    e = rs.Edit(p)
    first = p["modules"][0]["name"]
    walls = sorted([(0, 0)] + [(i["at"], i["at"] + len(i["code"])) for i in e.items if i["fixed"] or i["name"] == first] + [(len(p["data"]),) * 2])
    for (_, a), (b, _) in zip(walls, walls[1:]):
        mods = [i for i in e.items if not i["fixed"] and i["name"] != first and a <= i["at"] < b]
        rnd.shuffle(mods)
        pos = a + 3 & ~3
        for i in mods:
            i["old"], i["at"], i["state"] = i["at"], pos, "moved"
            pos = pos + len(i["code"]) + 3 & ~3
        if pos > b + 3:
            raise SystemExit("the modules need $%X, there is room up to $%X" % (pos, b))
    return e, sum(i.get("old", i["at"]) != i["at"] for i in e.items)


def main(path, seed=1):
    import boottest as bt
    rom = rs.Rom(path, known=False)
    e, moved = shuffled(rom, random.Random(int(seed)))
    d = e.build()[0]
    mods = [i for i in e.items if i["tags"]]
    print("%s, taken as unknown: %d of %d modules moved, %d addresses adjusted, %d borders not sure" % (
        os.path.basename(path), moved, len(mods), sum(len(i["rel"]) for i in mods), sum(i["sure"] == rs.UNSURE for i in mods)))
    out = os.path.join(bt.OUT, "splitboot")
    os.makedirs(out, exist_ok=True)
    name = os.path.splitext(os.path.basename(path))[0].replace(" ", "_")
    files = [os.path.join(out, name + x) for x in ("-original.rom", "-shuffled.rom")]
    for f, x in zip(files, (rom.image, d)):
        open(f, "wb").write(x)
    bt.LANES = 2
    sys.argv[1:] = files
    return bt.main()


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:3]) if len(sys.argv) > 1 else __doc__)
