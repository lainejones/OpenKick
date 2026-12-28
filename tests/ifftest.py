#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""ifftest.py [N] [show [K]] [LIB ...] - runs in WSL: tests/iffcmp.c in vamos with 3.1's iffparse.library and with ours, N random cases, then compares what
they printed. LIB: orig (39.2), v40 (40.1, put it at out/iff/v40.library), v45 (3.2's), ours; the default is v40 ours. Env: FROM (first case), MODE=evil (negative counts)"""
import concurrent.futures as cf
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "out")
sys.path.insert(0, HERE)
import rig

VAMOS = os.path.expanduser("~/amitools-venv/bin/vamos")
MODE = [os.environ["MODE"]] if os.environ.get("MODE") else []
STEP = 50


def wsl(p):
    return re.sub(r"^([A-Za-z]):[\\/]", lambda m: "/mnt/%s/" % m[1].lower(), p).replace("\\", "/")


def block(lib, a, b):
    """{case: text}; a case that takes the program down is noted and the next one starts it again"""
    d, res = os.path.join(OUT, "iff", lib), {}
    vol = tempfile.mkdtemp(prefix="iff")                                      # its RAM: disk; one for each block
    while a < b:
        try:
            x = subprocess.run([VAMOS, "-q", "--vols-base-dir", vol, "-s", "64", "-m", "4096", "iffcmp", "PROGDIR:iffparse.library", str(a), str(b)] + MODE, cwd=d, capture_output=True, timeout=6)
            x = (x.stdout + b"\n" + x.stderr).decode("latin1")
        except subprocess.TimeoutExpired as e:
            x = (e.stdout or b"").decode("latin1") + "\nHANGS"
        t = re.split(r"^=== (\d+)\n", x, flags=re.M)
        if a == 0:
            res[-1] = t[0].split("\n", 1)[1]
        for i in range(1, len(t), 2):
            res[int(t[i])] = t[i + 1]
        last = max([k for k in res if k >= 0], default=a)
        if "\nended" in x:
            m = re.search(r"^memory (-?\d+)", x, re.M)
            res[last] = res[last].split("\nmemory ")[0].rstrip()
            res["memory", a] = m[1]
            break
        what = re.search(r"\w+Error: .*|HANGS", x)
        res[last] = "CRASH " + (what[0] if what else x[-200:])
        a = max(a, last) + 1
    shutil.rmtree(vol, ignore_errors=True)
    return res


def run(lib, n, first=0):
    src = {"orig": os.path.join(wsl(rig.get("OK31")), "Libs/iffparse.library"), "v45": os.path.join(wsl(rig.get("SYS32")), "Libs/iffparse.library"), "v40": os.path.join(OUT, "iff/v40.library")}.get(lib, os.path.join(OUT, "iffparse.library"))
    d = os.path.join(OUT, "iff", lib)
    os.makedirs(d, exist_ok=True)
    shutil.copyfile(src, os.path.join(d, "iffparse.library"))
    shutil.copyfile(os.path.join(OUT, "iffcmp"), os.path.join(d, "iffcmp"))
    res = {}
    with cf.ThreadPoolExecutor(int(os.environ.get("JOBS", "8"))) as ex:
        for r in ex.map(lambda a: block(lib, a, min(a + STEP, first + n)), range(first, first + n, STEP)):
            res.update(r)
    return res


if __name__ == "__main__":
    arg = sys.argv[1:]
    n = int(arg.pop(0)) if arg and arg[0].isdigit() else 1000
    show = 0
    if arg and arg[0] == "show":
        arg.pop(0)
        show = int(arg.pop(0)) if arg and arg[0].isdigit() else 1
    libs = arg or ["v40", "ours"]
    res = [run(l, n, int(os.environ.get("FROM", "0"))) for l in libs]
    for l, r in zip(libs, res):
        c = [k for k in r if isinstance(k, int) and r[k].startswith("CRASH")]
        m = [(k[1], v) for k, v in r.items() if isinstance(k, tuple) and v != "0"]
        print("%s: %d cases, %d crashed %s, memory lost in %d blocks %s" % (l, sum(isinstance(k, int) and k >= 0 for k in r), len(c), c[:12], len(m), m[:4]))
        with open(os.path.join(OUT, "iff", l + ".txt"), "w") as f:
            for k in sorted(k for k in r if isinstance(k, int)):
                f.write("=== %d\n%s\n" % (k, r[k]))
    if len(res) == 2:
        a, b = res
        bad = [k for k in sorted(k for k in a if isinstance(k, int)) if a[k] != b.get(k) and not a[k].startswith("CRASH")]
        print("%d differences %s" % (len(bad), bad[:30]))
        for k in bad[:show]:
            p, q = a[k].split("\n"), b.get(k, "").split("\n")
            i = next((i for i in range(min(len(p), len(q))) if p[i] != q[i]), min(len(p), len(q)))
            print("--- case %d" % k)
            print("\n".join("    " + s[:300] for s in p[:i] if not re.match(r"   [0-9a-f]{20}", s))[-1800:])
            print("A:  " + "\nA:  ".join(s[:400] for s in p[i:i + 2]) + "\nB:  " + "\nB:  ".join(s[:400] for s in q[i:i + 2]))
        sys.exit(1 if bad or any(v.startswith("CRASH") for k, v in b.items() if k not in a or not a[k].startswith("CRASH")) else 0)
