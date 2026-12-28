#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""toolloop.py ROM SEEDS - DiskRepair's check and writing in turn on three PFS3 volumes (Copperline, 30 rounds): none may hang, and what was written last must be on the disk 4 s later.
TOOLS=folder with another DiskRepair. For 3.2.3 also ROM=the same file. docs/diskrepair.md, "Letting go of a PFS3 drive"."""
import concurrent.futures as cf
import os
import random
import sys

import boottest as b
import fsvol
import pfscheck

V=["pfs-a","pfs-b","pfs-c"]; T=os.environ.get("TOOLS", b.OUT); rom=sys.argv[1]; N=30
def one(seed):
    r=random.Random(seed); s="FailAt 30\n"
    for i in range(N):
        d=r.randrange(3)
        for k in range(3): s+="Echo >V%d:f%d \"round %d\"\n"%(k,r.randrange(3),i)
        s+="Test:DiskRepair >NIL: V%d:\n"%d
        for k in range(3): s+="Echo >V%d:f%d \"round %d\"\n"%(k,r.randrange(3),i)
        s+="Echo >>Test:o \"%d\"\n"%i
    for k in range(3): s+="Echo >V%d:last \"the end\"\n"%k
    s+="Wait 4\n"
    data={v:open(os.path.join(fsvol.D,v+".vol"),"rb").read() for v in V}
    get,after,_=fsvol.boot("tl-%s-%s-%d"%(os.path.basename(T),os.path.basename(rom)[:9],seed),V,s,[os.path.join(T,"DiskRepair")],limit=80,data=data,rom=rom,seconds=36000)
    o=get("o"); bad=[]
    if "\nended" not in o: return seed,"HUNG after round "+o.strip()[-3:].strip()
    for v in V:
        f,t=pfscheck.check(after[v]); l=[e.get("data") for e in t.values() if e.get("name")==b"last"]
        if f: bad.append((v,f[:2]))
        if l!=[b"the end\n"]: bad.append((v,"last file not on the disk"))
    return seed,bad or "ok"
with cf.ThreadPoolExecutor(4) as ex:
    for x in ex.map(one, range(1,1+int(sys.argv[2]))): print(os.path.basename(T),os.path.basename(rom)[:9],*x,flush=True)
