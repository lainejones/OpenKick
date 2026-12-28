# SPDX-License-Identifier: MPL-2.0
# compares finished sets with 3.1's; the drawer title's volume numbers and the memory numbers are left out
import os,re,sys,glob,subprocess
from concurrent.futures import ThreadPoolExecutor as T
B="out/boot/wbs-"
def rd(p,pat):
    try: t=open(p,encoding="latin-1").read()
    except OSError: return None
    t=re.sub(r"\d+% full, [\d,]+[KM] free, [\d,]+[KM] in use|[\d,]+ (graphics|other) mem|c[io]s [0-9a-f]+| idcmp.*","#",t)
    return [l for l in t.split("\n") if re.search(pat,l) and not l.startswith("time")]
def one(a):
    t,n=a; A,X=B+t+n+"/test/",B+t+"x"+n+"/test/"; out=[]
    px=subprocess.run([sys.executable,"tests/wbpic.py",A+"pic",X+"pic"],capture_output=True,text=True).stdout.split("\n")[0]
    for f in sorted({os.path.basename(g) for g in glob.glob(A+"arg-*")+glob.glob(X+"arg-*")}):
        a,x=rd(A+f,"."),rd(X+f,".")
        if a!=x: out.append(f+": "+("missing" if a is None or x is None else " / ".join(f"{p} -> {q}" for p,q in zip(a,x) if p!=q)[:230]))
    a,x=rd(A+"look.txt","window '|screen title"),rd(X+"look.txt","window '|screen title")
    if a!=x: out.append("windows differ: "+str([l for l in (a or []) if l not in (x or [])])[:200]+str([l for l in (x or []) if l not in (a or [])])[:200])
    return f"{t} {n}: {px}"+"".join("\n    "+o for o in out)
S=[]
for t in sys.argv[1:]:
    ns=sorted(os.path.basename(d)[len("wbs-"+t+"x"):] for d in glob.glob(B+t+"x*") if os.path.isdir(d) and os.path.isdir(d.replace("wbs-"+t+"x","wbs-"+t,1))); S+=[(t,n) for n in ns]
with T(6) as e: print("\n".join(e.map(one,S)))
