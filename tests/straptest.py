#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""the start of the machine beside 3.1: python tests/straptest.py ROM SCENE ... ; each scene a machine of its own, what it said on the serial port in out/strap/ROM-SCENE.txt, its picture as .png"""
import concurrent.futures as cf, os, struct, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
OUT = os.path.join(b.OUT, "strap")


def disk(name, block, sum_=True, kind=b"DOS\0"):
    """an 880 KB disk with this boot block"""
    d = bytearray(901120)
    d[:len(block)] = block
    d[:4] = kind
    if sum_:
        d[4:8] = bytes(4)
        s = 0
        for x in struct.unpack(">256I", d[:1024]):
            s += x
            s = (s & 0xffffffff) + (s >> 32)
        d[4:8] = struct.pack(">I", ~s & 0xffffffff)
    p = os.path.join(OUT, name + ".adf")
    open(p, "wb").write(d)
    return p.replace("\\", "/")


def say(n):
    n = 2 if os.environ.get("DUMP") else n
    return open(os.path.join(OUT, "s%d.bin" % n), "rb").read()


def fl(*drives):
    s = "[floppy]\ndrives = %d\n" % max(1, len(drives))
    for i, p in enumerate(drives):
        if p:
            s += '\n[floppy.df%d]\npath = "%s"\nwrite_protected = true\n' % (i, p)
    return s + "\n[memory]"


BOTH = ["--click-after", "0.05", "left", "9000", "--click-after", "0.05", "right", "9000"]


def menu(*xy, start=11):
    """both buttons, then a click on each place of the picture"""
    a = list(BOTH)
    for i, (x, y) in enumerate(xy):
        a += ["--mouse-to-after", str(start + 3 * i), str(x), str(y), "--click-after", str(start + 1.5 + 3 * i), "left", "150"]
    return a


# places in 3.1's menu, as in the picture
BOOT, NOSS, BOPT, DOPT, USE, CANCEL = (190, 393), (524, 393), (358, 151), (358, 191), (134, 393), (566, 393)


def keys(*k, start=10):
    """our menu: both buttons, then keys"""
    a = list(BOTH)
    for i, x in enumerate(k):
        a += ["--key-after", str(start + 1.5 * i), x, "100"]
    return a




def at(x, y):
    """a place on our menu's screen, as in the picture"""
    return 16 + int(x * 1.072), 72 + 2 * y


ROW = [at(80, 76 + 10 * i) for i in range(4)]
ONOFF = [at(570, 76 + 10 * i) for i in range(4)]
# our menu: the same names as 3.1's with o- in front, by mouse; k- by keyboard
OURS = {"boot": (0, menu(at(60, 184), start=10)), "noss": (0, menu(at(60, 166), at(60, 184), start=10)), "df0": (6, menu(ROW[1], at(60, 184), start=10)), "hd": (0, menu(ROW[1], at(60, 184), start=10)),
        "off": (0, menu(ONOFF[2], at(60, 184), start=10)), "cancel": (0, menu(ONOFF[2], at(380, 184), at(60, 184), start=10)), "cache": (0, menu(at(260, 166), at(60, 184), start=10)),
        "ntsc": (0, menu(at(380, 166), at(60, 184), start=10)), "ecs": (0, menu(at(500, 166), at(60, 184), start=10)), "ocs": (0, menu(at(500, 166), at(500, 166), at(60, 184), start=10))}
KEYS = {"boot": (0, keys("return")), "noss": (0, keys("s", "return")), "df0": (6, keys("down", "return")), "hd": (0, keys("down", "return")), "off": (0, keys("space", "return")), "cache": (0, keys("c", "return")), "ntsc": (0, keys("p", "return")), "ecs": (0, keys("g", "return")),
        "ocs": (0, keys("g", "g", "return")), "cancel": (0, keys("s", "c", "g", "p", "u", "return"))}
