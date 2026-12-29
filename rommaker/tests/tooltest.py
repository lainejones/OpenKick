#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""tooltest.py ROM ROM2 [PICTURES] - drives the ROM tool's window without mouse, off the screen, with two 512 KB Kickstart ROMs: opening, choosing, saving,
replacing, taking out, adding, moving together, comparing, wrong files. PICTURES (Windows, needs Pillow): a folder for pictures of the window."""
import os
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
import tkinter as tk

import romsplit as rs
import romtool_gui as gui

one, two = sys.argv[1:3]
bad = []


def expect(what, ok):
    print(("ok    " if ok else "WRONG ") + what)
    if not ok:
        bad.append(what)


root = tk.Tk()
root.geometry("1040x760+40+40")
gui.icon(root)
app = gui.Tool(root)
app.quiet = True
root.update()


def wait():
    end = time.time() + 30
    while (app.busy or time.time() < start + .1) and time.time() < end:
        root.update()
        time.sleep(.01)
    root.update()


def do(f, *a):
    global start
    start = time.time()
    f(*a)
    wait()


def text():
    return app.log.get("1.0", "end")


def pick(*names):
    app.tree.selection_set([r for r, (e, i) in app.rows.items() if i["name"] in names])
    root.update()


def on(b):
    return b.instate(["!disabled"])


def picture(name, win=root):
    if len(sys.argv) < 4:
        return
    import ctypes
    from PIL import Image
    end = time.time() + .4                                      # Windows paints a new window a little later
    while time.time() < end:
        root.update()
        time.sleep(.01)
    u, g = ctypes.windll.user32, ctypes.windll.gdi32
    u.GetParent.restype = u.GetWindowDC.restype = g.CreateCompatibleDC.restype = g.CreateCompatibleBitmap.restype = g.SelectObject.restype = ctypes.c_void_p
    h = ctypes.c_void_p(u.GetParent(ctypes.c_void_p(win.winfo_id())))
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
    os.makedirs(sys.argv[3], exist_ok=True)
    Image.frombuffer("RGB", (w, hh), buf.raw, "raw", "BGRX", 0, 1).save(os.path.join(sys.argv[3], name + ".png"))


with tempfile.TemporaryDirectory() as tmp:
    expect("nothing open: only Open works", on(app.b_open) and not any(map(on, (app.b_split, app.b_save, app.b_compare, app.b_one, app.b_add, app.b_undo))))
    picture("start")
    do(app.open, one)
    expect("opened", app.rom and "Kickstart" in app.title.cget("text") and "modules" in text())
    image = app.rom.image
    pick("graphics.library")
    expect("a module's text", "graphics" in text() and on(app.b_one) and on(app.b_replace) and on(app.b_remove))
    picture("open")
    mod = os.path.join(tmp, "graphics")
    app.save_one(app.picked()[0][1], mod)
    expect("one module saved", os.path.getsize(mod) > 60000)
    do(app.split, os.path.join(tmp, "all"))
    expect("all saved", os.path.exists(os.path.join(tmp, "all", "layout.txt")) and len(os.listdir(os.path.join(tmp, "all"))) > 30)
    do(app.split, os.path.join(tmp, "all"))
    expect("not over a folder with something in it", "not empty" in text())
    copy = os.path.join(tmp, "copy.rom")
    do(app.save, copy)
    expect("saved unchanged", open(copy, "rb").read() == image)
    do(app.save, one)
    expect("not over the opened ROM", "Choose another name" in text())
    do(app.save, os.path.join(tmp, "chips.bin"), "eproms", True)
    expect("two chips, twice", rs.load(os.path.join(tmp, "chips-hi.bin"))[0] == image)

    pick("graphics.library")
    app.replace(*app.picked()[0], mod)
    root.update()
    expect("replaced: said so", "takes the place of" in text())
    do(app.save, copy)
    expect("graphics by its own file: the same image", open(copy, "rb").read() == image and "replaced" in str([app.tree.item(r)["values"] for r in app.rows]))
    pick("workbench.library")
    app.remove()
    expect("workbench out", "Taken out: workbench.library" in text() and on(app.b_undo))
    pick("graphics.library")
    app.add(mod)
    root.update()
    expect("a second graphics does not fit", "no room" in text() and sum("does not fit" in app.tree.item(r)["values"] for r in app.rows) == 1)
    picture("full")
    app.undo()
    expect("undone", not on(app.b_undo) and "as it was" in text())
    out = next(n for n in ("bootmenu", "keymap.library") if n in [m["name"] for m in app.rom.parts[0]["modules"]])
    pick(out)
    size = len(app.picked()[0][1]["code"])
    app.remove()
    app.close.set(True)
    app.refresh()
    expect("moved together", any("moved" in app.tree.item(r)["values"] for r in app.rows))
    picture("moved")
    do(app.save, copy)
    r = rs.Rom(copy)
    expect("saved, without " + out + ", sum right", not r.parts[0]["problems"] and out not in [m["name"] for m in r.parts[0]["modules"]])
    app.undo()
    pick("exec.library")
    app.remove()
    expect("without exec: refused", "must stay the first" in text())
    app.undo()
    junk = os.path.join(tmp, "junk")
    open(junk, "wb").write(b"no program" * 2000)
    for what, f in (("add", lambda: app.add(junk)), ("open", lambda: do(app.open, junk))):
        f()
        expect(what + " a wrong file: " + text().strip()[:70], "not an Amiga executable" in text() or "No Amiga ROM" in text())
    expect("the ROM is still open", app.rom.image == image)
    do(app.compare, two)
    expect("compared", "modules the same" in text())
    app.compared.geometry("+40+40")
    picture("compare", app.compared)
    app.compared.destroy()
    w = app.ask_save()
    w.geometry("+40+40")
    picture("save", w)
    w.destroy()
root.destroy()
print("%d wrong" % len(bad))
sys.exit(bool(bad))
