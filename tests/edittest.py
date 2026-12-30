#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""edittest.py ROM [SHOW] - keys typed into a Shell window in Copperline, with the line editor (out/Shell-Edit): every line writes what it became into a
file, which must hold what is expected. SHOW: also keeps out/boot/edit-*.png, what the window looked like. The same with the option off: 3.1's own editing."""
import concurrent.futures as cf
import os
import shutil
import sys

import boottest as b

EDIT = os.path.join(b.OUT, "Shell-Edit")
KEYS = {"TAB": ("0x42",), "STAB": ("0x42", "0x60"), "UP": ("0x4c",), "DOWN": ("0x4d",), "RIGHT": ("0x4e",), "LEFT": ("0x4f",), "SUP": ("0x4c", "0x60"), "SDOWN": ("0x4d", "0x60"),
        "SRIGHT": ("0x4e", "0x60"), "SLEFT": ("0x4f", "0x60"), "DEL": ("0x46",), "BS": ("0x41",), "RET": ("0x44",), "ESC": ("0x45",)}
CTRL = dict(zip("abcdefghijklmnopqrstuvwxyz\\", ("0x20 0x35 0x33 0x22 0x12 0x23 0x24 0x25 0x17 0x26 0x27 0x28 0x37 0x36 0x18 0x19 0x10 0x13 0x21 0x14 0x16 0x34 0x11 0x32 0x15 0x31 0x0d").split()))


def keys(t, script):
    """a list: text, (emulator option, seconds from now, ...), {KEY}, {^r}, a number: seconds to wait"""
    a = []
    for s in script:
        if isinstance(s, (int, float)):
            t += s * SLOW
        elif isinstance(s, tuple):               # the mouse and so on: options of the emulator, the time after the first word is from now
            a += [s[0], "%.2f" % (t + s[1] * SLOW), *s[2:]]
        elif s.startswith("{"):
            k = (CTRL[s[2]], "0x63") if s[1] == "^" else KEYS[s[1:-1]]
            for h in k[1:]:
                a += ["--key-after", "%.2f" % t, h, "300"]
            a += ["--key-after", "%.2f" % (t + .1), k[0], "60"]
            t += .45
        else:
            a += ["--type-after", "%.2f" % t, s]
            t += .11 * len(s) + .2
    return a, t


R = "{RET}"
SLOW = 2 if os.environ.get("MODEL") else 1                  # the small machines take their time
START = 12.0 if SLOW == 1 else 22.0
CASES = {                                        # name: (setup, keys, {file: text})
    "keys": ("", [
        "echo >test:a one tree", "{LEFT}", "{LEFT}", "{LEFT}", "h", R, 1,
        "cho >test:b two", "{SLEFT}", "e", "{SRIGHT}", "x", R, 1,
        "echo >test:c abc", "{BS}", "{LEFT}", "{DEL}", "z", R, 1,
        "echo >test:d aaa bbb", "{^w}", "ccc", "{^t}", "{^t}", R, 1,
        "junk echo >test:e y", "{^x}", "echo >test:e ok", R, 1,
        "echo >test:f 1 2", "{^o}", "{^k}", "{^y}", "{^y}", R, 1],
        {"a": "one three\n", "b": "twox\n", "c": "az\n", "d": "aaa ccc\n", "e": "ok\n", "f": "1 22\n"}),
    "history": ("Echo >S:Shell-History \"echo >test:old from the file\"\n", [
        "{UP}", "2", R, 1, "echo >test:a first", R, 1, "echo >test:b second", R, 1, "{UP}", "{UP}", "x", R, 1,
        "typed", "{UP}", "{DOWN}", "{^u}", "echo >test:c", "{SUP}", 1, "{^x}",
        "{^r}", "sec", R, 1, "echo >test:h", "{^r}", "sec", "{^c}", " kept", R, 1, "endcli", R, 2],
        {"old": "from the file2\n", "a": "firstx\n", "b": "second\n", "h": "kept\n"}),
    "tab": ("MakeDir \"RAM:My Drawer\" RAM:Other\nEcho >RAM:Other/thefile inside\nEcho >RAM:Other/thefile.info i\nEcho >\"RAM:My Drawer/x y\" spaced\n", [
        "type ram:oth", "{TAB}", "the", "{TAB}", ">test:a", R, 1,
        "type ram:my", "{TAB}", "x", "{TAB}", ">test:b", R, 1,
        "ech", "{TAB}", ">test:c done", R, 1,
        "versi", "{TAB}", ">test:d", R, 2,
        "cd ram:ot", "{TAB}", R, 1, "type the", "{TAB}", ">test:e", R, 1,
        "list s", "{TAB}", "{TAB}", 2, "{^x}", "echo >test:f after", R, 1],
        {"a": "inside\n", "b": "spaced\n", "c": "done\n", "e": "inside\n", "f": "after\n"}),
    "programs": ("", [                           # a program that asks gets the handler's own editing, and what was typed ahead
        "ask \"yes or no?\"", R, 1, "y", R, 1, "echo >test:a $rc", R, 1,
        "copy * test:b", R, 1, "typex", "{BS}", "d", R, "{^\\}", 1,
        "echo >test:c one +", R, .5, "two", R, 1,
        "wait 3", R, "echo >test:d ahead", R, 5,
        "abc", "{^c}", "echo >test:e e", R, 1,
        "ask \"again?\"", R, "n", R, "echo >test:f f", R, 3, "{^\\}", 2],
        {"a": "5\n", "b": "typed\n", "c": "one\n", "d": "ahead\n", "e": "e\n", "f": "f\n"}),
    "paste": ("C:ConClip\n", [                  # marked with the mouse, right Amiga C and V
        "echo >test:c PASTED", R, 1, "echo >test:d ", ("--mouse-to-after", 0, "222", "101"), 2.0, ("--click-after", 0, "left", "2000"), ("--mouse-after", .7, "60", "0"), 3,
        ("--key-after", 0, "0x67", "600"), ("--key-after", .2, "0x33", "60"), 1.5, ("--key-after", 0, "0x67", "600"), ("--key-after", .2, "0x34", "60"), 2.5, R, 1],
        {"c": "PASTED\n", "d": "t:c PASTE\n"}),
    "close": ("", ["echo >test:c one", R, 1, "abc", ("--mouse-to-after", 0, "25", "65"), ("--click-after", 2, "left", "100"), 6], {"c": "one\n"}),
    # without the editor, as any program sees it; with a real click: its qualifier makes the gadget's report longer than hancmp's made-up event
    "gadget": ("Echo >RAM:win \"Wait 7*NCopy CON:0/20/640/200/gadget/CLOSE RAM:g*NEcho >Test:d after\"\nRun >NIL: Execute RAM:win\n",
        [4, ("--mouse-to-after", 0, "25", "65"), ("--click-after", 2, "left", "100"), 6], {"d": "after\n"}),
    "memory": ("", ["alias x echo", R, "ec", "{TAB}", "a", R, 1, "endcli", R, 5] * 3, {}),
}


