# SPDX-License-Identifier: MPL-2.0
# the files a scene left behind, ours against 3.1's. Dates: only whether they are of now or kept
import re, os
BASE={}
def when(l,x):
    """now or kept: files on the emulator's Test: drive are 6 hours ahead of its clock, so a time near that of RAM:ENV is a new one. Days do not matter"""
    if x not in BASE:
        m=re.search(r"^ENV .*?(\d\d):(\d\d):\d\d",open(x+"/test/ram.txt",encoding="latin-1").read(),re.M); BASE[x]=int(m[1])*60+int(m[2]) if m else None
    m=re.search(r"(\d\d):(\d\d):\d\d",l)
    if BASE[x] is None or not m: return " now" if "Today" in l else " kept"
    d=(int(m[1])*60+int(m[2])-BASE[x])%1440; return " now" if d<60 or d>1380 else " kept"
import sys,glob,os
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from wbfiles import tree
for t in sys.argv[1:]:
    for d in sorted(glob.glob("out/boot/wbs-%sx*"%t)):
        n=os.path.basename(d)[len("wbs-"+t+"x"):]; o="out/boot/wbs-%s%s"%(t,n)
        if not os.path.isdir(d) or not os.path.isdir(o): continue
        out=[]
        for sub in("test","sys"):
            a,b=({k:v for k,v in tree(x+"/"+sub).items() if "ENV" not in k and "/T/" not in k and "Prism" not in k and ".uaem" not in k} for x in(o,d))
            out+=["  %-28s 3.1: %-70s ours: %s"%(k,a.get(k,"-"),b.get(k,"-")) for k in sorted(set(a)|set(b)) if a.get(k)!=b.get(k)]
        r=[]
        for x in(o,d):
            try: r.append(sorted(" ".join(l.split()[:3])+when(l,x) for f in("ram.txt",) for l in open(x+"/test/"+f,encoding="latin-1") if "rwed" in l or "rw-d" in l or "----" in l))
            except OSError: r.append(None)
        if r[0]!=r[1]: out.append("  RAM: 3.1 %s\n       ours %s"%([l for l in r[0] or [] if l not in(r[1] or [])],[l for l in r[1] or [] if l not in(r[0] or [])]))
        print(t,n,"files same" if not out else "\n"+"\n".join(out))
