#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""guitest.py ROMDIR PARTS [PICTURE.png] - drives the ROM maker's window without mouse: every handler that needs no file dialog, then writes and
compares with the command line. The picture (Windows, needs Pillow) shows the window alone."""
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
import tkinter as tk

import rommaker as rm
import rommaker_gui as gui

OUT = os.path.join(HERE, "..", "out", "gui")
romdir, parts = sys.argv[1:3]
bad = []


def expect(what, ok):
    print(("ok    " if ok else "WRONG ") + what)
    if not ok:
        bad.append(what)


root = tk.Tk()
root.geometry("1040x860+60+40")
app = gui.App(root, os.path.join(HERE, "..", "recipes", "a4000.json"), os.path.join(romdir, "A4000.40.68.rom"), parts)


def text():
    return app.log.get("1.0", "end")


def pick(*names):
    app.tree.selection_set(names)
    root.update()


root.update()
expect("recipe loaded", app.build and len(app.tree.get_children()) == 40 and min(app.left) > 0)
start = list(app.left)
pick("workbench.library")
app.packed.set(True)
app.change_packed()
root.update()
room = sum(app.left)
expect("workbench packed makes room", room > sum(start) + 5000)
app.packed.set(False)
app.change_packed()
root.update()
expect("not packed again: as before", app.left == start)
pick("bootmenu")
expect("ours is not offered for what we do not have", app.use_buttons["ours"].instate(["disabled"]))
pick("workbench.library")
expect("no warning about it", app.check() == "note")
if len(sys.argv) > 3:
    app.tree.see("workbench.library")
    root.lift()
    root.update()
    time.sleep(0.4)
    root.update()
    import ctypes
    from PIL import Image
    u, g = ctypes.windll.user32, ctypes.windll.gdi32
    u.GetParent.restype = u.GetWindowDC.restype = g.CreateCompatibleDC.restype = g.CreateCompatibleBitmap.restype = g.SelectObject.restype = ctypes.c_void_p
    h = ctypes.c_void_p(u.GetParent(ctypes.c_void_p(root.winfo_id())))
    r = (ctypes.c_long * 4)()
    u.GetWindowRect(h, r)
    w, hh = r[2] - r[0], r[3] - r[1]
    dc = ctypes.c_void_p(u.GetWindowDC(h))
    mem = ctypes.c_void_p(g.CreateCompatibleDC(dc))
    bmp = ctypes.c_void_p(g.CreateCompatibleBitmap(dc, w, hh))
    g.SelectObject(mem, bmp)
    u.PrintWindow(h, mem, 2)
    head = (ctypes.c_uint32 * 10)(40, w, 2 ** 32 - hh, 1 | 32 << 16, 0, 0, 0, 0, 0, 0)
    buf = ctypes.create_string_buffer(w * hh * 4)
    g.GetDIBits(mem, bmp, 0, hh, buf, head, 0)
    Image.frombuffer("RGB", (w, hh), buf.raw, "raw", "BGRX", 0, 1).save(sys.argv[3])
pick("mathffp.library")
app.packed.set(True)
app.change_packed()
expect("warning for what nobody has tried", app.check() == "warning")
app.packed.set(False)
app.change_packed()
pick("shell")
app.packed.set(True)
app.change_packed()
expect("shell cannot be packed", "shell cannot be packed" in text() and not app.build.row("shell")["packed"])
pick("exec")
app.half.set("up")
app.change_half()
expect("exec stays", "has to stay" in text())
pick("shell", "intuition.library")
app.half.set("down")
app.change_half()
root.update()
expect("too much in the lower half", app.left[0] < 0)
expect("no image then", app.check() is None and "does not fit" in text())
app.half.set("up")
app.change_half()
expect("back again", app.left == start and app.check() == "note")
app.outs["eproms"]["on"].set(True)
app.outs["custom"]["on"].set(True)
app.outs["custom"]["size"].set("1 MB")
app.swap.set(True)
app.low.set(gui.LOWS["blank"])
app.name.set("fromgui")
os.makedirs(OUT, exist_ok=True)
recipe = os.path.join(OUT, "fromgui.json")
app.save(recipe)
t = app.write(OUT)
end = time.time() + 40
while app.busy and time.time() < end:
    root.update()
    time.sleep(0.02)
expect("written", "done: " in text())
files = ["fromgui" + x for x in (".rom", "-kicksmash.rom", "-hi.bin", "-lo.bin", "-custom-1mb.bin")]
first = [rm.Build.read(os.path.join(OUT, f)) for f in files]
app.machine_box.set(rm.MACHINES["A1200"])
app.rom.set(os.path.join(romdir, "A1200.40.68.rom"))
app.build = None
app.change_machine()
root.update()
expect("another machine", app.build and app.build.machine == "A1200")
app.rom.set(os.path.join(romdir, "A4000.40.68.rom"))
app.reload()
expect("a ROM of the wrong machine is refused", app.build is None and "the recipe for the" in text())
app.check()
app.fit()
app.rom.set("")
app.parts.set("")
app.open(recipe)
root.update()
expect("the saved recipe opens again", app.build and app.build.machine == "A4000" and app.name.get() == "fromgui" and app.outs["custom"]["size"].get() == "1 MB"
       and app.low.get() == gui.LOWS["blank"])
root.destroy()
os.makedirs(OUT + "/cli", exist_ok=True)
rm.write_all(rm.Build(rm.recipe_read(recipe)), OUT + "/cli", say=lambda x: None)
expect("window and command line write the same", first == [rm.Build.read(os.path.join(OUT, "cli", f)) for f in files])
print("%d wrong" % len(bad))
sys.exit(bool(bad))
