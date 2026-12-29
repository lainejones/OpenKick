#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The ROM tool's window: open any Amiga ROM, see its modules, save them, change them, write the ROM again. The work is done in romsplit.py.
Needs Tk only."""
import os
import subprocess
import sys
import threading
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

import romsplit as rs

SURE = {rs.KNOWN: "known", rs.WORKED_OUT: "worked out", rs.UNSURE: "not sure"}
MEANS = {
    rs.KNOWN: "This module is in the table of known ones: where it begins and ends and which addresses are in it is certain.",
    rs.WORKED_OUT: "Not in the table. Where it begins and ends was worked out from the code, with clear signs.",
    rs.UNSURE: "Not in the table, and where it begins or ends is a guess. Fine to look at; try a ROM in an emulator before you burn it if this module was moved.",
}
TYPES = [("Amiga ROMs", "*.rom *.bin *.a500 *.a600 *.a1200 *.a2000 *.a3000 *.a4000"), ("All files", "*")]
WELCOME = """Open any Kickstart or other Amiga ROM image: it is taken apart into its modules, also when nobody has seen it before.

It may be plain, byte-swapped, one of a pair of chips (the other one is found by its name, or choose both), a 1 MB file with two ROMs in it, or an Amiga Forever file with your rom.key next to it."""


def size(n):
    return format(n, ",")


def told(f):
    """what goes wrong is said in the window"""
    def g(self, *a):
        try:
            return f(self, *a)
        except (rs.RomError, OSError) as e:
            self.say(str(e), True)
    return g


class Tool:
    def __init__(self, root):
        self.root, self.rom, self.edits, self.rows, self.busy = root, None, [], {}, False
        root.title("Amiga ROM tool")
        root.minsize(880, 560)
        style = ttk.Style(root)
        style.configure("Big.TButton", font=("", 11, "bold"), padding=(12, 7))
        style.configure("Title.TLabel", font=("", 13, "bold"))
        style.configure("Treeview", rowheight=22)
        self.page = f = ttk.Frame(root, padding=12)
        f.pack(fill="both", expand=True)

        bar = ttk.Frame(f)
        bar.pack(fill="x")
        self.b_open = ttk.Button(bar, text="Open a ROM...", style="Big.TButton", command=self.ask_open)
        self.b_split = ttk.Button(bar, text="Save all modules...", style="Big.TButton", command=self.ask_split)
        self.b_save = ttk.Button(bar, text="Save the ROM...", style="Big.TButton", command=self.ask_save)
        self.b_compare = ttk.Button(bar, text="Compare with...", style="Big.TButton", command=self.ask_compare)
        for b in (self.b_open, self.b_split, self.b_save, self.b_compare):
            b.pack(side="left", padx=(0, 8))

        self.title = ttk.Label(f, text="No ROM open", style="Title.TLabel")
        self.title.pack(anchor="w", pady=(12, 0))
        self.about = ttk.Label(f, text="", foreground="#666666", wraplength=1000, justify="left")
        self.about.pack(anchor="w")

        # the lower part first, so that a small window takes the room from the list
        self.log = tk.Text(f, height=6, wrap="word", state="disabled", relief="flat", background="#f6f6f6", padx=10, pady=8, font="TkDefaultFont")
        self.log.tag_configure("bad", foreground="#a3262a")
        self.log.pack(side="bottom", fill="x", pady=(8, 0))
        low = ttk.Frame(f)
        low.pack(side="bottom", fill="x", pady=(8, 0))
        self.b_one = ttk.Button(low, text="Save this module...", command=self.ask_one)
        self.b_replace = ttk.Button(low, text="Replace it...", command=self.ask_replace)
        self.b_remove = ttk.Button(low, text="Take it out", command=self.remove)
        self.b_add = ttk.Button(low, text="Add a module...", command=self.ask_add)
        self.b_undo = ttk.Button(low, text="Undo all changes", command=self.undo)
        for b in (self.b_one, self.b_replace, self.b_remove, self.b_add, self.b_undo):
            b.pack(side="left", padx=(0, 6))
        self.close = tk.BooleanVar(value=False)
        self.b_close = ttk.Checkbutton(low, text="Let modules move together to make room", variable=self.close, command=self.refresh)
        self.b_close.pack(side="right")

        box = ttk.Frame(f)
        box.pack(fill="both", expand=True, pady=(8, 0))
        cols = (("version", "Version", 80, "w"), ("place", "Where", 150, "w"), ("bytes", "Bytes", 80, "e"), ("found", "How sure", 100, "w"), ("change", "Change", 90, "w"))
        self.tree = ttk.Treeview(box, columns=[c[0] for c in cols], selectmode="extended")
        self.tree.heading("#0", text="Module", anchor="w")
        self.tree.column("#0", width=300, stretch=True)
        for c, text, width, anchor in cols:
            self.tree.heading(c, text=text, anchor=anchor)
            self.tree.column(c, width=width, anchor=anchor, stretch=False)
        self.tree.tag_configure("part", font=("", 10, "bold"))
        self.tree.tag_configure("free", foreground="#8a8a8a")
        self.tree.tag_configure("unsure", foreground="#9a5b00")
        self.tree.tag_configure("changed", foreground="#1f5fa8")
        scroll = ttk.Scrollbar(box, command=self.tree.yview)
        self.tree.configure(yscrollcommand=scroll.set)
        scroll.pack(side="right", fill="y")
        self.tree.pack(side="left", fill="both", expand=True)
        self.tree.bind("<<TreeviewSelect>>", lambda e: self.selected())
        root.bind("<Control-o>", lambda e: self.ask_open())
        self.say(WELCOME)
        self.able()

    kept = None                                                 # the module that was put in last

    # ------------------------------------------------------------ showing

    def say(self, text, bad=False):
        self.log.configure(state="normal")
        self.log.delete("1.0", "end")
        self.log.insert("end", text, "bad" if bad else "")
        self.log.configure(state="disabled")

    def picked(self):
        """[(edit, item)] of the chosen rows that are modules"""
        return [self.rows[i] for i in self.tree.selection() if i in self.rows and self.rows[i][1]["tags"]]

    def able(self):
        n, open_, changed = len(self.picked()), self.rom is not None and not self.busy, any(e.changed for e in self.edits)
        fixed = self.rom is not None and bool(self.edits[0].p["base"])
        for b, ok in ((self.b_open, not self.busy), (self.b_split, open_), (self.b_save, open_), (self.b_compare, open_), (self.b_one, open_ and n == 1),
                      (self.b_replace, open_ and n == 1), (self.b_remove, open_ and n > 0), (self.b_add, open_), (self.b_undo, open_ and changed),
                      (self.b_close, open_ and fixed)):
            b.state(["!disabled" if ok else "disabled"])

    def refresh(self, keep=None):
        """the list anew. An impossible change shows its reason and is left as it is, to be undone or helped"""
        self.tree.delete(*self.tree.get_children())
        self.rows, problem, notes = {}, None, []
        for e in self.edits:
            top = ""
            if len(self.edits) > 1:
                top = self.tree.insert("", "end", text=e.p["title"], open=True, tags=("part",))
            try:
                _, spots, warn = e.build(self.close.get() and e.changed)
                notes += warn
            except rs.NoRoom as err:
                problem = str(err)
                spots = err.spots + [(None, None, i) for i in err.left]
            except rs.RomError as err:
                problem = str(err)
                spots = [(i["at"], i["at"] + len(i["code"]), i) for i in e.items if i["at"] is not None] + [(None, None, i) for i in e.items if i["at"] is None]
            pos = 0
            for s, end, i in spots:
                if s is not None and s > pos:
                    self.free(top, e, pos, s)
                self.row(top, e, s, end, i, keep)
                pos = end if end is not None else pos
            if pos < len(e.p["data"]) and problem is None:
                self.free(top, e, pos, len(e.p["data"]))
        self.able()
        if problem:
            self.say(problem, True)
        elif notes:
            self.say("\n".join(notes))
        return problem is None

    def free(self, top, e, a, b):
        if b - a >= 4:
            self.tree.insert(top, "end", text="free", values=("", self.where(e, a, b), size(b - a), "", ""), tags=("free",))

    def where(self, e, a, b):
        return "$%06X - $%06X" % (e.p["base"] + a, e.p["base"] + b - 1)

    def row(self, top, e, s, end, i, keep):
        module = bool(i["tags"])
        moved = module and i["at"] is not None and s != i["at"]
        change = i["state"] or ("moved" if moved else "")
        tag = "changed" if change else "free" if not module else "unsure" if i["sure"] == rs.UNSURE else ""
        text = i["name"] if module else {"header": "jump at the middle", "footer": "check sum and vectors", "filling": "zeros"}.get(i["name"], "data, no module")
        n = self.tree.insert(top, "end", text=text, values=(rs.version(i) if module else "", "does not fit" if s is None else self.where(e, s, end),
                             size(len(i["code"])), SURE[i["sure"]] if module and not i["state"] else "", change), tags=(tag,))
        self.rows[n] = e, i
        if i is keep:
            self.kept = i
            self.tree.selection_set(n)
            self.tree.see(n)

    def selected(self):
        self.able()
        p = self.picked()
        if not p:
            return
        if len(p) == 1 and p[0][1] is self.kept:                # chosen by the program: what it said stays, until another one is chosen
            return
        self.kept = None
        if len(p) == 1:
            i = p[0][1]
            lines = ["%s   %s" % (i["name"], i["id"])]
            t = i["tags"][0]
            lines.append("Priority %d, version %d%s; %d addresses in it are adjusted when it is moved." % (
                t["pri"], t["ver"], ", also starts " + ", ".join(x["name"] or "?" for x in i["tags"][1:]) if len(i["tags"]) > 1 else "", len(i["rel"])))
            if i.get("pinned"):
                lines.append("It was linked as one piece with %s: both stay where they are, and one is of no use without the other." % ", ".join(i["pinned"]))
            lines.append(MEANS[i["sure"]] if not i["state"] else "From your file.")
            self.say("\n".join(lines))
        elif len(p) > 1:
            self.say("%d modules, %s bytes" % (len(p), size(sum(len(i["code"]) for _, i in p))))

    # ------------------------------------------------------------ opening

    def lost(self):
        """may the changes be thrown away?"""
        return not any(e.changed for e in self.edits) or messagebox.askyesno("Amiga ROM tool", "The changes are not saved. Open another ROM all the same?", parent=self.root)

    def ask_open(self):
        if self.busy or not self.lost():
            return
        f = filedialog.askopenfilenames(title="Open a ROM (for two chips' files choose both)", filetypes=TYPES)
        if f:
            self.open(*f)

    def open(self, *files):
        if len(files) > 2:
            self.say("Choose one file, or the two files of a pair of chips.", True)
            return None
        return self.work("Taking %s apart..." % os.path.basename(files[0]), lambda: rs.Rom(*files), self.show)

    def show(self, rom):
        self.rom = rom
        self.edits = [rs.Edit(p) for p in rom.parts]
        self.close.set(False)
        name = os.path.basename(rom.path)
        self.root.title("%s - Amiga ROM tool" % name)
        self.title.configure(text=" + ".join(p["title"] for p in rom.parts))
        self.about.configure(text="   ".join([name] + rom.did))
        self.refresh()
        mods = [m for p in rom.parts for m in p["modules"] if m["tags"]]
        n = {k: sum(m["sure"] == k for m in mods) for k in SURE}
        text = "%d modules: %s." % (len(mods), ", ".join("%d %s" % (n[k], SURE[k]) for k in SURE if n[k]))
        bad = [x for p in rom.parts for x in p["problems"]]
        self.say(text + ("\n" + "\n".join(x[0].upper() + x[1:] + "." for x in bad) if bad else "") + "\nChoose one to see more about it.", False)

    def work(self, text, job, then):
        """a job that takes a moment, away from the window"""
        if self.busy:
            return None
        self.busy = True
        self.say(text)
        self.able()
        got = {}

        def run():
            try:
                got["ok"] = job()
            except rs.RomError as e:
                got["error"] = str(e)
            except Exception as e:                              # a file that cannot be read, a full disk
                got["error"] = "%s: %s" % (type(e).__name__, e)
        t = threading.Thread(target=run, daemon=True)

        def look():
            if t.is_alive():
                self.root.after(40, look)
                return
            self.busy = False
            self.able()
            if "error" in got:
                self.say(got["error"][0].upper() + got["error"][1:].rstrip(".") + ".", True)
            else:
                then(got["ok"])
        t.start()
        self.root.after(40, look)
        return t

    # ------------------------------------------------------------ saving

    def ask_split(self):
        d = filedialog.askdirectory(title="Where shall the modules go? A folder with the ROM's name is made there")
        if d:
            self.split(os.path.join(d, os.path.splitext(os.path.basename(self.rom.path))[0] + " modules"))

    def split(self, folder):
        if os.path.exists(folder) and os.listdir(folder):
            self.say("%s is there already and not empty. Choose another place." % folder, True)
            return None

        def then(files):
            self.say("%d files in %s\nEvery module is an Amiga executable with its relocations. layout.txt says where each one was." % (len(files), os.path.normpath(folder))
                     + ("\nThese are the modules of the ROM as it was opened, without your changes." if any(e.changed for e in self.edits) else ""))
            self.reveal(folder)
        return self.work("Saving the modules...", lambda: rs.write(self.rom, folder), then)

    quiet = False                                               # the test does not want folders to open

    def reveal(self, folder):
        if self.quiet:
            return
        if sys.platform == "win32":
            os.startfile(folder)
        else:
            subprocess.Popen(["open" if sys.platform == "darwin" else "xdg-open", folder])

    def ask_one(self):
        e, i = self.picked()[0]
        f = filedialog.asksaveasfilename(title="Save " + i["name"], initialfile=rs.file_name(i))
        if f:
            self.save_one(i, f)

    @told
    def save_one(self, i, f):
        rs.okrom.hunk_write(f, i["code"], i["rel"])
        self.say("%s saved: %s" % (i["name"], os.path.normpath(f)))

    def ask_save(self):
        """which ROM, for what; then where"""
        w = tk.Toplevel(self.root)
        w.title("Save the ROM")
        w.transient(self.root)
        w.resizable(False, False)
        f = ttk.Frame(w, padding=16)
        f.pack()
        ttk.Label(f, text="What is the file for?", style="Title.TLabel").pack(anchor="w", pady=(0, 6))
        way, twice, part = tk.StringVar(value="plain"), tk.BooleanVar(value=False), tk.IntVar(value=-1)
        for k, text in rs.WAYS.items():
            ttk.Radiobutton(f, text=text, value=k, variable=way).pack(anchor="w", pady=2)
        ttk.Checkbutton(f, text="Write everything twice, for a chip with twice the room", variable=twice).pack(anchor="w", pady=(8, 0))
        if len(self.edits) > 1:
            ttk.Label(f, text="Which part?", style="Title.TLabel").pack(anchor="w", pady=(14, 6))
            ttk.Radiobutton(f, text="Everything in one file, as it was", value=-1, variable=part).pack(anchor="w", pady=2)
            for n, e in enumerate(self.edits):
                ttk.Radiobutton(f, text="Only " + e.p["title"], value=n, variable=part).pack(anchor="w", pady=2)
        g = ttk.Frame(f)
        g.pack(fill="x", pady=(16, 0))

        def go():
            w.destroy()
            name = os.path.splitext(os.path.basename(self.rom.path))[0] + ("-changed" if any(e.changed for e in self.edits) else "-copy")
            ext = ".rom" if way.get() == "plain" else ".bin"
            p = filedialog.asksaveasfilename(title="Save the ROM", initialfile=name + ext, defaultextension=ext)
            if p:
                self.save(p, way.get(), twice.get(), part.get())
        ttk.Button(g, text="Cancel", command=w.destroy).pack(side="right")
        ttk.Button(g, text="Save...", command=go).pack(side="right", padx=6)
        w.bind("<Escape>", lambda e: w.destroy())
        w.grab_set()
        return w

    def save(self, path, way="plain", twice=False, part=-1):
        if os.path.exists(path) and os.path.samefile(path, self.rom.path):
            self.say("That is the ROM you opened. Choose another name, so that it stays as it is.", True)
            return None
        together = self.close.get()                             # Tk is only used from its own thread

        def job():
            d, warn, end = b"", [], 0
            for n, e in enumerate(self.edits):
                if part in (-1, n):
                    if part == -1:
                        d += self.rom.image[end:e.p["start"]]
                        end = e.p["end"]
                    x, _, w = e.build(together and e.changed)
                    d += x
                    warn += w
            if part == -1:
                d += self.rom.image[end:]
            return rs.save_image(d, path, way, twice), warn

        def then(got):
            files, warn = got
            self.say("Written and read back: %s\nin %s%s" % (", ".join(os.path.basename(f) for f in files), os.path.dirname(os.path.abspath(files[0])),
                     "\n" + "\n".join(warn) if warn else ""))
        return self.work("Writing...", job, then)

    # ------------------------------------------------------------ changing

    def ask_replace(self):
        e, i = self.picked()[0]
        f = filedialog.askopenfilename(title="The new %s, an Amiga executable" % i["name"])
        if f:
            self.replace(e, i, f)

    @told
    def replace(self, e, i, f):
        new = e.replace(i, f)
        if self.refresh(new):
            other = new["name"].lower() != i["name"].lower()
            self.say("%s %s takes the place of %s %s.%s" % (new["name"], rs.version(new), i["name"], rs.version(i),
                     "\nIt is another module by its name: is that what you want?" if other else ""), other)

    def remove(self):
        p = self.picked()
        for e, i in p:
            e.remove(i)
        if self.refresh() and not self.log.get("1.0", "1.end").startswith("without"):
            self.say("Taken out: " + ", ".join(i["name"] for _, i in p))

    def ask_add(self):
        f = filedialog.askopenfilename(title="One more module, an Amiga executable")
        if f:
            self.add(f)

    @told
    def add(self, f):
        chosen = [self.rows[i][0] for i in self.tree.selection() if i in self.rows]
        e = chosen[0] if chosen else self.edits[-1]
        new = e.add(f)
        if self.refresh(new):
            self.say("%s %s added." % (new["name"], rs.version(new)))

    def undo(self):
        for e in self.edits:
            e.reset()
        self.close.set(False)
        self.refresh()
        self.say("Everything is as it was opened.")

    # ------------------------------------------------------------ comparing

    def ask_compare(self):
        f = filedialog.askopenfilenames(title="Compare with which ROM?", filetypes=TYPES)
        if f:
            self.compare(*f[:2])

    def compare(self, *files):
        def then(got):
            other, rows = got
            w = tk.Toplevel(self.root)
            w.title("Compare")
            w.geometry("760x560")
            f = ttk.Frame(w, padding=12)
            f.pack(fill="both", expand=True)
            same = sum(r[3] == "the same" for r in rows)
            ttk.Label(f, text="%d modules the same, %d not" % (same, len(rows) - same), style="Title.TLabel").pack(anchor="w")
            ttk.Label(f, text="First: %s\nSecond: %s" % (os.path.basename(self.rom.path), os.path.basename(other.path)), foreground="#666666").pack(anchor="w", pady=(2, 8))
            t = ttk.Treeview(f, columns=("a", "b", "c"))
            for c, text, width in (("#0", "Module", 280), ("a", "First", 110), ("b", "Second", 110), ("c", "", 160)):
                t.heading(c, text=text, anchor="w")
                t.column(c, width=width, anchor="w")
            t.tag_configure("same", foreground="#8a8a8a")
            for n, x, y, text in sorted(rows, key=lambda r: r[3] == "the same"):
                t.insert("", "end", text=n, values=(x, y, text), tags=("same",) if text == "the same" else ())
            s = ttk.Scrollbar(f, command=t.yview)
            t.configure(yscrollcommand=s.set)
            s.pack(side="right", fill="y")
            t.pack(fill="both", expand=True)
            w.bind("<Escape>", lambda e: w.destroy())
            self.say("Compared with %s: %d modules the same, %d not." % (os.path.basename(other.path), same, len(rows) - same))
            self.compared = w

        def job():
            other = rs.Rom(*files)
            return other, rs.compare(self.rom, other)
        return self.work("Comparing...", job, then)


def window(parent):
    """the tool in a window of its own, beside another program's"""
    top = tk.Toplevel(parent)
    top.geometry("1040x760")
    icon(top, False)
    return Tool(top)


def main(files=()):
    root = tk.Tk()
    root.geometry("1040x760")
    icon(root)
    tool = Tool(root)
    if files:
        root.after(50, lambda: tool.open(*files))
    root.mainloop()
    return 0


def icon(root, default=True):
    """the program's picture: the chip of the Amiga program's icon"""
    import rompicture
    colour = {1: "#202020", 2: "#e8e8e8", 3: "#3b67a2"}
    rows = [r for r in rompicture.picture() for _ in range(2)][2:-2]
    img = tk.PhotoImage(master=root, width=48, height=48)
    for y, row in enumerate(rows):
        for x, c in enumerate(row):
            if c:
                img.put(colour[c], (x, y))
    root.iconphoto(default, img)
    root.picture = img


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:3]))
