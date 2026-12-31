# SPDX-License-Identifier: MPL-2.0
"""rommaker_gui.py - the window of rommaker.py. Everything it does is a call into rommaker.py; what it shows is a recipe."""
import os
import sys
import threading
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

import okrom
import rommaker as rm

USES = {"3.1": "3.1", "ours": "ours", "file": "own file", "out": "left out"}
LOWS = {"copy": "the image again", "blank": "empty ($FF)", "file": "own file..."}
GREEN, RED, GREY = "#4a8f5c", "#b83a3a", "#d9d9d9"


class App:
    def __init__(self, root, recipe=None, rom=None, parts=None):
        self.root, self.build, self.path, self.low_file, self.busy = root, None, None, None, False
        root.title("OpenKick ROM maker")
        root.minsize(980, 700)
        root.report_callback_exception = lambda t, e, tb: self.tell("error", str(e))
        self.machine, self.cpu = tk.StringVar(value="A4000"), tk.StringVar(value="68020")
        self.rom, self.parts, self.name = tk.StringVar(value=rom or ""), tk.StringVar(value=parts or ""), tk.StringVar()
        self.use, self.packed, self.half = tk.StringVar(), tk.BooleanVar(), tk.StringVar()
        self.make_top()
        self.make_modules()
        self.make_outputs()
        self.make_log()
        if recipe:
            self.open(recipe, bool(rom), bool(parts))           # what the command line says wins
        else:
            self.fresh()

    # ---- what the window is made of

    def make_top(self):
        f = ttk.Frame(self.root, padding=(10, 8, 10, 2))
        f.pack(fill="x")
        ttk.Label(f, text="Machine").grid(row=0, column=0, sticky="w")
        self.machine_box = ttk.Combobox(f, state="readonly", width=20, values=list(rm.MACHINES.values()))
        self.machine_box.grid(row=0, column=1, sticky="w", padx=6)
        self.machine_box.bind("<<ComboboxSelected>>", lambda e: self.change_machine())
        ttk.Label(f, text="Processor").grid(row=0, column=2, sticky="w", padx=(12, 0))
        self.cpu_box = ttk.Combobox(f, state="readonly", width=16, values=list(rm.CPUS.values()))
        self.cpu_box.grid(row=0, column=3, sticky="w", padx=6)
        self.cpu_box.bind("<<ComboboxSelected>>", lambda e: self.change_machine())
        ttk.Button(f, text="Open recipe...", command=self.ask_open).grid(row=0, column=4, sticky="e", padx=2)
        ttk.Button(f, text="Save recipe...", command=self.ask_save).grid(row=0, column=5, sticky="e")
        for row, text, var, ask in ((1, "Old ROM (optional)", self.rom, self.ask_rom), (2, "OpenKick modules", self.parts, self.ask_parts)):
            ttk.Label(f, text=text).grid(row=row, column=0, sticky="w", pady=2)
            e = ttk.Entry(f, textvariable=var)
            e.grid(row=row, column=1, columnspan=4, sticky="ew", padx=6, pady=2)
            e.bind("<Return>", lambda ev: self.reload())
            ttk.Button(f, text="Choose...", command=ask).grid(row=row, column=5, sticky="ew")
        f.columnconfigure(4, weight=1)

    def make_modules(self):
        f = ttk.LabelFrame(self.root, text="Modules", padding=8)
        f.pack(fill="both", expand=True, padx=10, pady=4)
        self.bars = tk.Canvas(f, height=40, highlightthickness=0)
        self.bars.pack(fill="x", pady=(0, 6))
        self.bars.bind("<Configure>", lambda e: self.draw_bars())
        box = ttk.Frame(f)
        box.pack(fill="both", expand=True)
        cols = (("name", "Module", 190, "w"), ("use", "In the ROM", 90, "w"), ("packed", "Packed", 60, "w"), ("half", "Half", 60, "w"),
                ("old", "3.1, bytes", 80, "e"), ("ours", "Ours, bytes", 80, "e"), ("now", "Takes", 80, "e"), ("note", "", 260, "w"))
        self.tree = ttk.Treeview(box, columns=[c[0] for c in cols], show="headings", height=12, selectmode="extended")
        for n, text, width, anchor in cols:
            self.tree.heading(n, text=text, anchor=anchor)
            self.tree.column(n, width=width, anchor=anchor, stretch=n == "note")
        bar = ttk.Scrollbar(box, command=self.tree.yview)
        self.tree.configure(yscrollcommand=bar.set)
        bar.pack(side="right", fill="y")
        self.tree.pack(side="left", fill="both", expand=True)
        self.tree.tag_configure("ours", foreground="#1d5f8a")
        self.tree.tag_configure("out", foreground="#8a8a8a")
        self.tree.bind("<<TreeviewSelect>>", lambda e: self.selected())
        e = ttk.Frame(f, padding=(0, 6, 0, 0))
        e.pack(fill="x")
        self.chosen = ttk.Label(e, text="", width=26)
        self.chosen.pack(side="left")
        self.use_buttons = {}
        for k, text in USES.items():
            b = ttk.Radiobutton(e, text=text + ("..." if k == "file" else ""), value=k, variable=self.use, command=self.change_use)
            b.pack(side="left", padx=4)
            self.use_buttons[k] = b
        self.pack_button = ttk.Checkbutton(e, text="packed", variable=self.packed, command=self.change_packed)
        self.pack_button.pack(side="left", padx=(16, 4))
        ttk.Label(e, text="Half").pack(side="left", padx=(16, 4))
        for k, text in (("down", "lower"), ("up", "upper")):
            ttk.Radiobutton(e, text=text, value=k, variable=self.half, command=self.change_half).pack(side="left", padx=2)
        ttk.Button(e, text="Make it fit", command=self.fit).pack(side="right")
        ttk.Button(e, text="Add a module...", command=self.add).pack(side="right", padx=4)

    def make_outputs(self):
        f = ttk.LabelFrame(self.root, text="Write", padding=8)
        f.pack(fill="x", padx=10, pady=4)
        self.outs = {}
        for i, (k, d) in enumerate(rm.FORMATS.items()):
            on, size = tk.BooleanVar(), tk.StringVar(value="512 KB" if 512 in d["sizes"] else "1 MB")
            ttk.Checkbutton(f, text=d["title"], variable=on).grid(row=i, column=0, sticky="w")
            ttk.Combobox(f, state="readonly" if len(d["sizes"]) > 1 else "disabled", width=8, textvariable=size,
                         values=["%d KB" % s if s < 1024 else "1 MB" for s in d["sizes"]]).grid(row=i, column=1, padx=8, pady=1)
            self.outs[k] = dict(on=on, size=size)
        self.twice, self.swap, self.split = tk.BooleanVar(value=True), tk.BooleanVar(), tk.BooleanVar()
        ttk.Checkbutton(f, text="each half twice, fills a 27C400", variable=self.twice).grid(row=4, column=2, sticky="w")
        g = ttk.Frame(f)
        g.grid(row=6, column=2, sticky="w")
        ttk.Checkbutton(g, text="bytes swapped", variable=self.swap).pack(side="left")
        ttk.Checkbutton(g, text="high and low half", variable=self.split).pack(side="left", padx=8)
        g = ttk.Frame(f)
        g.grid(row=0, column=2, rowspan=2, sticky="w")
        ttk.Label(g, text="1 MB: in front of the image ($E00000)").pack(side="left")
        self.low = ttk.Combobox(g, state="readonly", width=16, values=list(LOWS.values()))
        self.low.current(0)
        self.low.pack(side="left", padx=6)
        self.low.bind("<<ComboboxSelected>>", lambda e: self.ask_low())
        g = ttk.Frame(f)
        g.grid(row=0, column=3, rowspan=7, sticky="nse", padx=(16, 0))
        ttk.Label(g, text="Name of the files").pack(anchor="w")
        ttk.Entry(g, textvariable=self.name, width=24).pack(fill="x", pady=(0, 8))
        ttk.Button(g, text="Check", command=self.check).pack(fill="x", pady=2)
        self.write_button = ttk.Button(g, text="Write the files...", command=self.ask_write)
        self.write_button.pack(fill="x", pady=2)
        f.columnconfigure(2, weight=1)

    def make_log(self):
        f = ttk.Frame(self.root, padding=(10, 2, 10, 8))
        f.pack(fill="x")
        self.log = tk.Text(f, height=7, wrap="word", state="disabled", font="TkFixedFont", relief="flat", background="#f6f6f6")
        bar = ttk.Scrollbar(f, command=self.log.yview)
        self.log.configure(yscrollcommand=bar.set)
        bar.pack(side="right", fill="y")
        self.log.pack(side="left", fill="x", expand=True)
        self.log.tag_configure("error", foreground=RED)
        self.log.tag_configure("warning", foreground="#a86400")

    # ---- messages

    def tell(self, level, text):
        self.log.configure(state="normal")
        self.log.insert("end", ("" if level == "note" else level + ": ") + text + "\n", level)
        self.log.configure(state="disabled")
        self.log.see("end")

    def clear(self):
        self.log.configure(state="normal")
        self.log.delete("1.0", "end")
        self.log.configure(state="disabled")

    def attempt(self, f, *a):
        """run f; what it stops with goes into the log. Gives back (worked, result)"""
        try:
            return True, f(*a)
        except SystemExit as e:
            self.tell("error", str(e).replace("okrom: ", "").replace("packrom: ", ""))
        except OSError as e:
            self.tell("error", "%s: %s" % (e.filename, e.strerror))
        return False, None

    # ---- recipe and files

    def fresh(self):
        self.path = None
        self.load(rm.recipe_new(self.machine.get(), self.cpu.get()), fit=True)

    def load(self, recipe, fit=False):
        self.machine.set(recipe["machine"])
        self.cpu.set(recipe.get("cpu", "68020"))
        self.machine_box.set(rm.MACHINES[recipe["machine"]])
        self.cpu_box.set(rm.CPUS[self.cpu.get()])
        self.name.set(recipe.get("name", ""))
        for k, o in self.outs.items():
            o["on"].set(False)
            o["size"].set("512 KB" if 512 in rm.FORMATS[k]["sizes"] else "1 MB")
        for o in recipe["outputs"]:
            if o.get("format") in self.outs:
                v = self.outs[o["format"]]
                v["on"].set(True)
                v["size"].set("1 MB" if o.get("size", rm.FORMATS[o["format"]]["sizes"][0]) == 1024 else "512 KB")
                if v["size"].get() == "1 MB":
                    self.low.set(LOWS.get(o.get("low", "file" if o["format"] == "cd32" else "copy"), LOWS["copy"]))
                    self.low_file = o.get("low file")
                if o["format"] == "eproms":
                    self.twice.set(o.get("twice", True))
                if o["format"] == "custom":
                    self.swap.set(o.get("swap", False))
                    self.split.set(o.get("split", False))
        self.build = None
        ok, b = self.attempt(rm.Build, recipe, self.rom.get() or None, self.parts.get() or None)
        if ok:
            self.build = b
            self.rom.set(os.path.abspath(b.rom) if b.rom else "")
            self.parts.set(os.path.abspath(b.parts))
            if fit:
                self.attempt(b.fit)
            self.tell("note", "%s: %d modules" % (b.known["title"], len(b.items)) if b.rom else "every module is ours, no old Kickstart ROM is needed")
        self.refresh()

    def recipe(self):
        """what the window shows, as a recipe"""
        r = self.build.to_recipe() if self.build else rm.recipe_new(self.machine.get(), self.cpu.get())
        outs = []
        for k, v in self.outs.items():
            if not v["on"].get():
                continue
            o = {"format": k}
            if v["size"].get() == "1 MB":
                o["size"] = 1024
                o["low"] = next(a for a, b in LOWS.items() if b == self.low.get())
                if o["low"] == "file":
                    o["low file"] = self.low_file
            if k == "eproms" and not self.twice.get():
                o["twice"] = False
            if k == "custom":
                o.update(swap=self.swap.get(), split=self.split.get())
            outs.append(o)
        return {**r, "name": self.name.get().strip(), "outputs": outs}

    def open(self, path, keep_rom=False, keep_parts=False):
        ok, r = self.attempt(rm.recipe_read, path)
        if ok:
            self.path = path
            if not keep_rom and r.get("rom") and os.path.exists(r["rom"]):
                self.rom.set("")
            if not keep_parts and r.get("parts") and os.path.isdir(r["parts"]):
                self.parts.set("")
            self.load(r)

    def save(self, path):
        if self.build and self.attempt(rm.recipe_write, path, self.recipe())[0]:
            self.path = path
            self.tell("note", "saved " + path)

    def reload(self):
        """another ROM or another drawer: the choices stay"""
        self.clear()
        self.load(self.recipe(), fit=self.build is None)

    def change_machine(self):
        self.machine.set(next(k for k, v in rm.MACHINES.items() if v == self.machine_box.get()))
        self.cpu.set(next(k for k, v in rm.CPUS.items() if v == self.cpu_box.get()))
        self.clear()
        if self.build and self.build.machine != self.machine.get():
            self.rom.set("")                                    # each machine has a ROM of its own
        self.fresh()

    def ask_open(self):
        p = filedialog.askopenfilename(title="Open a recipe", filetypes=[("Recipes", "*.json"), ("All files", "*")])
        if p:
            self.clear()
            self.open(p)

    def ask_save(self):
        p = filedialog.asksaveasfilename(title="Save the recipe", defaultextension=".json", initialfile=(self.name.get() or "openkick") + ".json",
                                         filetypes=[("Recipes", "*.json")])
        if p:
            self.save(p)

    def ask_rom(self):
        p = filedialog.askopenfilename(title="A 3.1 ROM, to use modules of it", filetypes=[("ROM images", "*.rom *.bin"), ("All files", "*")])
        if p:
            self.rom.set(p)
            ok, k = self.attempt(lambda: rm.kickroms.find(rm.kickroms.plain(rm.Build.read(p))))
            if ok and k["machine"] != self.machine.get():       # the ROM decides
                self.machine.set(k["machine"])
                self.build = None
            if ok:
                self.reload()

    def ask_parts(self):
        p = filedialog.askdirectory(title="The drawer with OpenKick's built modules", initialdir=self.parts.get() or None)
        if p:
            self.parts.set(p)
            self.reload()

    def ask_low(self):
        if self.low.get() == LOWS["file"]:
            self.low_file = filedialog.askopenfilename(title="512 KB for $E00000-$E7FFFF") or None
            if not self.low_file:
                self.low.set(LOWS["copy"])

    # ---- modules

    def refresh(self):
        keep = self.tree.selection()
        self.tree.delete(*self.tree.get_children())
        self.left = None
        b = self.build
        if b:
            ok, got = self.attempt(b.halves)
            where, self.left = got if ok else ({}, None)
            for r in b.rows:
                hit = rm.ours(r["name"], b.machine, b.cpu)
                try:
                    now, bad = (format(len(b.code(r)[0]), ",") if r["use"] != "out" else ""), ""
                except SystemExit as e:
                    now, bad = "?", str(e).replace("okrom: ", "")
                try:
                    mine = format(len(b.plain_code(r, "ours")[0]), ",") if hit else ""
                except SystemExit:
                    mine = "not built"
                note = bad or (os.path.basename(r["file"]) if r["use"] == "file" else hit[1] if hit and r["use"] == "ours" else
                               rm.SPARE.get(r["name"], "") if r["use"] == "out" else "")
                self.tree.insert("", "end", iid=r["name"], tags=(r["use"] if r["use"] in ("ours", "out") else "",), values=(
                    r["name"], USES[r["use"]], "yes" if r["packed"] and r["use"] != "out" else "",
                    ("lower", "upper")[where[r["name"]]] if r["name"] in where else "",
                    format(len(r["item"][2]), ",") if r["item"] and self.build.rom else "", mine, now, note))
            self.tree.selection_set([n for n in keep if self.tree.exists(n)])
        self.tree.heading("old", text="3.1, bytes" if b and b.rom else "")
        self.draw_bars()
        self.selected()

    def draw_bars(self):
        c = self.bars
        c.delete("all")
        w = c.winfo_width()
        left = getattr(self, "left", None)
        for i, (text, size) in enumerate((("Lower half", okrom.HALF), ("Upper half", okrom.HALF - okrom.FOOTER - okrom.SPLIT_HDR))):
            x0, x1 = 95, w - 190
            y = 2 + i * 20
            c.create_text(0, y + 7, text=text, anchor="w")
            c.create_rectangle(x0, y, x1, y + 14, fill=GREY, outline="")
            if left:
                n = left[i]
                c.create_rectangle(x0, y, x0 + (x1 - x0) * min(1, (size - n) / size), y + 14, fill=GREEN if n >= 0 else RED, outline="")
                c.create_text(w, y + 7, text="%s bytes %s" % (format(abs(n), ","), "free" if n >= 0 else "too many"), anchor="e", fill="black" if n >= 0 else RED)

    def picked(self):
        return [r for r in map(self.build.row, self.tree.selection()) if r] if self.build else []

    def selected(self):
        rows = self.picked()
        self.chosen.configure(text=rows[0]["name"] if len(rows) == 1 else "%d modules" % len(rows) if rows else "Select a module")
        same = {k: {r[k] for r in rows} for k in ("use", "packed")}
        self.use.set(same["use"].pop() if len(same["use"]) == 1 else "")
        self.packed.set(same["packed"] == {True})
        halves = {self.tree.set(r["name"], "half") for r in rows}
        self.half.set({"lower": "down", "upper": "up"}.get(halves.pop(), "") if len(halves) == 1 else "")

        def able(k):
            return bool(rows) and all({"3.1": r["item"] and self.build.rom, "ours": rm.ours(r["name"], self.build.machine, self.build.cpu), "file": len(rows) == 1,
                                       "out": r["name"] != "exec"}[k] for r in rows)
        for k, b in self.use_buttons.items():
            b.state(["!disabled" if able(k) else "disabled"])

    def change_use(self):
        use = self.use.get()
        rows = self.picked()
        path = None
        if use == "file" and rows:
            path = filedialog.askopenfilename(title="The module, an Amiga executable with one hunk")
        for r in rows:
            if use == "file" and not path:
                break
            r.update(use=use, file=path or r.get("file"))
        self.refresh()

    def change_packed(self):
        for r in self.picked():
            why = None
            if self.packed.get():
                ok, why = self.attempt(self.build.why_not_packed, r)
                if ok and not why:
                    ok, _ = self.attempt(self.build.code, r, None, True)
                if not ok:
                    continue
            if why:
                self.tell("error", "%s cannot be packed: %s" % (r["name"], why))
            else:
                r["packed"] = self.packed.get()
        self.refresh()

    def change_half(self):
        for r in self.picked():
            if r["name"] == "exec":
                self.tell("error", "exec has to stay at the start of the ROM")
                continue
            to = self.half.get()
            r["place"] = None if r["item"] and (r["item"][0] >= okrom.HALF) == (to == "up") else to
        self.refresh()

    def fit(self):
        if not self.build:
            return
        ok, moved = self.attempt(self.build.fit)
        if ok:
            self.tell("error" if moved is None else "note", "too much for 512 KB: pack modules or leave some out" if moved is None
                      else "moved to the other half: " + ", ".join(moved) if moved else "it fits already")
        self.refresh()

    def add(self):
        p = self.build and filedialog.askopenfilename(title="One more module, an Amiga executable with one hunk")
        if p:
            self.add_file(p)

    def add_file(self, p):
        name = os.path.splitext(os.path.basename(p))[0]
        if self.build.row(name):
            self.tell("error", "there is a module called %s already" % name)
            return
        r = dict(name=name, use="file", packed=False, place=None, file=p, item=None)
        if self.attempt(self.build.plain_code, r)[0]:
            self.build.rows.append(r)
            self.refresh()

    # ---- the end

    def check(self):
        """-> 'error', 'warning', 'note', or None if there is no image at all"""
        self.clear()
        if not self.build:
            self.tell("error", "no modules yet: choose the drawer with them")
            return None
        ok, got = self.attempt(self.build.image)
        ok2, found = self.attempt(self.build.check, *(got if ok else ()))
        for level, text in found or ():
            self.tell(level, text)
        if not ok or not ok2:
            return None
        levels = {x for x, _ in found}
        worst = next((x for x in ("error", "warning") if x in levels), "note")
        self.tell("note", {"error": "This image would not work.", "warning": "Try it in an emulator before you burn it.", "note": "Checks passed."}[worst])
        return worst

    def ask_write(self):
        worst = self.check()
        if worst in (None, "error"):
            return
        if worst == "warning" and not messagebox.askyesno("ROM maker", "The checks have warnings, see below. Write all the same?"):
            return
        p = filedialog.askdirectory(title="Where to?")
        if p:
            self.write(p)

    def write(self, folder):
        if self.busy:
            return None
        self.build.recipe = self.recipe()
        lines, end = [], []
        self.busy = True
        self.write_button.state(["disabled"])

        def work():                                             # the window stays alive; Tk itself is only used from its own thread
            try:
                rm.write_all(self.build, folder, True, lines.append)
            except SystemExit as e:
                end.append(str(e))
            except Exception as e:                              # a full disk, a file in use
                end.append("%s: %s" % (type(e).__name__, e))

        t = threading.Thread(target=work, daemon=True)

        def look():
            while lines:
                x = lines.pop(0)
                if x.startswith(("written", "read back")):
                    self.tell("note", x)
            if t.is_alive():
                self.root.after(100, look)
                return
            for x in end:
                self.tell("error", x)
            if not end:
                self.tell("note", "done: " + folder)
            self.busy = False
            self.write_button.state(["!disabled"])
        t.start()
        self.root.after(100, look)
        return t


def main(recipe=None, rom=None, parts=None):
    root = tk.Tk()
    if getattr(sys, "frozen", False) and sys.platform == "win32":
        root.iconbitmap(default=sys.executable)              # the program's own picture
    App(root, recipe, rom, parts)
    root.mainloop()
    return 0