def one(rom, name, option):
    setup, script, want = CASES[name]
    a, t = keys(START, script)                    # Workbench opens its window first

    def prepare(disk):
        shutil.copy(EDIT, os.path.join(disk, "L"))
    auto = "FailAt 30\nSetEnv shell %s\n%sEcho >RAM:later \"Wait 4*NNewShell CON:0/20/640/200/Shell/CLOSE\"\nRun >NIL: Execute RAM:later\n" % (option, setup)
    if name == "memory":                         # three Shells one after the other: the first leaves the editor in memory, the others nothing
        one = "*NNewShell CON:0/20/640/200/Shell*NWait %d*NC:Avail >Test:m%d FLUSH"
        auto = "FailAt 30\nSetEnv shell %s\nEcho >RAM:later \"Wait 4%s\"\nRun >NIL: Execute RAM:later\n" % (option, "".join(one % (9 * SLOW, i) for i in (1, 2, 3)))
        a, t = keys(START, [])
        for i in range(3):
            a += keys(START + 9.3 * SLOW * i, script[:len(script) // 3])[0]
        t = START + 26 * SLOW
    model = os.environ.get("MODEL", "").split()
    how = dict(cpu=model[1], fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % model[0]), ('motherboard = "8M"\n', "")]) if model else {}
    test = b.boot(rom, "edit-%s%s" % (name, os.environ.get("MODEL", "").replace(" ", "-")), auto, [], t + 1, prepare, args=a, **how)
    bad = []
    for f, text in want.items():
        p = os.path.join(test, f)
        got = open(p, encoding="latin1").read() if os.path.exists(p) else "(no file)"
        if got != text:
            bad.append("  %s: %r, not %r" % (f, got, text))
    if name == "memory":
        free = [open(os.path.join(test, "m%d" % i)).read().split()[-3] if os.path.exists(os.path.join(test, "m%d" % i)) else "none" for i in (1, 2, 3)]
        if "none" in free or int(free[2]) > int(free[0]) + 128:        # once 120 bytes, then level (7 tried); the one between may still have a window being closed
            bad.append("  in use after each Shell: %s" % free)
    if name == "history":
        p = os.path.join(b.OUT, "boot", os.path.basename(os.path.dirname(test)), "sys", "S", "Shell-History")
        h = open(p, encoding="latin1").read() if os.path.exists(p) else "(none)"
        if not h.startswith("echo >test:old from the file\n") or not h.endswith("kept\nendcli\n"):
            bad.append("  the file: %r" % h)
    if name == "close" and not os.path.exists(os.path.join(b.OUT, "boot", os.path.basename(os.path.dirname(test)), "sys", "S", "Shell-History")):
        bad.append("  the Shell did not end: no history written")
    return bad


def main():
    rom = sys.argv[1]
    want = sys.argv[2:] or list(CASES)
    with cf.ThreadPoolExecutor(4) as ex:
        res = {n: ex.submit(one, rom, n, "edit") for n in want}
    wrong = 0
    for n, r in res.items():
        r = r.result()
        wrong += bool(r)
        print("%-10s %s" % (n, "ok" if not r else "WRONG"))
        print("\n".join(r) + "\n" if r else "", end="")
    return wrong


if __name__ == "__main__":
    sys.exit(main())
