#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""setupwin.py [HEIGHT ...] - DiskSetup's Install window by mouse and keyboard on a screen of 640 x 200, 256 and 512 with topaz 8 (tests/pubscr.c).
A drive with five partitions; the question is answered with Return, with Esc and with Cancel, and nothing may have been written; then with "Erase the drive".
Pictures: out/shots/HEIGHT-NAME.png, to be looked at. Needs out/setup/five.img (setupcase.py makes it)."""
import os
import shutil
import sys

import boottest as b
import fstest as f
import setupcase
import setuptest as s

O = os.path.join(b.OUT, "shots")


def there(png):
    """is a window open in the picture? its title is blue. How long the machine takes to start depends on how busy the PC is"""
    from PIL import Image
    return sum(n for n, (r, g, b) in Image.open(png).convert("RGB").getcolors(1 << 20) if b > r + 40 and b > g + 20) > 2000


def same_as(h, name, *others):
    """is this picture the same as one of the others? then the click before it did nothing"""
    d = [open(os.path.join(O, "%d-%s.png" % (h, n)), "rb").read() for n in (name, *others)]
    return d[0] in d[1:]


def main(h):
    for start in (12.0, 40.0, 120.0):
        ok = run(h, start)
        if ok is not None:
            return ok
        print("%d: no window yet after %d seconds, the clicks were lost; again, later" % (h, start))
    print("%d: no window  FAIL" % h)
    return False


def run(h, start):
    """None: the clicks came before the window"""
    img = os.path.join(s.D, "win-%d.img" % h)
    shutil.copy(setupcase.make_five(), img)
    [os.remove(os.path.join(O, x)) for x in os.listdir(O) if x.startswith("%d-" % h)]
    was = open(img, "rb").read()
    a, t = [], [start]

    def y(line):                    # measured on the screen of 200 lines; the windows stand in the middle
        z = (line - 14) / 2 + (h - 200) / 2
        return int(14 + z * (1 if h > 256 else 2))

    def click(x, line, wait):
        a.extend(["--mouse-to-after", str(t[0]), str(x), str(line), "--click-after", str(t[0] + 1), "left", "80"])
        t[0] += wait

    def key(k, wait):
        a.extend(["--press-after", str(t[0]), k])
        t[0] += wait

    def shot(name):
        a.extend(["--screenshot-after", str(t[0]), os.path.join(O, "%d-%s.png" % (h, name))])
        t[0] += 1

    go, erase, cancel = {200: (386, 318, 318), 256: (482, 382, 382), 512: (376, 322, 322)}[h]
    shot("drivers")
    click(200, y(88), 2)            # scsi.device, Select
    click(200, y(353), 6)
    shot("drives")
    click(200, y(175), 2)           # unit 0, Install...
    click(360, y(265), 6)
    shot("install")
    n = 0
    for how in ("return", "esc", "cancel"):
        click(80, go, 5)
        if not n:
            shot("question")
        n += 1
        key(how, 2) if how != "cancel" else click(570, cancel, 3)
    shot("cancelled")
    end = t[0]
    args = list(a)
    mach = dict(s.A4000)
    mach["machine"] = mach["machine"] + [("[memory]", '[ide]\nmaster = "%s"\n\n[memory]' % img.replace("\\", "/"))]
    script = "FailAt 30\nStack 8000\nRun >NIL: Test:pubscr 640 %d\nC:Wait 2\nTest:DiskSetup >Test:o\n" % h
    files = [os.path.join(b.OUT, x) for x in ("DiskSetup", "pubscr")]
    b.boot(s.R31, "win-%d" % h, script, files, end + 2, prepare=f.plain, args=("--jit", "--cpu-clock", "100", *args), **mach)
    if not there(os.path.join(O, "%d-drivers.png" % h)):
        return None
    same = open(img, "rb").read() == was
    asked = not same_as(h, "question", "drivers", "install", "cancelled")
    click(80, go, 5)
    click(145, erase, 16)
    shot("done")
    b.boot(s.R31, "win-%d" % h, script, files, t[0] + 2, prepare=f.plain, args=("--jit", "--cpu-clock", "100", *a), **mach)
    if not there(os.path.join(O, "%d-drivers.png" % h)):
        return None
    p = s.table(img)
    seen = all(os.path.exists(os.path.join(O, "%d-%s.png" % (h, n))) for n in ("question", "cancelled", "done"))
    ok = seen and asked and same and list(p) == ["DH0", "DH1"]
    print("%d: %s after Return, Esc and Cancel; after Erase: %s  %s" % (h, "nothing written" if same else "THE DRIVE HAS CHANGED", {k: x[1] >> 20 for k, x in p.items()}, "ok" if ok else "FAIL"))
    os.remove(img)
    return ok


if __name__ == "__main__":
    os.makedirs(O, exist_ok=True)
    sys.exit(not all([main(int(h)) for h in sys.argv[1:] or (200, 256, 512)]))
