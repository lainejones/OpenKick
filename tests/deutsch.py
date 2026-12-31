#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""GERMAN=DRAWER python tests/deutsch.py NAME=ROM ... - the Workbench with the language "deutsch": chosen at the start, chosen later with menus and a window open, and MultiView with a picture
(locale.library writes into IntuitionBase then, docs/intuition.md). The screens side by side, a row for each ROM, in out/de.png. The Shell: GERMAN=DRAWER python tests/shelltest.py ...
DRAWER: a system with Locale/Catalogs/deutsch/Sys, Locale/Languages/deutsch.language and Prefs/Env-Archive/Sys/locale.prefs. These files are not ours, so they are not here."""
import sys, os, struct, shutil, concurrent.futures as cf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boottest as b
G = os.environ["GERMAN"]
T = os.path.join(b.OUT, "de")


def prefs():
    """locale.prefs of that system with one language: out/de/deutsch.prefs, english.prefs"""
    os.makedirs(T, exist_ok=True)
    p = open(G + "/Prefs/Env-Archive/Sys/locale.prefs", "rb").read()
    i = p.index(b"LCLE") + 8 + 16 + 32
    for l in ("deutsch", "english"):
        q = bytearray(p); q[i:i + 300] = l.encode().ljust(30, b"\0") + bytes(270)
        open(T + "/" + l + ".prefs", "wb").write(q)


def ilbm():
    w,h=64,32; row=[b"\xff\0"*4,b"\xf0"*8]; body=b"".join(row[0]+row[1] for _ in range(h)); c=lambda n,d:n+struct.pack(">I",len(d))+d+b"\0"*(len(d)&1)
    d=b"ILBM"+c(b"BMHD",struct.pack(">HHhhBBBBHBBhh",w,h,0,0,2,0,0,0,0,1,1,w,h))+c(b"CMAP",bytes([0xaa,0xaa,0xaa,0,0,0,255,255,255,0x66,0x88,0xbb]))+c(b"BODY",body); return b"FORM"+struct.pack(">I",len(d))+d
def prep(start):
    def f(s):
        D=lambda *a: os.path.join(s,*a)
        for x in ("Locale/Catalogs/deutsch/Sys","Locale/Languages","Prefs/Env-Archive/Sys"): os.makedirs(D(x),exist_ok=True)
        for x in os.listdir(G+"/Locale/Catalogs/deutsch/Sys"): shutil.copy(G+"/Locale/Catalogs/deutsch/Sys/"+x,D("Locale/Catalogs/deutsch/Sys",x))
        shutil.copy(G+"/Locale/Languages/deutsch.language",D("Locale/Languages/deutsch.language"))
        if start: shutil.copy(T+"/deutsch.prefs",D("Prefs/Env-Archive/Sys/locale.prefs"))
    return f
MENU=["--mouse-to-after","30","30","24","--click-after","31","right","60000"]
S={"pic":(1,"Run >NIL: C:IPrefs\nWait 2\nC:LoadWB\nWait 4\nStack 20000\nSYS:Utilities/MultiView >Test:o Test:pic.iff\nEcho \"rc $RC\" >>Test:o\nWhy >>Test:o\n",[]),
   "picen":(0,"Run >NIL: C:IPrefs\nWait 2\nC:LoadWB\nWait 4\nStack 20000\nSYS:Utilities/MultiView >Test:o Test:pic.iff\nEcho \"rc $RC\" >>Test:o\nWhy >>Test:o\n",[]),
   "late":(0,"Run >NIL: C:IPrefs\nWait 2\nC:LoadWB\nWait 8\nC:Copy >NIL: Test:deutsch.prefs ENV:Sys/locale.prefs\n",MENU),
   "open":(0,"Run >NIL: C:IPrefs\nWait 2\nC:LoadWB\nWait 14\nC:Copy >NIL: Test:deutsch.prefs ENV:Sys/locale.prefs\nWait 4\n",["--mouse-to-after","15","70","300","--click-after","16","left","100","--click-after","16.3","left","100"]),
   "start":(1,"Run >NIL: C:IPrefs\nWait 2\nC:LoadWB\n",MENU)}
def one(a):
    n,rom,k=a; st,s,x=S[k]; d=b.boot(rom,"de-%s-%s"%(n,k),s,[T+"/pic.iff",T+"/deutsch.prefs"],seconds=36,args=x,prepare=prep(st),limit=60); f=d+"/o"
    return n,k,open(f,encoding="latin1").read() if os.path.exists(f) else ""
if __name__ == "__main__":
    prefs(); open(T+"/pic.iff","wb").write(ilbm())
    J=[(*a.split("="),k) for a in sys.argv[1:] for k in S]
    with cf.ThreadPoolExecutor(8) as e: r=list(e.map(one,J))
    for x in r: print(x)
    from PIL import Image
    o=Image.new("RGB",(5*716,540*(len(J)//5)))
    for i,(n,k,_) in enumerate(r):
        q=b.OUT+"/boot/de-%s-%s.png"%(n,k)
        if os.path.exists(q): o.paste(Image.open(q).convert("RGB"),(i%5*716,i//5*540))
    o.resize((o.width//2,o.height//2)).save(b.OUT+"/de.png")
