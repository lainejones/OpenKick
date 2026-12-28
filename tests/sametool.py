#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""sametool.py OLD FIRST LAST - after a change that must change nothing: OLD (another build of DiskRepair) and out/DiskRepair repair the same damaged volumes, in vamos (run it in WSL). Disks and messages must
be the same, and the undo files must be of the same size. Only dates of new blocks may differ, by the seconds between the two, and the checksums of these blocks. JOBS=n: at once (8)."""
import concurrent.futures as cf
import os
import random
import shutil
import struct
import sys
import tempfile

import othertest as o
import repairtest as q
import fscheck


def dates(a, b):
    """is nothing else different but times (up to a minute later, whole or in one half: minutes, 1/50 s) and the checksums that follow from them?"""
    for i in range(0, len(a), 512):
        if a[i:i + 512] != b[i:i + 512]:
            w = [(struct.unpack(">L", a[j:j + 4])[0], struct.unpack(">L", b[j:j + 4])[0]) for j in range(i, i + 512, 4) if a[j:j + 4] != b[j:j + 4]]
            time = [(x, y) for x, y in w if 0 < y - x <= 3600 or not (x ^ y) & 0xffff and abs((x >> 16) - (y >> 16)) <= 3000 or not (x ^ y) >> 16 and abs(x - y) <= 3000]
            moved = sum(y - x for x, y in time)
            rest = [z for z in w if z not in time]
            if len(rest) > 1 or any((x - y - moved) % 2 ** 32 for x, y in rest):
                print([(hex(x), hex(y)) for x, y in w])
                return False
    return True


def one(x):
    v, seed = x
    r = random.Random("%s %d" % (v, seed))
    if isinstance(v, str):
        src = open(os.path.join(o.OUT, "vol", v + ".vol"), "rb").read()
        meta, _ = o.places(v, src)
        d = bytearray(src)
        for _ in range(r.choice([1, 2, 4])):
            o.damage(v, d, r, meta, len(src) // 512)
    else:
        src = open(os.path.join(o.OUT, "fs", "DOS%d.adf" % v), "rb").read()
        objs = {a["key"]: (p, a) for p, a in fscheck.check(src)[1].items() if p}
        heads = [880] + list(objs)
        d = bytearray(src)
        for _ in range(r.choice([1, 2, 4])):
            q.damage(d, r, heads, heads)
    got = []
    for tool in (sys.argv[1], os.path.join(o.OUT, "DiskRepair")):
        with tempfile.TemporaryDirectory() as t:
            shutil.copy(tool, os.path.join(t, "DiskRepair"))
            open(os.path.join(t, "d"), "wb").write(d)
            rc, say = o.run(t, "d", "REPAIR", "UNDO=u")
            u = os.path.join(t, "u")
            got.append((rc, say, os.path.exists(u) and os.path.getsize(u), open(os.path.join(t, "d"), "rb").read()))
    if got[0][:3] == got[1][:3] and dates(got[0][3], got[1][3]):
        return 0, x
    print("DIFFERENT", x, "rc", got[0][0], got[1][0], "messages", got[0][1] == got[1][1], "undo", got[0][2], got[1][2])
    return 1, x


if __name__ == "__main__":
    a, b = int(sys.argv[2]), int(sys.argv[3])
    with cf.ThreadPoolExecutor(int(os.environ.get("JOBS", 8))) as ex:
        res = list(ex.map(one, [(v, s) for s in range(a, b) for v in o.VOLS + [0, 1, 2, 3, 4, 5]]))
    print(len(res), "volumes,", sum(r[0] for r in res), "different")
