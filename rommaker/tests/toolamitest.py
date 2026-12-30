#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""toolamitest.py PROGRAM DRAWER [DRAWER ...] - the Amiga's RomTool against romsplit.py on every ROM in these drawers: the same list with and without the
table, the same module files, the same ROM after taking out, putting in and moving together, the same comparison; damaged files: the same answer, never a
crash. PROGRAM: out/romtool-pc (built with the compiler's memory checks), or out/RomTool with vamos (environment variable VAMOS = its path, fewer ROMs).
Under Linux or WSL; about a minute."""
import concurrent.futures as cf
import os
import random
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
import romsplit as rs

prog, drawers = os.path.abspath(sys.argv[1]), sys.argv[2:]
VAMOS = os.environ.get("VAMOS")
tmp = tempfile.mkdtemp(prefix="toolami")


def ami(cwd, *args):
    if VAMOS:
        cmd = [VAMOS, "-q", "-s", "16", "-m", "8192", "-V", "work:" + cwd, "--cwd", "work:", prog]
    else:
        cmd = [prog]
    p = subprocess.run(cmd + [str(a) for a in args], cwd=cwd, env={**os.environ, "HOME": cwd}, stdin=subprocess.DEVNULL, capture_output=True, timeout=900)
    return p.returncode, (p.stdout + p.stderr).decode("latin1")


def pc(path, known=True, second=None):
    """what 'show' says, or the error"""
    try:
        rom = rs.Rom(path, second, known)
    except rs.RomError as e:
        return None, str(e).replace("into the same folder", "into the same drawer")
    out = ["  " + x for x in rom.did]
    for p in rom.parts:
        out.append(p["title"])
        out += ["  " + x for x in p["problems"]]
        for m in p["modules"]:
            out.append("  %06x-%06x %7d  %-28s %-8s %-10s %4d addresses" % (m["start"], m["end"], m["end"] - m["start"], m["name"][:28], rs.version(m) if m["tags"] else "",
                       m["sure"] if m["tags"] else "", len(m["rel"])))
    return rom, "\n".join(out) + "\n"


def differ(a, b):
    x, y = a.splitlines() + [""] * 400, b.splitlines() + [""] * 400
    return next(("PC:    %s\nAmiga: %s" % (i, j) for i, j in zip(x, y) if i != j), "the same")


def said(rc, out, want):
    """the program's answer against the PC's"""
    return out == want if rc == 0 else out == "RomTool: %s\n" % want


def tree(d):
    return {os.path.relpath(os.path.join(a, f), d): open(os.path.join(a, f), "rb").read() for a, _, l in os.walk(d) for f in l}


def one(job):
    n, path, everything = job
    cwd = os.path.join(tmp, "j%d" % n)
    os.makedirs(cwd)
    shutil.copy(path, os.path.join(cwd, "in.rom"))
    key = next((os.path.join(os.path.dirname(path), f) for f in os.listdir(os.path.dirname(path)) if f.lower() == "rom.key"), None)
    if key:
        shutil.copy(key, os.path.join(cwd, "rom.key"))
    f, bad, rnd = os.path.join(cwd, "in.rom"), [], random.Random(n)
    name = os.path.basename(path)

    def expect(what, ok, more=""):
        if not ok:
            bad.append("%s: %s\n%s" % (name, what, more))
    rom, want = pc(f)
    rc, out = ami(cwd, "in.rom", "SHOW")
    expect("list", said(rc, out, want), differ(want, out))
    if not rom or rc:
        shutil.rmtree(cwd)
        return bad, 0
    want = pc(f, False)[1]
    rc, out = ami(cwd, "in.rom", "SHOW", "UNKNOWN")
    expect("list without the table", said(rc, out, want), differ(want, out))
    mods = sum(len(p["modules"]) for p in rom.parts)
    if everything:
        rs.write(rom, os.path.join(cwd, "a"))
        rc, out = ami(cwd, "in.rom", "SPLIT", "b")
        a, b = tree(os.path.join(cwd, "a")), tree(os.path.join(cwd, "b"))
        expect("module files", a == b, str([k for k in sorted(set(a) | set(b)) if a.get(k) != b.get(k)]))
        # out with one, its file in again, somewhere else, everything together; for all ways of writing
        for way in rs.WAYS:
            twice, close = rnd.random() < .5, rnd.random() < .5
            edits = [rs.Edit(p) for p in rom.parts]
            real = [(e, i) for e in edits for i in e.items if i["tags"]]
            how = rnd.choice(("REMOVE", "REPLACE", "ADD"))
            names = [i["name"].lower() for _, i in real]
            e, i = rnd.choice(real)
            if names.count(i["name"].lower()) > 1 or how == "REPLACE" and i["name"].startswith("module_"):       # which one is meant is said by its name
                continue
            file = os.path.join(cwd, "module")
            rs.okrom.hunk_write(file, i["code"], i["rel"])
            args = [how, i["name"] if how == "REMOVE" else "module"]
            try:
                if how == "REMOVE":
                    e.remove(i)
                elif how == "REPLACE":
                    e.replace(i, file)
                else:
                    edits[-1].add(file)
                d, end, warn = b"", 0, []
                for x in edits:
                    d += rom.image[end:x.p["start"]]
                    end = x.p["end"]
                    y, _, w = x.build(close and x.changed)
                    d += y
                    warn += w
                files = rs.save_image(d + rom.image[end:], os.path.join(cwd, "x.bin"), way, twice)
                want = "".join(w + "\n" for w in warn) + "written and read back: %s\n" % ", ".join(map(os.path.basename, files))
            except rs.RomError as err:
                files, want = [], str(err)
            made = {os.path.basename(x): open(x, "rb").read() for x in files}
            for x in files:
                os.remove(x)
            rc, out = ami(cwd, "in.rom", *args, *(["TOGETHER"] if close else []), "SAVE", "x.bin", "FOR", way, *(["TWICE"] if twice else []))
            got = {x: open(os.path.join(cwd, x), "rb").read() for x in ("x.bin", "x-hi.bin", "x-lo.bin") if os.path.exists(os.path.join(cwd, x))}
            what = "%s %s %s%s%s" % (how, i["name"], way, " together" * close, " twice" * twice)
            expect(what, said(rc, out, want) and got == made, differ(want, out) + str([sorted(got), sorted(made)]))
            if made and got == made and how != "ADD":           # and what was written can be read again, one file of two finds the other
                rc, out = ami(cwd, sorted(got)[0], "SHOW")
                want = pc(os.path.join(cwd, sorted(got)[0]))[1]
                expect(what + ", opened again", said(rc, out, want), differ(want, out))
            for x in list(got) + list(made):
                if os.path.exists(os.path.join(cwd, x)):
                    os.remove(os.path.join(cwd, x))
    shutil.rmtree(cwd)
    return bad, mods


def compare(job):
    n, a, b = job
    cwd = os.path.join(tmp, "c%d" % n)
    os.makedirs(cwd)
    for x, f in ((a, "a.rom"), (b, "b.rom")):
        open(os.path.join(cwd, f), "wb").write(rs.load(x)[0])
    want = "".join("  %-28s %-8s %-8s %s\n" % (n[:28], x, y, t) for n, x, y, t in rs.compare(rs.Rom(os.path.join(cwd, "a.rom")), rs.Rom(os.path.join(cwd, "b.rom"))))
    rc, out = ami(cwd, "a.rom", "COMPARE", "b.rom")
    shutil.rmtree(cwd)
    return [] if out == want else ["%s with %s\n%s" % (a, b, differ(want, out))], 0


def ide(job):
    """an IDE driver into every ROM: put in or refused, with the same words"""
    n, path, file = job
    cwd = os.path.join(tmp, "i%d" % n)
    os.makedirs(cwd)
    open(os.path.join(cwd, "in.rom"), "wb").write(rs.load(path)[0])
    shutil.copy(file, os.path.join(cwd, "module"))
    rom = rs.Rom(os.path.join(cwd, "in.rom"))
    try:
        rs.Edit(rom.parts[-1]).add(os.path.join(cwd, "module"))
        want = ""
    except rs.RomError as e:
        want = "RomTool: %s\n" % e
    rc, out = ami(cwd, "in.rom", "ADD", "module", "SAVE", "x.rom")
    shutil.rmtree(cwd)
    return [] if (rc and out == want if want else "Amiga with SCSI" not in out) else ["%s, IDE driver\n%s" % (path, differ(want, out))], 0


def damaged(job):
    n, path = job
    rnd = random.Random(n)
    d = bytearray(rs.load(path)[0]) if n % 3 else bytearray(open(path, "rb").read())
    for _ in range(rnd.choice((1, 50, 3000))):
        i = rnd.randrange(len(d) - 4)
        d[i:i + 4] = rnd.choice((rnd.randbytes(4), b"\xff\xff\xff\xff", b"\0\0\0\0", b"\x4a\xfc\0\xf8", d[i:i + 1] * 4))
    if rnd.random() < .3:
        d = d[:rnd.randrange(8192, len(d) + 1)]
    q = os.path.join(tmp, "d%d.rom" % n)
    open(q, "wb").write(d)
    r = one((100000 + n, q, False))
    os.remove(q)
    return r


def bad_module(job):
    n, path, base = job
    rnd = random.Random(n)
    d = bytearray(open(path, "rb").read())
    for _ in range(rnd.choice((1, 1, 3))):
        i = rnd.randrange(min(len(d), 60) if rnd.random() < .6 else len(d))
        how = rnd.randrange(4)
        if how == 0:
            d[i] = rnd.randrange(256)
        elif how == 1:
            del d[i:i + rnd.randrange(1, 40)]
        elif how == 2:
            d[i:i] = d[i:i + rnd.randrange(1, 400)]
        else:
            d[i:i + 4] = rnd.choice((b"\xff\xff\xff\xff", b"\x7f\xff\xff\xff", b"\0\0\0\0", b"\x3f\xff\xff\xfc", b"\0\0\3\xeb"))
    cwd = os.path.join(tmp, "m%d" % n)
    os.makedirs(cwd)
    open(os.path.join(cwd, "module"), "wb").write(d)
    e = rs.Edit(base.parts[-1])
    try:
        e.add(os.path.join(cwd, "module"))
        want = "ok"
    except rs.RomError:
        want = "refused"
    except Exception as x:                                      # a fault of the PC program's
        return ["damaged module %d: PC: %r" % (n, x)], 0
    rc, out = ami(cwd, base.path, "ADD", "module", "TOGETHER", "SAVE", "x.rom")
    shutil.rmtree(cwd)
    fine = rc in (0, 20) and "Sanitizer" not in out and "runtime error" not in out and (want == "ok" or rc == 20)
    return [] if fine else ["damaged module %d (PC: %s): %s" % (n, want, out[:1500])], 0


def main():
    seen, roms, good = set(), [], []
    for top in drawers:
        for folder, _, files in os.walk(top):
            for f in sorted(files):
                if f.lower().endswith((".rom", ".bin", ".143")):
                    p = os.path.join(folder, f)
                    try:
                        r = rs.load(p)[0]
                        fine = not open(p, "rb").read(11) == b"AMIROMTYPE1"
                    except rs.RomError:
                        r, fine = f, False
                    if r not in seen:
                        seen.add(r)
                        roms.append(p)
                        good += [p] * fine
    n = 5 if VAMOS else 1
    jobs = [(one, (i, p, True)) for i, p in enumerate(roms) if i % n == 0]
    if not VAMOS:
        rnd = random.Random(1)
        jobs += [(compare, (i, *rnd.sample(good, 2))) for i in range(20)]
        jobs += [(damaged, (i, rnd.choice(good))) for i in range(150)]
        base = next(r for r in (rs.Rom(p) for p in good if os.path.getsize(p) == 1 << 19) if r.parts[-1]["base"] and len(r.parts) == 1)
        m = min((m for m in base.parts[0]["modules"] if m["tags"] and len(m["rel"]) > 5), key=lambda m: m["end"] - m["start"])
        f = os.path.join(tmp, "good")
        rs.save_module(base.parts[0], m, f)
        base.path = os.path.abspath(base.path)
        jobs += [(bad_module, (i, f, base)) for i in range(200)]
    driver = next(((q, m) for p in good for q in rs.Rom(p).parts for m in q["modules"] for t in m["tags"] if t["name"] == "scsi.device" and t["id"].startswith("IDE_")), None)
    if driver:
        f = os.path.join(tmp, "ide.device")
        rs.save_module(*driver, f)
        jobs += [(ide, (i, p, f)) for i, p in enumerate(good) if i % n == 0]
    bad = mods = 0
    with cf.ProcessPoolExecutor(8) as ex:
        for b, m in ex.map(run, jobs, chunksize=4):
            for x in b:
                bad += 1
                if bad <= 12:
                    print("WRONG " + x[:2500])
            mods += m
    print("%d ROMs, %d pieces, %d jobs" % (sum(j[0] is one for j in jobs), mods, len(jobs)))
    print("%d wrong" % bad)
    shutil.rmtree(tmp, ignore_errors=True)
    return bool(bad)


def run(j):
    try:
        return j[0](j[1])
    except Exception as e:
        return ["%s %s: %r" % (j[0].__name__, j[1][:2], e)], 0


if __name__ == "__main__":
    sys.exit(main() if len(sys.argv) > 2 else __doc__)
