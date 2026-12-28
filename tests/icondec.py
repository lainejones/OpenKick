#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""icondec.py [fuzz ROUNDS] DRAWER ... - src/okicon/decode.c against tools/iconref.py on every icon in the drawers, on the PC (needs gcc, here in WSL), with the
address sanitizer. fuzz: every icon damaged ROUNDS times; only crashes and bad reads count then."""
import concurrent.futures as cf
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools"))
import iconref

OUT = os.path.join(HERE, "..", "out", "icondec")


def wsl(p):
    p = os.path.abspath(p).replace("\\", "/")
    return "/mnt/" + p[0].lower() + p[2:]


def ref(p):
    try:
        r = iconref.decode(open(p, "rb").read())
    except Exception:
        return None
    s = str(len(r))
    for _, _, w, h, x in r:
        c = 0
        for i in range(0, len(x), 4):
            c = c * 31 + (x[i + 3] << 24 | x[i] << 16 | x[i + 1] << 8 | x[i + 2]) & 0xFFFFFFFF
        s += " %dx%d %08x" % (w, h, c)
    return s


if __name__ == "__main__":
    a = sys.argv[1:]
    fuzz = 0
    if a[0] == "fuzz":
        fuzz, a = int(a[1]), a[2:]
    os.makedirs(OUT, exist_ok=True)
    files, seen = [], set()
    for r in a:
        for d, _, fs in os.walk(r):
            for f in fs:
                p = os.path.join(d, f)
                if f.lower().endswith(".info") and 0 < os.path.getsize(p) < 200000 and p.isascii():
                    h = hash(open(p, "rb").read())
                    if h not in seen:
                        seen.add(h)
                        files.append(p)
    n = max(2, (os.cpu_count() or 4) // 2)
    lists = []
    for i in range(n):
        q = os.path.join(OUT, "list%d.txt" % i)
        open(q, "w", newline="\n").write("".join(wsl(f) + "\n" for f in files[i::n]))
        lists.append(q)
    subprocess.run(["wsl", "-e", "bash", "-c", "cd %s && gcc -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -o ~/icondec tests/icondec.c src/okicon/decode.c" % wsl(os.path.join(HERE, ".."))], check=True)
    with cf.ThreadPoolExecutor(n) as ex:
        res = list(ex.map(lambda q: subprocess.run(["wsl", "-e", "bash", "-c", "~/icondec %s %d" % (wsl(q), fuzz)], capture_output=True, text=True), lists))
    bad = 0
    for r in res:
        if r.returncode:
            bad += 1
            print(r.stderr[:1500])
    if not fuzz:
        with cf.ProcessPoolExecutor(n) as ex:
            want = list(ex.map(ref, files, chunksize=20))
        for i in range(n):
            for f, g, w in zip(files[i::n], res[i].stdout.split("\n"), want[i::n]):
                if w is not None and g != w:
                    bad += 1
                    if bad < 15:
                        print("DIFFERS", f, "\n   C  ", g, "\n   ref", w)
    print("%d icons, %d rounds each, %d wrong" % (len(files), fuzz, bad))
    sys.exit(bad != 0)
