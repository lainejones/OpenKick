#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""exetest.py EXE RELEASE EMPTY-FOLDER [PICTURE.png] - the ROM maker's .exe, copied away from the sources and started without Python in reach:
the five images by command line, then the window: its "Make the ROM" button is pressed with the real mouse, for a fifth of a second. RELEASE/OpenKick-*.rom has to come out. Windows only."""
import ctypes
import json
import os
import shutil
import subprocess
import sys
import time
from ctypes import wintypes

HERE = os.path.dirname(os.path.abspath(__file__))
exe, release, away = map(os.path.abspath, sys.argv[1:4])
bad = 0


def expect(what, ok):
    global bad
    print(("ok    " if ok else "WRONG ") + what)
    bad += not ok


def same(path, name):
    return os.path.isfile(path) and open(path, "rb").read() == open(os.path.join(release, "OpenKick-%s.rom" % name), "rb").read()


if os.path.exists(away) and os.listdir(away):
    sys.exit(away + " is not empty")
os.makedirs(os.path.join(away, "home", "Documents"), exist_ok=True)
exe = shutil.copy(exe, away)
env = {k: v for k, v in os.environ.items() if k.upper() in ("SYSTEMROOT", "TEMP", "TMP", "WINDIR", "APPDATA", "LOCALAPPDATA")}
env.update(PATH=os.path.join(os.environ["SYSTEMROOT"], "System32"), USERPROFILE=os.path.join(away, "home"))
runs = []
for n in ("a4000", "a1200", "a2000", "a500", "cd32"):
    r = json.load(open(os.path.join(HERE, "..", "recipes", n + ".json"), encoding="utf-8"))
    r.pop("parts", None)
    p = os.path.join(away, n + ".json")
    json.dump(r, open(p, "w", encoding="utf-8"))
    runs.append((n, subprocess.Popen([exe, "make", p, os.path.join(away, "made")], env=env, cwd=away)))
for n, p in runs:
    try:
        code = p.wait(60)
    except subprocess.TimeoutExpired:
        p.kill()
        code = "no end"
    expect("%s by command line, code %s" % (n, code), code == 0 and same(os.path.join(away, "made", n + ".rom"), n))

u = ctypes.windll.user32
u.SetProcessDPIAware()
CALL = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
u.PostMessageW.argtypes = (wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM)
u.SetWindowPos.argtypes = (wintypes.HWND, wintypes.HWND, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, wintypes.UINT)


def rect(h):
    r = wintypes.RECT()
    u.GetWindowRect(h, ctypes.byref(r))
    return r


def windows(parent=None):
    l = []
    f = CALL(lambda h, _: l.append(h) or True)
    u.EnumChildWindows(parent, f, 0) if parent else u.EnumWindows(f, 0)
    return l


def title(h):
    t = ctypes.create_unicode_buffer(200)
    u.GetWindowTextW(h, t, 200)
    return t.value


before = {h for h in windows() if title(h) == "OpenKick ROM maker"}
p = subprocess.Popen([exe], env=env, cwd=away)
t0, top = time.time(), None
while time.time() - t0 < 30 and not top:
    time.sleep(.2)
    top = next((h for h in windows() if title(h) == "OpenKick ROM maker" and h not in before and u.IsWindowVisible(h)), None)
expect("the window opens, %.1f s" % (time.time() - t0), top is not None)
if top:
    time.sleep(1.5)
    # the big button: the largest of those that are higher than 30 and at most a third as wide as the window
    k = [(rect(h), h) for h in windows(top) if u.IsWindowVisible(h)]
    w = rect(top).right - rect(top).left
    k = [(r, h) for r, h in k if 30 < r.bottom - r.top < 90 and 60 < r.right - r.left < w / 2.5 and not windows(h)]
    r, h = max(k, key=lambda x: (x[0].bottom - x[0].top) * (x[0].right - x[0].left))
    u.SetWindowPos(top, -1, 0, 0, 0, 0, 0x13)                   # Tk asks where the real mouse is: borrow it for a moment
    time.sleep(.3)
    was = wintypes.POINT()
    u.GetCursorPos(ctypes.byref(was))
    u.SetCursorPos((r.left + r.right) // 2, (r.top + r.bottom) // 2)
    time.sleep(.1)
    u.mouse_event(2, 0, 0, 0, 0)
    time.sleep(.05)
    u.mouse_event(4, 0, 0, 0, 0)
    time.sleep(.05)
    u.SetCursorPos(was.x, was.y)
    made = os.path.join(away, "home", "Documents", "OpenKick", "openkick-a1200.rom")
    t0 = time.time()
    while time.time() - t0 < 20 and not os.path.exists(made[:-4] + ".txt"):
        time.sleep(.2)
    time.sleep(1)
    expect("its button makes the A1200's image", same(made, "a1200"))
    if len(sys.argv) > 4:
        from PIL import ImageGrab
        r = rect(top)
        ImageGrab.grab((r.left, r.top, r.right, r.bottom), all_screens=True).save(sys.argv[4])
    u.PostMessageW(top, 0x10, 0, 0)
    try:
        expect("closes, code %d" % p.wait(10), p.returncode == 0)
    except subprocess.TimeoutExpired:
        expect("closes", False)
q = subprocess.Popen([exe, "--all"], env=env, cwd=away)          # the window with every setting
t0, big = time.time(), None
while time.time() - t0 < 30 and not big:
    time.sleep(.2)
    big = next((h for h in windows() if title(h) == "OpenKick ROM maker" and h not in before and h != top and rect(h).right - rect(h).left > 900), None)
time.sleep(1)
expect("--all: the large window opens and stays", big is not None and q.poll() is None)
if big:
    u.PostMessageW(big, 0x10, 0, 0)
    try:
        expect("closes, code %d" % q.wait(10), q.returncode == 0)
    except subprocess.TimeoutExpired:
        expect("closes", False)
if q.poll() is None:
    subprocess.run(["taskkill", "/t", "/f", "/pid", str(q.pid)], capture_output=True)
if p.poll() is None:
    subprocess.run(["taskkill", "/t", "/f", "/pid", str(p.pid)], capture_output=True)
print("%d wrong" % bad)
sys.exit(1 if bad else 0)
