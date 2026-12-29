#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The ROM maker's first page: which Amiga, how is the ROM used, make it. The image is the one of our releases; everything else is in
rommaker_gui.py, one button away. Needs Tk only."""
import os
import subprocess
import sys
import threading
import tkinter as tk
from tkinter import filedialog, ttk

import rommaker as rm

AMIGAS = {"A500, A600": "A2000", "A2000": "A2000", "A1200": "A1200", "A4000": "A4000", "CD32": "CD32"}
FAST = {"A500, A600": False, "A2000": False}                    # the machines that came with a 68000: ask for an accelerator
WAYS = {
    "emulator": ("In an emulator", "WinUAE, FS-UAE, Amiberry, Copperline"),
    "softkick": ("Started from the hard disk", "nothing to open or burn; needs a 68030 or better with an MMU"),
    "kicksmash": ("In a KickSmash", "a flash ROM in the A4000's sockets"),
    "eprom": ("In an EPROM", "one chip, 27C400, burnt with a programmer"),
    "eproms": ("In EPROMs", "two chips, 27C400, burnt with a programmer"),
}
NEXT = {
    "emulator": "WinUAE: Settings, Hardware, ROM: choose {0} as \"Main ROM file\". Set the emulator up as the same Amiga.",
    "softkick": "Copy {0} and OpenKick's SoftKick to the Amiga's hard disk. In a Shell:\n    SoftKick {0}\nBack to your own ROM: SoftKick OFF, or switch the Amiga off.",
    "kicksmash": "Copy {0} to the Amiga and write it into a free bank. In a Shell:\n    smash write verify bank N file {0}\n"
                 "N is the bank. Keep a bank with your own Kickstart to go back to.",
    "eprom": "Burn {0} into a 27C400. The bytes are swapped already, so leave the programmer's swap off.\nTry the image in an emulator first.",
    "eproms": "Burn {0} (high) and {1} (low) into two 27C400{2}. The bytes are swapped already, so leave the programmer's swap off.\n"
              "Try the image in an emulator first.",
}


def ways(amiga, fast):
    """how a ROM can be used in this Amiga"""
    m = AMIGAS[amiga]
    return [w for w in WAYS if {"softkick": m != "A4000" and fast, "kicksmash": m == "A4000", "eprom": m == "A2000",
                                "eproms": m in rm.SOCKETS}.get(w, True)]


def recipe(amiga, fast, way):
    m = AMIGAS[amiga]
    r = rm.recipe_new(m, "68020" if fast else "68000")
    r["name"] = "openkick-" + amiga.split(",")[0].lower()
    r["outputs"] = [{"format": way}]
    return r


def next_steps(amiga, way, paths):
    names = [os.path.basename(p) for p in paths if not p.endswith(".txt")]
    chips = rm.SOCKETS.get(AMIGAS[amiga])
    return NEXT[way].format(*names, *[""] * (2 - len(names)), " for %s and %s" % chips if chips else "")


def documents():
    d = os.path.join(os.path.expanduser("~"), "Documents")
    return os.path.join(d if os.path.isdir(d) else os.path.expanduser("~"), "OpenKick")


class Simple:
    def __init__(self, root, parts=None, more=None):
        self.root, self.parts, self.busy, self.done = root, parts, False, None
        root.title("OpenKick ROM maker")
        root.report_callback_exception = lambda t, e, tb: self.say(str(e), True)
        self.amiga, self.fast, self.way = tk.StringVar(value="A1200"), tk.BooleanVar(value=True), tk.StringVar(value="emulator")
        self.folder = tk.StringVar(value=documents())
        style = ttk.Style(root)
        style.configure("Big.TButton", font=("", 12, "bold"), padding=8)
        style.configure("Head.TLabel", font=("", 11, "bold"))
        self.page = f = ttk.Frame(root, padding=18)
        f.pack(fill="both", expand=True)
        ttk.Label(f, text="1.  Which Amiga is it for?", style="Head.TLabel").pack(anchor="w")
        g = ttk.Frame(f, padding=(18, 6, 0, 0))
        g.pack(anchor="w")
        for a in AMIGAS:
            ttk.Radiobutton(g, text=a, value=a, variable=self.amiga, command=self.change).pack(side="left", padx=(0, 18))
        g = ttk.Frame(f, height=1)                              # keeps the place of the question that only some machines get
        g.pack(anchor="w")
        self.fast_box = ttk.Checkbutton(g, text="It has an accelerator (68020, 68030, 68040 or 68060)", variable=self.fast, command=self.change)
        ttk.Label(f, text="2.  How will you use it?", style="Head.TLabel").pack(anchor="w", pady=(18, 4))
        self.way_box = ttk.Frame(f, padding=(18, 0, 0, 0))
        self.way_box.pack(anchor="w")
        ttk.Label(f, text="3.  Where shall the files go?", style="Head.TLabel").pack(anchor="w", pady=(18, 4))
        g = ttk.Frame(f, padding=(18, 0, 0, 0))
        g.pack(fill="x")
        ttk.Entry(g, textvariable=self.folder, width=60).pack(side="left", fill="x", expand=True)
        ttk.Button(g, text="Choose...", command=self.ask_folder).pack(side="left", padx=(6, 0))
        g = ttk.Frame(f, padding=(0, 18, 0, 8))
        g.pack(fill="x")
        self.make_button = ttk.Button(g, text="Make the ROM", style="Big.TButton", command=self.make)
        self.make_button.pack(side="left")
        self.open_button = ttk.Button(g, text="Open the folder", command=self.open_folder)
        if more:
            self.more_button = ttk.Button(g, text="All settings...", command=lambda: more(self))
            self.more_button.pack(side="right")
        self.apart_button = ttk.Button(g, text="Take a ROM apart...", command=self.apart)
        self.apart_button.pack(side="right", padx=6)
        self.text = tk.Text(f, height=9, width=92, wrap="word", state="disabled", relief="flat", background="#f6f6f6", padx=10, pady=8, font="TkDefaultFont")
        self.text.tag_configure("bad", foreground="#a3262a")
        self.text.pack(fill="both", expand=True)
        self.change()
        self.say("Every module in the image is OpenKick's own: you need no old Kickstart ROM.")

    def change(self):
        a = self.amiga.get()
        asks = a in FAST
        if asks:
            self.fast_box.pack(anchor="w", padx=18, pady=(8, 0))
            if getattr(self, "last", None) != a:
                self.fast.set(FAST[a])
        else:
            self.fast_box.pack_forget()
            self.fast_box.master.configure(height=1)
            self.fast.set(True)
        self.last = a
        for w in self.way_box.winfo_children():
            w.destroy()
        can = ways(a, self.fast.get())
        if self.way.get() not in can:
            self.way.set("emulator")
        for i, w in enumerate(can):
            ttk.Radiobutton(self.way_box, text=WAYS[w][0], value=w, variable=self.way).grid(row=i, column=0, sticky="w", pady=2)
            ttk.Label(self.way_box, text=WAYS[w][1], foreground="#666666").grid(row=i, column=1, sticky="w", padx=14)

    def ask_folder(self):
        d = filedialog.askdirectory(title="Where shall the files go?")
        if d:
            self.folder.set(os.path.normpath(d))

    def apart(self):
        import romtool_gui
        return romtool_gui.window(self.root)

    def open_folder(self):
        d = self.done[0]
        if sys.platform == "win32":
            os.startfile(d)
        else:
            subprocess.Popen(["open" if sys.platform == "darwin" else "xdg-open", d])

    def say(self, text, bad=False):
        self.text.configure(state="normal")
        self.text.delete("1.0", "end")
        self.text.insert("end", text, "bad" if bad else "")
        self.text.configure(state="disabled")

    def make(self):
        if self.busy:
            return None
        amiga, fast, way, folder = self.amiga.get(), self.fast.get(), self.way.get(), self.folder.get().strip()
        if not folder:
            self.say("Choose a folder for the files first.", True)
            return None
        got, said = {}, []
        self.busy = True
        self.make_button.state(["disabled"])
        self.open_button.pack_forget()
        self.say("Making and checking the image...")

        def work():                                             # Tk is only used from its own thread
            try:
                b = rm.Build(recipe(amiga, fast, way), None, self.parts)
                if b.fit() is None:
                    raise SystemExit("the modules do not fit")
                got["paths"] = rm.write_all(b, folder, False, said.append)
            except SystemExit as e:
                got["error"] = "\n".join([x for x in said if x.startswith(("error", "warning"))] + [str(e).replace("okrom: ", "").replace("packrom: ", "")])
            except Exception as e:                              # a full disk, a file in use
                got["error"] = "%s: %s" % (type(e).__name__, e)

        t = threading.Thread(target=work, daemon=True)

        def look():
            if t.is_alive():
                self.root.after(100, look)
                return
            self.busy = False
            self.make_button.state(["!disabled"])
            if "error" in got:
                self.say("That did not work.\n\n" + got["error"], True)
                return
            self.done = (folder, got["paths"])
            self.open_button.pack(side="left", padx=10)
            self.say("Done, checked and read back: %s\n\nWhat to do now\n%s" % (
                ", ".join(os.path.basename(p) for p in got["paths"] if not p.endswith(".txt")), next_steps(amiga, way, got["paths"])))
        t.start()
        self.root.after(100, look)
        return t


def main(parts=None):
    import rommaker_gui
    root = tk.Tk()
    if getattr(sys, "frozen", False) and sys.platform == "win32":
        root.iconbitmap(default=sys.executable)              # the program's own picture

    def more(page):
        if page.busy:
            return
        r = recipe(page.amiga.get(), page.fast.get(), page.way.get())
        page.page.destroy()
        app = rommaker_gui.App(root, None, None, parts)
        app.load(r, fit=True)
    Simple(root, parts, more)
    root.mainloop()
    return 0
