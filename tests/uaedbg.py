#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""uaedbg.py M.uae PORT STEP... - headless WinUAE with its debugger port (run it in WSL: needs the Unix build). Steps, in order:
run SECS | regs | mem ADDR LEN | mon COMMAND... (README_unix.md: screenshot PATH, disasm ADDR N, history on, history read N, input ...) | brk ADDR | cont SECS
Each step is one argument. Attached at the first step that is not run; cont lets it go on, until a breakpoint or SECS."""
import os
import re
import socket
import subprocess
import sys
import time

cfg, port = sys.argv[1], int(sys.argv[2])
home = os.path.expanduser("~/okp96/dbg%d" % port)
os.makedirs(home, exist_ok=True)
text = open(cfg, encoding="latin1").read() + "debugging_features=gdbserver\ngdb_port=%d\n" % port
open(home + "/m.uae", "w", encoding="latin1").write(text)
p = subprocess.Popen([os.environ.get("WINUAE", os.path.expanduser("~/winuae/build/winuae")), "-f", home + "/m.uae"], env=dict(os.environ, HOME=home), cwd=home, stdout=open(home + "/uae.log", "w"), stderr=subprocess.STDOUT)
s, buf = None, b""


def read(timeout=5):
    global buf
    s.settimeout(timeout)
    while True:
        m = re.search(rb"\$([^#]*)#..", buf, re.S)
        if m:
            buf = buf[m.end():]
            s.sendall(b"+")
            return m.group(1).decode("latin1")
        try:
            d = s.recv(65536)
        except socket.timeout:
            return None
        if not d:
            return None
        buf += d


def ask(t, timeout=5):
    s.sendall(b"$%s#%02x" % (t.encode(), sum(t.encode()) & 255))
    return read(timeout)


def mon(t):
    r, out = ask("qRcmd," + t.encode().hex(), 15), ""
    while r and r != "OK":
        if r.startswith("O"):
            out += bytes.fromhex(r[1:]).decode("latin1")
        elif re.fullmatch("([0-9a-f]{2})+", r) and not r.startswith("E"):
            return out + bytes.fromhex(r).decode("latin1")
        else:
            return out + r
        r = read(5)
    return out


try:
    for step in sys.argv[3:]:
        k, _, a = step.partition(" ")
        if k == "run":
            time.sleep(float(a))
            continue
        if not s:
            for i in range(50):
                try:
                    s = socket.create_connection(("127.0.0.1", port), 2)
                    break
                except OSError:
                    time.sleep(0.2)
            print("stop:", ask("?"))
        if k == "regs":
            r = ask("g")
            v = [r[i:i + 8] for i in range(0, 144, 8)]
            print("D", *v[:8], "\nA", *v[8:16], "\nSR", v[16], "PC", v[17])
        elif k == "mem":
            x, n = a.split()
            r = ask("m%s,%s" % (x, n)) or ""
            for i in range(0, len(r), 64):
                print("%06x" % (int(x, 16) + i // 2), " ".join(r[i + j:i + j + 8] for j in range(0, 64, 8)))
        elif k == "mon":
            print(mon(a))
        elif k == "brk":
            print("brk", a, ask("Z0,%s,2" % a))
        elif k == "cont":
            r = ask("c", float(a))
            if r is None:
                s.sendall(b"\x03")
                r = read(5)
            print("stop:", r)
finally:
    if s:
        s.close()
    p.terminate()
    time.sleep(0.5)
    p.kill()
