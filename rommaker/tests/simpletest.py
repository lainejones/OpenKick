#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""simpletest.py FOLDER RELEASE [PICTURE.png] - drives the first page of the ROM maker in FOLDER (made by mkpcfolder.py): every Amiga with every
use it offers. The image has to be RELEASE/OpenKick-*.rom. The picture (Windows, needs Pillow) shows the window."""
import os
import shutil
import sys
import time

folder, release = map(os.path.abspath, sys.argv[1:3])
sys.path.insert(0, os.path.join(folder, "rommaker"))
import tkinter as tk

import rommaker as rm
import rommaker_simple as rs

OUT = os.path.join(folder, "..", "simple-out")
shutil.rmtree(OUT, ignore_errors=True)
bad = 0
assert os.path.dirname(os.path.abspath(rm.__file__)) == os.path.join(folder, "rommaker") and rm.PARTS == os.path.join(folder, "modules")
SAME = {("A500, A600", False): "a500", ("A2000", True): "a2000", ("A500, A600", True): "a2000", ("A2000", False): "a500",
        ("A1200", True): "a1200", ("A4000", True): "a4000", ("CD32", True): "cd32"}


def expect(what, ok):
    global bad
    print(("ok    " if ok else "WRONG ") + what)
    bad += not ok


root = tk.Tk()
p = rs.Simple(root, None, lambda page: None)
for (amiga, fast), name in SAME.items():
    p.amiga.set(amiga)
    p.change()
    if amiga in rs.FAST:
        p.fast.set(fast)
        p.change()
    want = open(os.path.join(release, "OpenKick-%s.rom" % name), "rb").read()
    offered = [w.cget("value") for w in p.way_box.winfo_children() if w.winfo_class() == "TRadiobutton"]
    for way in offered:
        p.way.set(way)
        d = os.path.join(OUT, "%s-%d-%s" % (amiga.split(",")[0], fast, way))
        p.folder.set(d)
        p.make()
        while p.busy:
            root.update()
            time.sleep(.01)
        said = p.text.get("1.0", "end")
        files = sorted(f for f in os.listdir(d) if not f.endswith(".txt")) if os.path.isdir(d) else []
        data = [open(os.path.join(d, f), "rb").read() for f in files]
        if way == "eprom":
            data = [rm.okrom.swap(x) if hasattr(rm.okrom, "swap") else b"".join(bytes((x[i + 1], x[i])) for i in range(0, len(x), 2)) for x in data]
        elif way == "eproms" and len(data) == 2:                # high and low chip, each half twice, bytes swapped
            hi, lo = data
            data = [b"".join(bytes((hi[i + 1], hi[i], lo[i + 1], lo[i])) for i in range(0, 0x40000, 2))]
        expect("%s, %s, %s: %s" % (amiga, "accelerator" if fast else "68000", way, ", ".join(files) or said),
               len(data) == 1 and data[0] == want and said.startswith("Done") and all(f in said for f in files) and "{" not in said)
p.folder.set("")
p.make()
expect("no folder: says so", "Choose a folder" in p.text.get("1.0", "end"))
p.folder.set(os.path.join(folder, "rommaker", "rommaker.py", "x"))
p.make()
while p.busy:
    root.update()
expect("a folder that cannot be made: says so", "did not work" in p.text.get("1.0", "end"))
if len(sys.argv) > 3:
    from PIL import ImageGrab
    p.amiga.set("A1200")
    p.change()
    p.folder.set("C:\\OpenKick")
    p.way.set("eproms")
    p.say("Done, checked and read back: openkick-a1200-hi.bin, openkick-a1200-lo.bin\n\nWhat to do now\n" + rs.next_steps("A1200", "eproms", ["openkick-a1200-hi.bin", "openkick-a1200-lo.bin"]))
    p.done = (OUT, [])
    p.open_button.pack(side="left", padx=10)
    root.attributes("-topmost", True)
    root.update()
    time.sleep(.5)
    root.update()
    ImageGrab.grab((root.winfo_rootx(), root.winfo_rooty(), root.winfo_rootx() + root.winfo_width(), root.winfo_rooty() + root.winfo_height())).save(sys.argv[3])
r = rs.recipe("A1200", True, "eproms")                           # "All settings": the same image in the large window
import rommaker_gui
p.page.destroy()
app = rommaker_gui.App(root)
app.load(r, fit=True)
root.update()
expect("all settings: the A1200's image", app.build is not None and bytes(app.build.image()[0]) == open(os.path.join(release, "OpenKick-a1200.rom"), "rb").read()
       and app.outs["eproms"]["on"].get() and not app.outs["emulator"]["on"].get())
print("%d wrong" % bad)
sys.exit(1 if bad else 0)
