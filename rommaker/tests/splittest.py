#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""splittest.py DRAWER [DRAWER ...] - romsplit.py on every ROM image in these drawers, no emulator:
- the parts together are the image; the files of 'split' built by okrom.py are the image, but for its end where a ROM has another one;
- an image nothing was changed in is written as it was; every way of writing it is recognised again when opened;
- modules moved together and moved apart again hold the same; taking one out and putting its own file back gives the image again;
- damaged files are refused or taken apart, never a crash."""
import os
import random
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
import romsplit as rs

bad, count = [], {"ROMs": 0, "modules": 0, "moved": 0, "swapped": 0, "damaged": 0}


def expect(what, ok):
    if not ok:
        bad.append(what)
        print("WRONG " + what)


def test(path, rom, tmp, rnd):
    name = os.path.basename(path)
    for p in rom.parts:
        base, d = p["base"], p["data"]
        expect(name + ": parts", rs.rebuild(p) == d)
        e = rs.Edit(p)
        expect(name + ": unchanged", e.build()[0] == d)
        real = [m for m in p["modules"] if m["tags"]]
        count["modules"] += len(real)
        if not base:
            continue
        # one module as a file, taken out, put back
        m = rnd.choice(real[1:] or real)
        f = os.path.join(tmp, "one")
        rs.save_module(p, m, f)
        code, rel = rs.load_module(f)
        expect("%s: %s from its file" % (name, m["name"]), (code[:m["end"] - m["start"]], rel) == (rs.loose(p, m), m["rel"]))
        if m["start"]:
            item = next(i for i in e.items if i["at"] == m["start"])
            e.replace(item, f)
            expect("%s: %s taken out and put back" % (name, m["name"]), e.build()[0] == d or p["problems"])
            count["swapped"] += 1
        # one left out, the others together: each must be found again, the same as before
        e.reset()
        droppable = [i for i in e.items if i["tags"] and i["at"]]
        if droppable:
            gone = rnd.choice(droppable)
            e.remove(gone)
            try:
                x, spots, _ = e.build(close=True)
            except rs.RomError as err:
                expect("%s: moving: %s" % (name, err), "in front of the data" in str(err))
                continue
            ok = True
            for s, end, i in spots:
                back = bytearray(x[s:end])
                for o in i["rel"]:
                    rs.struct.pack_into(">I", back, o, (rs.be32(back, o) - base - s) & 0xFFFFFFFF)
                ok &= bytes(back) == i["code"] or i["name"] == "footer"
                count["moved"] += i["at"] != s
            expect(name + ": moved together", ok)
            if rs.be32(d, len(d) - 20) == len(d):
                expect(name + ": check sum", rs.be32(x, len(x) - 24) == rs.okrom.checksum(x))


def ways(rom, tmp):
    d = rom.image
    if len(d) % 4 or rs.once(d) != d:
        return
    for way in rs.WAYS:
        for twice in (False, True):
            f = os.path.join(tmp, "image.rom")
            files = rs.save_image(d, f, way, twice)
            got = rs.load(files[0])[0]
            expect("%s: %s%s opened again" % (os.path.basename(rom.path), way, " twice" if twice else ""), got == d)
            for x in files:
                os.remove(x)


def main(drawers):
    rnd = random.Random(1)
    seen = set()
    with tempfile.TemporaryDirectory() as tmp:
        roms = []
        for top in drawers:
            for folder, _, files in os.walk(top):
                for f in sorted(files):
                    if f.lower().endswith((".rom", ".bin", ".143")):
                        p = os.path.join(folder, f)
                        try:
                            r = rs.Rom(p)
                        except rs.RomError:
                            continue
                        if r.image not in seen:
                            seen.add(r.image)
                            roms.append((p, r))
        for p, r in roms:
            count["ROMs"] += 1
            test(p, r, tmp, rnd)
            if r.parts[0]["base"]:
                ways(r, tmp)
        # split and build with okrom.py
        for p, r in roms[::4]:
            q = r.parts[0]
            if len(r.parts) == 1 and q["base"] and rs.be32(q["data"], len(q["data"]) - 20) == len(q["data"]) and not q["problems"]:
                out = os.path.join(tmp, "split%d" % len(os.listdir(tmp)))
                rs.write(r, out)
                base, size, mods = rs.okrom.layout_read(os.path.join(out, "layout.txt"))
                d = bytearray(b"\xff" * size)
                for off, _, f in mods:
                    code, rel = rs.okrom.hunk_read(f)
                    code = rs.place(code, rel, base + off)
                    d[off:off + len(code)] = code
                same = [i for i in range(0, size - 24, 4) if d[i:i + 4] != q["data"][i:i + 4] and i // 4 != size // 8 and i // 4 != size // 8 + 1]
                expect("%s: split and put together: %d longs differ" % (os.path.basename(p), len(same)), not same)
        # an IDE driver, OS 3.2's own: refused by the A3000's ROMs, by no other
        disk = next(((q, m) for _, r in roms for q in r.parts for m in q["modules"] for t in m["tags"] if t["name"] == "scsi.device" and t["id"].startswith("IDE_")), None)
        if disk:
            f = os.path.join(tmp, "ide.device")
            rs.save_module(*disk, f)
            for p, r in roms:
                for q in r.parts:
                    names = [t["name"].lower() for m in q["modules"] for t in m["tags"]]
                    if "scsi.device" not in names or "exec.library" not in names:
                        continue
                    e = rs.Edit(q)
                    try:
                        e.replace(next(i for i in e.items if any(t["name"] == "scsi.device" for t in i["tags"])), f)
                        refused = False
                    except rs.RomError as x:
                        refused = "Amiga with SCSI" in str(x)
                    expect("%s: IDE driver %s" % (os.path.basename(p), "refused" if refused else "taken"), refused == ("a3000" in os.path.basename(p).lower() or "Amiga 3000" in p))
                    count["with an IDE driver"] = count.get("with an IDE driver", 0) + 1
                    count["refused it"] = count.get("refused it", 0) + refused
        # damage
        for n in range(150):
            p, r = rnd.choice(roms)
            d = bytearray(r.image)
            for _ in range(rnd.choice((1, 50, 3000))):
                d[rnd.randrange(len(d))] = rnd.randrange(256)
            if rnd.random() < .3:
                d = d[:rnd.randrange(8192, len(d) + 1)]
            f = os.path.join(tmp, "damaged.rom")
            open(f, "wb").write(d)
            try:
                x = rs.Rom(f)
                expect("damaged %s: parts" % os.path.basename(p), all(rs.rebuild(q) == q["data"] for q in x.parts))
            except rs.RomError:
                pass
            count["damaged"] += 1
    print(", ".join("%d %s" % (n, k) for k, n in count.items()))
    print("%d wrong" % len(bad))
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]) if len(sys.argv) > 1 else __doc__)
