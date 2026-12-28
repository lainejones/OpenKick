#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""lencmp.py FILE... - does tools/m68klen.py walk through code as objdump does, and does tools/check060.py find the same instructions?
Run under WSL (needs m68k-amigaos-objdump). Both walk through strings and tables as if they were code and may leave them at different places, so
only the findings that check060 is sure of are compared (64 bit mul/div, cas2), not those it marks (data?)."""
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import check060
import m68klen

OBJDUMP = "/opt/amiga/bin/m68k-amigaos-objdump"


def objdump(code):
    with tempfile.NamedTemporaryFile(delete=False) as f:
        f.write(code)
    out = subprocess.run([OBJDUMP, "-D", "-b", "binary", "-m", "m68k:68020", f.name], capture_output=True, text=True, check=True).stdout
    os.unlink(f.name)
    got = []
    for line in out.splitlines():
        m = re.match(r"\s*([0-9a-f]+):\t((?:[0-9a-f]{4} ?)+)\s*(?:\t(.*))?$", line)
        if m and m.group(3):
            got.append((int(m.group(1), 16), [int(x, 16) for x in m.group(2).split()], m.group(3)))
        elif m:                                                 # the rest of a long one
            got[-1][1].extend(int(x, 16) for x in m.group(2).split())
    return got


rc = both = sure = 0
for path in sys.argv[1:] or sys.exit(__doc__):
    for code in check060.code_hunks(open(path, "rb").read()):
        a = {at: len(w) for at, w in m68klen.walk(code)}
        b = {at: (len(w), t) for at, w, t in objdump(code)}
        # .short is what objdump could not read
        diff = [(at, a[at], b[at]) for at in sorted(a.keys() & b.keys()) if a[at] != b[at][0] and not b[at][1].startswith((".short", "0x"))]
        found = {at for at, t in check060.bad(code) if check060.surely(t)}
        theirs = {at for at, w, t in objdump(code) if w[0] & 0xFF80 == 0x4C00 and len(w) > 1 and w[1] & 0x0400
                  or w[0] in (0x0CFC, 0x0EFC)}
        both += len(a.keys() & b.keys())
        if diff or found != theirs:
            print("%s: %d of %d lengths differ %s; only ours %s; only objdump's %s" % (os.path.basename(path), len(diff), len(b),
                  ["$%x %d %d %s" % (x, y, z[0], z[1]) for x, y, z in diff[:6]], [hex(x) for x in sorted(found - theirs)],
                  ["$%x %s" % (x, b[x][1]) for x in sorted(theirs - found)]))
        sure += len(theirs)
        rc |= found != theirs
print("%d instructions at the same places; %s" % (both, "FINDINGS DIFFER" if rc else "check060 finds the same %d" % sure))
sys.exit(rc)
