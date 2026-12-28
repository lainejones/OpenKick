#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""scrlook.py [ROM] - tests/scrlook.c: real screens in many modes, photographed with 3.1's graphics calls and with ours (gfxpatch), and compared. Pictures in out/look. MODEL="A500Plus 68000": another machine. TELL=tell: also the copper lists"""
import concurrent.futures as cf, os, sys
from PIL import Image, ImageChops
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
from fstest import ROM, plain
OUT = os.path.join(b.OUT, "look"); N = 14
def run(ours, rom):
    m = os.environ.get("MODEL", "").split(); how = dict(cpu=m[1], fpu=False, machine=[('profile = "A4000"', 'profile = "%s"' % m[0]), ('motherboard = "8M"\n', 'fast = "8M"\n')]) if m else {}
    os.makedirs(OUT, exist_ok=True); args = []
    for i in range(N):      # no picture of an earlier run may count
        q = os.path.join(OUT, "%s%02d.png" % ("ours" if ours else "rom", i))
        if os.path.exists(q): os.remove(q)
    for i in range(N): args += ["--screenshot-after", str(30 + 6 * i + (7.5 if m[1] == "68000" else 5.5) if m else 20 + 3 * i + 2.5), os.path.join(OUT, "%s%02d.png" % ("ours" if ours else "rom", i))]
    t = b.boot(rom, "look%d" % ours, ("Test:gfxpatch\n" if ours else "Echo \"157 calls are ours\"\n") + "Stack 20000\nTest:scrlook >Test:out.txt %s\n" % (os.environ.get("TELL", "") + (" slow" if m else "")), [os.path.join(b.OUT, x) for x in ("scrlook", "gfxpatch")], 200 if m else 70, prepare=plain, args=args, **how)
    p = os.path.join(t, "out.txt"); return open(p, encoding="latin1").read() if os.path.exists(p) else "(nothing)"
rom = sys.argv[1] if len(sys.argv) > 1 else ROM
with cf.ThreadPoolExecutor(2) as ex: r = list(ex.map(lambda k: run(k, rom), (0, 1)))
print(r[0]); print(r[1])
for i in range(N):
    p = [os.path.join(OUT, "%s%02d.png" % (k, i)) for k in ("rom", "ours")]
    if not all(map(os.path.exists, p)): print(i, "no picture"); continue
    x, y = (Image.open(q).convert("RGB") for q in p); d = ImageChops.difference(x, y).getbbox() if x.size == y.size else "sizes"; print(i, "the same" if d is None else "DIFFERENT %s" % (d,))
