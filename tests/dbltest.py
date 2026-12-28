#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""dbltest.py [SEED] - our mathieeedoubbas.library in the emulator against the PC's own double arithmetic, to the last bit, with condition codes and registers: a 68000, a 68030 and
a 68040 without FPU, a 68030 with a 68882. Needs out/dblcmp and out/mathieeedoubbas.library. dbltest.py FILE ...: looks at answers from elsewhere.
A 68882 rounds twice when the result is below 2^-1022: such answers may be one unit off there."""
import collections
import concurrent.futures as cf
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
np.seterr(all="ignore")
N="Fix Flt Cmp Tst Abs Neg Add Sub Mul Div Floor Ceil".split()
def look(data, twice=False):
    q=np.frombuffer(data,dtype=">u4").reshape(-1,8).astype(np.uint64); op=q[:,0].astype(int)
    a=(q[:,1]<<np.uint64(32)|q[:,2]); b=(q[:,3]<<np.uint64(32)|q[:,4]); r=(q[:,5]<<np.uint64(32)|q[:,6]); fl=q[:,7].astype(int)
    A,B=a.view(np.float64),b.view(np.float64); bad=[]; n=collections.Counter(op.tolist())
    S=np.uint64(1<<63); w=r.copy(); hi=q[:,5]
    for o,f in ((6,np.add),(7,np.subtract),(8,np.multiply),(9,np.divide)):
        m=op==o; w[m]=f(A[m],B[m]).view(np.uint64)
    m=op==4; w[m]=a[m]&~S
    m=op==5; w[m]=a[m]^S
    m=op==1; w[m]=q[m,1].astype(np.uint32).astype(np.int32).astype(np.float64).view(np.uint64)
    m=op==10; w[m]=np.floor(A[m]).view(np.uint64)
    m=op==11; c=np.ceil(A[m]); c[c==0]=0.0; w[m]=c.view(np.uint64)
    isn=lambda x: np.isnan(x.view(np.float64))
    ok=(w==r)|(isn(w)&isn(r))
    if twice: ok|=(op>=8)&(op<=9)&((w&~S)<=np.uint64(1<<52))&(np.abs((w-r).astype(np.int64))<=1)
    def longs(m,v): ok[m]=hi[m]==(v.astype(np.int64)&0xffffffff).astype(np.uint64)
    m=(op==0)&~np.isnan(A); longs(m,np.trunc(np.clip(A[m],-2.0**31,2.0**31-1)))
    key=lambda x: np.where(x>>np.uint64(63), -(x&~S).astype(np.int64), (x&~S).astype(np.int64))
    m=op==2; longs(m,np.sign(np.where(key(a[m])>key(b[m]),1,np.where(key(a[m])<key(b[m]),-1,0))))
    m=op==3; longs(m,np.sign(key(a[m])))
    # condition codes: those of the upper long, V and C clear; registers as they were
    cc=np.where(hi>>np.uint64(31),8,np.where(hi==0,4,0)); okf=fl==cc
    for i in np.nonzero(~(ok&okf))[0]: bad.append("%s %016x %016x: %016x flags %x, should be %016x flags %x"%(N[op[i]],a[i],b[i],r[i],fl[i],w[i],cc[i]))
    return n,bad


OLD = dict(ROM="roms/A2000.40.63.rom", FASTMEM="8M")
LANES = [("68000", dict(OLD, MODEL="A500Plus 68000"), 2000), ("68030", dict(MODEL="A4000 68030", FASTMEM="8M"), 8000), ("68040", dict(MODEL="A4000 68040", FASTMEM="8M"), 8000), ("68030+68882", {}, 8000)]


def lane(j):
    i, (name, env, n), seed = j
    d = os.path.join(ROOT, "out", "boot", "blit-dbl%ddblcmp" % i, "test", "dbl.bin")
    if os.path.exists(d):
        os.remove(d)
    r = subprocess.run([sys.executable, os.path.join(HERE, "blittest.py"), "dblcmp", "Test:mathieeedoubbas.library", "map", str(seed + i), str(n)], capture_output=True, text=True, cwd=ROOT,
                       env={**os.environ, "LIMIT": "50", **env, "NAME": "dbl%d" % i, "FILES": "out/mathieeedoubbas.library"})
    if "ended" not in r.stdout or not os.path.exists(d):
        return name, 0, ["NOT FINISHED " + (r.stdout + r.stderr)[-200:]]
    n, bad = look(open(d, "rb").read(), "68882" in name)
    return name, sum(n.values()), bad + [x for x in r.stdout.split("\n") if "still in" in x]


def main():
    if len(sys.argv) > 1 and not sys.argv[1].isdigit():
        got = [(f, sum(n.values()), bad) for f in sys.argv[1:] for n, bad in [look(open(f, "rb").read())]]
    else:
        seed = int((sys.argv[1:] or ["1"])[0]) * 100
        with cf.ProcessPoolExecutor(4) as ex:
            got = list(ex.map(lane, [(i, l, seed) for i, l in enumerate(LANES)]))
    for name, n, bad in got:
        print("%-13s %d answers, %d wrong" % (name, n, len(bad)))
        print(*("    " + x for x in bad[:12]), sep="\n", end="\n" if bad else "")
    return any(b for *_, b in got)


if __name__ == "__main__":
    sys.exit(main())