# scene: (floppies, hard disk priority or None, seconds, more arguments)
SC = {
    "nothing": (lambda: [None], None, 17.5, []),
    "good": (lambda: [disk("good", say(0))], None, 20, []),
    "answer1": (lambda: [disk("answer1", say(1))], None, 25, []),
    "badsum": (lambda: [disk("badsum", say(0), False)], None, 20, []),
    "notdos": (lambda: [disk("notdos", say(0), True, b"XXXX")], None, 20, []),
    "kick": (lambda: [disk("kick", say(0), True, b"KICK")], None, 20, []),
    "dos7": (lambda: [disk("dos7", say(0), True, b"DOS\7")], None, 20, []),
    "dosx": (lambda: [disk("dosx", say(0), True, b"DOSx")], None, 20, []),
    "df1": (lambda: [None, disk("df1", say(0))], None, 20, []),
    "df3": (lambda: [None, None, None, disk("df3", say(0))], None, 20, []),
    "late0": (lambda: [None, None], None, 30, lambda: ["--insert-disk-after", "14", "0", disk("late0", say(0))]),
    "late1": (lambda: [None, None], None, 30, lambda: ["--insert-disk-after", "14", "1", disk("late1", say(0))]),
    "badthen": (lambda: [disk("badthen0", say(0), False)], None, 40, lambda: ["--eject-disk-after", "14", "0", "--insert-disk-after", "18", "0", disk("badthen", say(0))]),
    "one-then": (lambda: [disk("one-then0", say(1))], None, 40, lambda: ["--eject-disk-after", "16", "0", "--insert-disk-after", "20", "0", disk("one-then", say(0))]),
    "badhd": (lambda: [disk("badhd", say(0), False)], 0, 30, []),
    "hdfirst": (lambda: [disk("hdfirst", say(0))], 6, 30, []),
    "hdonly": (lambda: [None], 6, 30, []),
    "hd8": (lambda: [None], 6, 1.2, []), "hd9": (lambda: [None], 6, 1.5, []), "hd10": (lambda: [None], 6, 1.8, []), "hd11": (lambda: [None], 6, 2.1, []),
    "same5": (lambda: [disk("same5", say(0))], 5, 30, []),
    "flfirst": (lambda: [disk("flfirst", say(0))], 0, 30, []),
    "menu": (lambda: [None], 6, 9, BOTH),
    "m-boot": (lambda: [disk("m-boot", say(0))], 0, 30, menu(BOOT)),
    "m-noss": (lambda: [disk("m-noss", say(0))], 0, 30, menu(NOSS)),
    "m-df0": (lambda: [disk("m-df0", say(0))], 6, 36, menu(BOPT, (60, 123), USE, BOOT)),
    "m-hd": (lambda: [disk("m-hd", say(0))], 0, 36, menu(BOPT, (60, 123), USE, BOOT)),
    "m-off": (lambda: [disk("m-off", say(0))], 0, 36, menu(BOPT, (178, 141), USE, BOOT)),
    "m-nodf": (lambda: [None], 6, 30, menu(BOPT, (178, 123), USE, BOOT)),
    "m-cancel": (lambda: [disk("m-cancel", say(0))], 0, 36, menu(BOPT, (178, 141), CANCEL, BOOT)),
    "m-cache": (lambda: [disk("m-cache", say(0))], 0, 36, menu(BOPT, (276, 327), USE, BOOT)),
    "m-ntsc": (lambda: [disk("m-ntsc", say(0))], 0, 36, menu(DOPT, (232, 173), USE, BOOT)),
    "m-ocs": (lambda: [disk("m-ocs", say(0))], 0, 36, menu(DOPT, (403, 173), USE, BOOT)),
    "m-ecs": (lambda: [disk("m-ecs", say(0))], 0, 36, menu(DOPT, (403, 199), USE, BOOT)),
}
for q, t in (("o-", OURS), ("k-", KEYS)):
    for n, (pri, a) in t.items():
        SC[q + n] = (lambda n=q + n: [disk(n, say(0))], pri, 36, a)
for n, x, y in ("plain", (), ()), ("ntsc", (DOPT, (232, 173), USE), ("p",)), ("ecs", (DOPT, (403, 199), USE), ("g",)), ("ocs", (DOPT, (403, 173), USE), ("g", "g")):
    SC["m-wb" + n] = (lambda: [None], 6, 34, menu(*x, BOOT))
    SC["k-wb" + n] = (lambda: [None], 6, 34, keys(*y, "return"))
SC["boards"] = (lambda: [None], 6, 12, keys("b", start=8))
SC["pointer"] = (lambda: [None], 6, 14, menu(at(260, 166), start=8))
SC["ntscmenu"] = (lambda: [None], 6, 14, keys("p", start=8))


def one(rom, scene):
    f, pri, sec, args = SC[scene]
    m = [("[memory]", fl(*f()))]
    if pri is None:
        m += [("bootpri = 6", "bootpri = -128")]
    else:
        m += [("bootpri = 6", "bootpri = %d" % pri)]
    how = {}
    if os.environ.get("MODEL"):
        model, cpu = os.environ["MODEL"].split()
        how = dict(cpu=cpu, fpu=False)
        m += [('profile = "A4000"', 'profile = "%s"' % model), ('motherboard = "8M"\n', "")]
    name = os.path.splitext(os.path.basename(rom))[0]
    b.boot(rom, "strap-%s-%s" % (name, scene), 'Test:chiprev >Test:up.txt\nEcho "started sp of the Workbench" >>Test:up.txt\n', [os.path.join(b.OUT, "chiprev")], sec, args=["--serial", "stdout", *(args() if callable(args) else args)], machine=m, done=("../emulator.log", "started sp"), limit=100, **how)
    lane = os.path.join(b.OUT, "boot", "strap-%s-%s" % (name, scene))
    s = open(lane + "/emulator.log").read()
    s = "\n".join(x for x in s.replace("\r", "").split("\n") if x and not x.startswith("[") and "INFO" not in x and "WARN" not in x)
    if os.path.exists(lane + "/test/up.txt"):
        s += "\nWorkbench disk started\n" + open(lane + "/test/up.txt").read()
    open(os.path.join(OUT, "%s-%s.txt" % (name, scene)), "w").write(s)
    if os.path.exists(lane + ".png"):
        os.replace(lane + ".png", os.path.join(OUT, "%s-%s.png" % (name, scene)))
    return s


if __name__ == "__main__":
    todo = sys.argv[2:] or list(SC)
    with cf.ThreadPoolExecutor(int(os.environ.get("JOBS", 8))) as ex:
        for x, s in zip(todo, ex.map(lambda x: one(sys.argv[1], x), todo)):
            print("==", x)
            print(s[-1500:])
