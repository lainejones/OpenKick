#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""wbtest.py ROM - scenes in 3.1's Workbench and in ours (out/workbench.library) in Copperline, by mouse and keyboard, eight machines at a time; then
the screens are compared pixel by pixel (wbpic.py). Known: 3.1's numbers for disks over 4 GB are wrong, ours are right.
wbtest.py ROM SET - one set only: o, l, m, mem, p (starting programs), q (menus), r (Execute, Quit), s (more menus), v (several icons), n (memory after starts), w (waiting in WBStartup) for 3.1, with an x behind it ours. All of it: out/boot/wbs-SETSCENE/, pictures out/tmp/wbs-SET.png"""
import sys,os,concurrent.futures as cf
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); import boottest as b, subprocess
R=sys.argv[1]
TAG=sys.argv[2] if len(sys.argv)>2 else ''
os.makedirs(os.path.join(b.OUT,"tmp"),exist_ok=True)
s=os.path.join(b.OUT,"wbs.s")
open(s,"w",newline="\n").write("FailAt 30\nC:Wait 52\nC:Avail FLUSH >Test:avail.txt\nTest:wbspy PIC Test:pic\nTest:wbspy LOOK >Test:look.txt\nTest:wbspy SHOW >Test:log.txt\nEcho end >>Test:log.txt\n")
def ch(t,k): return ["--key-after",str(t),"rami","500","--press-after",str(t+0.2),k]
def dbl(t,x,y): return ["--mouse-to-after",str(t),str(x),str(y),"--click-after",str(t+1),"left","80","--click-after",str(t+1.3),"left","80"]
def clk(t,x,y): return ["--mouse-to-after",str(t),str(x),str(y),"--click-after",str(t+1),"left","80"]
def M(x,y): return round(14.5+1.07*x),2*y+14                      # a pixel of the Amiga's screen in the emulator's picture
def I(x,y): return M(54+x+14,61+y+8)                               # an icon of ours at x, y in the window of Test:
def icon(name,typ,x,y,tool=None,tt=(),stack=4096,w=28,h=12):
    """an icon file: a plain box"""
    import struct
    st=lambda t: struct.pack(">I",len(t)+1)+t.encode("latin1")+b"\0"
    d=struct.pack(">HHIhhHHHHHIIIIIHI",0xe310,1,0,0,0,w,h+1,4,3,1,1,0,0,0,0,0,1)+struct.pack(">BBIIiiIII",typ,0,1 if tool is not None else 0,1 if tt else 0,x,y,1 if typ==2 else 0,0,stack)
    if typ==2: d+=struct.pack(">hhhhBBIIIIIIIhhhhHii",200,100,300,90,0,0,0,0,0,0,0,0,0,90,40,-1,-1,1,0,0)
    row=(w+15)//16*2; d+=struct.pack(">hhHHHIBBI",0,0,w,h,2,1,3,0,0)+(b"\x55"*row+b"\xaa"*row)*(h//2)+b"\0"*row*h
    if tool is not None: d+=st(tool)
    if tt: d+=struct.pack(">I",4*(len(tt)+1))+b"".join(map(st,tt))
    p=os.path.join(b.OUT,"tmp","wbicons"); os.makedirs(p,exist_ok=True); p=os.path.join(p,name+".info"); open(p,"wb").write(d); return p
ICONS=[icon("proj",4,10,2,"Test:wbarg"),icon("two",4,70,2,"wbarg"),icon("tool",3,130,2,None,("TOOLPRI=3","X=1"),20000),icon("nodef",4,190,2),icon("gone",3,250,2),icon("badtool",4,310,2,"Nope"),icon("small",3,10,36,None,(),1000),icon("draw",2,70,36),icon("slowly",3,250,36)]
def big():
    p=os.path.join(b.OUT,'tmp','big'); open(p,'wb').write(bytes(range(256))*4096); return p
def trash():
    p=os.path.join(b.OUT,'tmp','Trashcan2'); i=bytearray(open(icon('trash',2,190,36),'rb').read()); i[48]=5; open(p,'wb').write(i); return p
START=[icon("w%d"%k,3,10,2,None,("WAIT=%d"%k,)) for k in(0,3,20)]+[icon("s-first",3,10,2,None,("STARTPRI=5","DONOTWAIT")),icon("s-slow1",3,10,2,None,("STARTPRI=1","WAIT=3")),icon("s-slow2",3,10,2),icon("s-last",3,10,2,None,("STARTPRI=-5","DONOTWAIT"))]
MANY='C:Copy Test:wbarg Test:slowly\nC:Copy Test:wbarg Test:tool\nC:Copy Test:wbarg Test:small\nEcho x >Test:proj\nEcho x >Test:two\nEcho x >Test:nodef\nEcho x >Test:badtool\nC:MakeDir Test:draw\n'
WBST='C:MakeDir SYS:WBStartup\n'+"".join('C:Copy Test:wbarg SYS:WBStartup/%s\nC:Copy Test:%s.info SYS:WBStartup/%s.info\nC:Delete Test:%s.info\n'%(n,n,n,n) for n in("s-first","s-slow1","s-slow2","s-last"))
def rk(t,ch): return ["--key-after",str(t),"rami","700","--type-after",str(t+0.2),ch]
def pull(t,x,y): return ["--mouse-to-after",str(t),str(x),"24","--click-after",str(t+0.5),"right","1500","--mouse-to-after",str(t+1.2),str(x),str(y)]   # menu at x, item at height y
TEST=(45,165); RAM=(45,88); WB=(60,295)
OT=dbl(32,*TEST); TOOL=(205,410)
MEM=[]
for k in range(6): MEM+=dbl(31+k*3.4,*TEST)+["--mouse-to-after",str(31+k*3.4+1.9),"81","125","--click-after",str(31+k*3.4+2.4),"left","80"]
DR=lambda t,x,y,X,Y:["--mouse-to-after",str(t),str(x),str(y),"--key-after","0.1","f10","10"]
OI=lambda x,y,t=38:OT+dbl(t,*I(x,y))
def J(x,y): return M(4+x+14,22+y+8)
def drag(t,a,b,hold=2500): return ["--mouse-to-after",str(t),*map(str,a),"--click-after",str(t+0.5),"left",str(hold)]+sum([["--mouse-to-after",str(t+1+k*0.2),str(a[0]+(b[0]-a[0])*k//5),str(a[1]+(b[1]-a[1])*k//5)] for k in range(1,6)],[])
def snapw(t,y,hold=2500): return ["--mouse-to-after",str(t),"140","24","--click-after",str(t+0.5),"right",str(hold),"--mouse-to-after",str(t+1),"140","154","--mouse-to-after",str(t+1.4),"300","154","--mouse-to-after",str(t+1.8),"300",str(154+y-46)]
APP={"early":"ijk m l","late":"4 ijk l","dbl":"4 ijl","sel":"4 ijl","item":"4 mnl","item0":"4 mnl","removed":"4 i j k m n w 6 I J M W l","tools":"4 mnl","upd":"38 u d l","updno":"38 U D l","changed":"38 c l","reset":"4 ijmnl","quit":"4 jl","openkey":"4 jl","dropicon":"4 jl","dropwin":"4 wl","put":"40 p l","del":"40 q l","same":"42 v l","sameopen":"42 v l","goneopen":"42 x l","ask":"37 ijm l","askgone":"4 ijm 36 IJM l","openapp":"4 jl","dblmix":"4 jl","itemapp":"4 jml","backdrop":"4 ijl","open2":"4 ijl","update":"4 ijl","close":"4 ijmnw 3","many":"4 ijkmnw 2 IJKMNW 2 ijkmnw 2 IJKMNW l"}
def SH(*p,n=2):
    """icons one after the other with Shift, the last one twice"""
    r=OT+clk(37,*I(*p[0]))+["--key-after","39","lshift","6000"]
    for k,q in enumerate(p[1:-1]): r+=clk(39.4+k*1.6,*I(*q))
    t=39.4+(len(p)-2)*1.6
    return r+(dbl if n==2 else clk)(t,*I(*p[-1]))
SETS={"p":{"proj":OI(10,2),"two":OT+clk(37,*I(10,2))+["--key-after","39","lshift","3500"]+dbl(39.5,*I(70,2)),"tool":OI(130,2),"nodef":OI(190,2),"gone":OI(250,2),"badtool":OI(310,2),"small":OI(10,36),"exe":ch(33,"e")+["--type-after","36","List RAM:","--press-after","40","return"]},
"r":{"cd":ch(33,"e")+["--type-after","36","CD","--press-after","40","return"],"badcmd":ch(33,"e")+["--type-after","36","Nope","--press-after","40","return"],"never":[],"backdrop":ch(33,"b"),
 "quitok":ch(34,"q")+["--mouse-to-after","37","44","122","--click-after","38","left","80"],"quitrun":OI(250,36,34)+ch(39,"q"),"several":SH((130,2),(70,36),(10,36)),"openkey":OT+clk(37,*I(130,2))+ch(41,"o")},
"s":{"reset":pull(33,266,46),"reset2":OT+dbl(35,*I(70,36))+pull(38,266,46),"parent":OT+dbl(37,*I(70,36))+pull(42,140,64),"parent2":OT+dbl(37,*I(70,36))+clk(40,81,125)+clk(42,450,225)+pull(44,140,64),"again":ch(34,"q")+["--mouse-to-after","37","44","122","--click-after","38","left","80"],"last":OI(190,2)+["--mouse-to-after","42","500","80","--click-after","43","left","80"]+pull(44,60,118),"all":OT+ch(37,"a"),"updall":dbl(32,*TEST)+clk(37,*WB)+pull(40,60,100)},
"n":{"run1":OI(130,2),"run4":OI(130,2)+sum([["--click-after",str(43+k*2),"left","80","--click-after",str(43.3+k*2),"left","80"] for k in range(3)],[])},
"a":{"early":[],"late":[],"dbl":dbl(33,*J(500,60)),"sel":clk(33,*J(500,60)),"item":OT+clk(37,*I(10,2))+["--key-after","39","lshift","3000"]+clk(39.4,*I(70,36))+pull(43,266,64),"item0":pull(33,266,82),"removed":[],"tools":["--mouse-to-after","43","266","24","--click-after","43.5","right","60000"]},
"b":{"upd":OT,"updno":OT,"changed":OT,"reset":pull(33,266,46),"quit":ch(34,"q"),"openkey":OT+clk(37,*I(10,2))+["--key-after","39","lshift","3000"]+clk(39.4,*J(500,60))+ch(44,"o"),"dropicon":OT+drag(38,I(10,2),J(500,60)),"dropwin":OT+drag(38,I(10,2),M(500,200))},
"c":{"openapp":clk(33,*J(500,60))+ch(36,"o"),"dblmix":OT+clk(37,*I(10,2))+["--key-after","39","lshift","4000"]+dbl(39.4,*J(500,60)),"itemapp":OT+clk(37,*I(10,2))+["--key-after","39","lshift","3000"]+clk(39.4,*J(500,60))+pull(43,266,64),"backdrop":ch(33,"b"),
 "open2":clk(31,*J(500,60))+["--key-after","33","lshift","3000"]+clk(33.4,45,230)+ch(38,"o"),"update":pull(33,60,100),"close":[],"many":[]},
"d":{"put":OT,"del":OT,"same":OT+clk(37,*I(10,2)),"sameopen":OT+dbl(37,*I(70,36)),"goneopen":OT+dbl(37,*I(70,36)),"ask":ch(33,"e"),"askgone":ch(36,"e")},
"e":{"place":OT+drag(38,I(10,2),I(150,60)),"rootmove":drag(33,TEST,M(300,100)),"multi":OT+clk(37,*I(10,2))+["--key-after","39","lshift","6000"]+drag(39.6,I(130,2),I(200,60)),"hold":OT+drag(38,I(10,2),I(150,60),60000),
 "snap":OT+drag(38,I(10,2),I(150,60))+ch(43,"s"),"unsnap":OT+clk(38,*I(10,2))+ch(41,"u"),"clean":OT+drag(38,I(10,2),I(150,60))+rk(43,"."),"cleanroot":drag(33,TEST,M(300,100))+rk(38,".")},
"f":{"todraw":OT+drag(38,I(10,2),I(70,36)),"ontool":OT+drag(38,I(10,2),I(130,2)),"todisk":OT+drag(38,I(10,2),RAM),"drawdisk":OT+drag(38,I(70,36),RAM),"copy":OT+clk(38,*I(10,2))+ch(41,"c"),"copydraw":OT+clk(38,*I(70,36))+ch(41,"c"),"leave":OT+clk(38,*I(10,2))+ch(41,"l"),"putaway":OT+clk(38,*I(10,2))+ch(41,"l")+ch(45,"p")},
"g":{"exists":OT+drag(38,I(10,2),I(70,36)),"leavedrag":OT+drag(38,I(10,2),M(500,200)),"disks":drag(33,RAM,TEST),"snapwin":OT+drag(37,I(10,2),I(150,40))+snapw(42,46),"snapall":OT+drag(37,I(10,2),I(150,40))+snapw(42,64),"intodraw":OT+dbl(36,*I(70,36))+drag(41,I(10,2),M(400,150)),"fromdraw":OT+dbl(36,*I(70,36))+drag(41,M(200+4+10+14,100+11+2+8),I(130,40)),"holdmulti":OT+clk(37,*I(10,2))+["--key-after","39","lshift","20000"]+drag(39.6,I(130,2),I(200,60),60000)},
"h":{n:OT+dbl(36,*I(70,36))+(rk(40,".") if n[:5]=="clean" else [])+ch(42,"a")+ch(44,"s") for n in("auto","auto2","auto3","clean","clean2","clean3","clean4","clean5")},"k":{"cleandisk":clk(33,*TEST)+rk(36,".")+ch(39,"a")+ch(41,"s"),"ramorder":dbl(33,*RAM)+ch(38,"a")+ch(41,"s"),"snapmany":OT+dbl(35,*I(70,36))+drag(38,M(200+4+10+14,100+11+2+8),I(130,40))+snapw(42,64),"snapdraw":OT+dbl(35,*I(70,36))+drag(38,M(300,105),M(250,125))+drag(42,M(200+4+10+14-50,100+11+2+8+20),I(110,60))+snapw(46,46),"copytwice":OT+clk(37,*I(10,2))+ch(40,"c")+ch(43,"c")+ch(46,"c"),"backdropplace":[],"snaprootall":drag(33,TEST,M(300,100))+snapw(40,64),"dragsnap":OT+drag(38,I(10,2),M(500,200))+ch(43,"s")},
"i":{"diskcopy":drag(33,RAM,TEST),"diskinto":OT+drag(38,RAM,I(150,60)),"drawself":OT+dbl(36,*I(70,36))+drag(41,I(70,36),M(400,150)),"existcopy":OT+drag(38,I(10,2),RAM),"backdropfile":[],"leavesnap":OT+clk(38,*I(10,2))+ch(41,"l")+ch(44,"s"),
 "leaveback":OT+drag(37,I(10,2),M(500,200))+drag(42,M(500,200),I(150,60)),"snapdisk":drag(33,TEST,M(300,100))+ch(38,"s")},
"j":{"trash":OT+drag(38,I(10,2),I(190,36)),"copydisk":clk(33,*RAM)+ch(36,"c"),"leaveopen":OT+clk(37,*I(70,36))+ch(40,"l")+dbl(43,*TEST),"leavetwo":OT+clk(37,*I(10,2))+["--key-after","39","lshift","3000"]+clk(39.4,*I(70,36))+ch(43,"l"),
 "movetwo":OT+dbl(35,*I(70,36))+clk(38,*I(10,2))+["--key-after","40","lshift","6000"]+drag(40.6,I(130,2),M(400,150)),"off":OT+drag(38,I(10,2),M(60,60)),"onborder":OT+drag(38,I(10,2),M(200,54)),"slowdrag":OT+drag(38,I(10,2),(I(10,2)[0]+4,I(10,2)[1]))},
"v":{"projtool":SH((10,2),(130,2)),"toolproj":SH((130,2),(10,2)),"tooltool":SH((130,2),(10,36)),"drawtool":SH((70,36),(130,2)),"tooldraw":SH((130,2),(70,36)),"threetool":SH((10,2),(70,36),(130,2)),"menutp":SH((130,2),(10,2),n=1)+ch(46,"o"),"menupt":SH((10,2),(130,2),n=1)+ch(46,"o")},
"epat":{"open":OT,"moved":OT+drag(38,M(200,54),M(233,73)),"scroll":OT+drag(38,I(10,2),I(150,64))+clk(43,*M(441,134))+clk(45,*M(441,134)),"sel":OT+clk(37,*I(130,2)),"icon":OT+drag(38,I(10,2),I(150,40)),"root":drag(33,TEST,M(300,100)),"window":ch(33,"b"),"two":OT+dbl(37,*I(70,36))+drag(41,M(300,104),M(320,130))},
"w":{"wait":[],"wait0":[],"wait3":[],"wait20":[],"waitslow3":[]},
"q":{"seltool":OT+clk(37,*I(130,2)),"seldraw":OT+clk(37,*I(70,36)),"selproj":OT+clk(37,*I(10,2)),"seldisk":clk(33,*TEST),"about":rk(34,"?"),"quit":ch(34,"q"),"start":[],"menu":clk(33,*TEST)+["--mouse-to-after","36",*map(str,M(170,4)),"--click-after","37","right","60000"]},
"mem":{"three":MEM[:len(MEM)//2],"six":MEM},"m":{"loop":MEM,"arrow":dbl(32,*WB)+sum([["--mouse-to-after","37","470","247"]]+[["--click-after",str(38+q),"left","300"] for q in range(4)],[]),"zoom":dbl(32,*TEST)+["--mouse-to-after","37","459","125","--click-after","38","left","80"],"shift":clk(32,*RAM)+["--key-after","34","lshift","4000"]+clk(35,*WB)},"o":{"ram":dbl(32,*RAM),"wb":dbl(32,*WB),"info":clk(32,*WB)+ch(36,"i"),"ren":clk(32,*TEST)+ch(36,"r"),"exe":ch(36,"e"),"quit":ch(36,"q"),"test":dbl(32,*TEST),"sel":clk(32,*WB)+ch(36,"a")},"l":{"tool":OT+dbl(38,190,195),"toolarg":OT+clk(38,45,88)+["--key-after","41","lshift","3000"]+dbl(41.3,190,195),"name":OT+["--mouse-to-after","37","150","20","--mouse-to-after","37","150","20"],"close":OT+ch(38,"k"),"new":OT+ch(38,"n"),"del":OT+clk(38,190,195),"info":OT+clk(38,190,195)+ch(41,"i"),"dinfo":OT+clk(38,100,195)+ch(41,"i")}}
# what can go wrong: a file that may not be written over, a volume into its own drawer, a drawer eight deep, a file onto a disk that is too small (that needs out/tmp/small.adf in DF0:)
FL=(45,235)
SETS["u"]={"protected":OT+drag(38,I(10,2),RAM)+["--key-after","44","lami","500","--press-after","44.2","v"],"selfvol":OT+dbl(36,*I(70,36))+drag(41,TEST,M(400,150)),"deep":OT+clk(38,*I(70,36))+ch(41,"c"),"deepram":OT+drag(38,I(70,36),RAM),"full":OT+drag(38,I(10,2),FL)+["--key-after","48.5","lami","500","--press-after","48.7","b"],"fulldraw":OT+drag(38,I(70,36),FL)+["--key-after","48.5","lami","500","--press-after","48.7","b"],"replace":OT+drag(38,I(10,2),RAM)+["--key-after","44","lami","500","--press-after","44.2","v"],"cancel":OT+drag(38,I(10,2),RAM)+["--key-after","44","lami","500","--press-after","44.2","b"]}
# one round of the new things against three: what is free afterwards must be the same
def rounds(n,f,step): return OT+sum([f(36+k*step) for k in range(n)],[])
LP=lambda t:drag(t,I(10,2),I(150,60),2200)+drag(t+3,I(150,60),I(10,2),2200)
LQ=lambda t:clk(t,*I(130,2))+ch(t+1.6,"s")+ch(t+2.4,"l")+ch(t+3.4,"p")
LM=lambda t:drag(t,I(70,36),(TEST[0],TEST[1]),2200)
SETS["t"]={"drag1":rounds(1,LP,6),"drag2":rounds(2,LP,6),"leave1":rounds(1,LQ,4.4),"leave3":rounds(3,LQ,4.4),"copy1":OT+clk(36,*I(10,2))+ch(38,"c")+ch(48,"k"),"copy3":OT+clk(36,*I(10,2))+ch(38,"c")+ch(41,"c")+ch(44,"c")+ch(48,"k"),
 "move1":OT+dbl(35,*I(70,36))+drag(38,I(10,2),M(400,150),2200)+ch(48,"k"),"move3":OT+dbl(35,*I(70,36))+drag(38,I(10,2),M(400,150),2200)+drag(41.2,M(400,150),I(20,2),2200)+drag(44.4,I(20,2),M(400,150),2200)+ch(48,"k")}
# part 5: 1 Rename, 2 and 3 New Drawer, Delete, trash can, Format Disk, 4 and 5 Information
IM=lambda t,k: pull(t,191,46+18*k if k<8 else 200+18*(k-8))       # menu Icons, item k, without the bar
NAME=lambda t,x: rk(t,"x")+["--type-after",str(t+1),x,"--press-after",str(t+2.6),"return"]
YES=lambda t: ["--key-after",str(t),"lami","500","--press-after",str(t+0.2),"v"]
NO=lambda t: ["--key-after",str(t),"lami","500","--press-after",str(t+0.2),"b"]
CAN=clk(43,*M(360,65)); SEL=lambda x,y,t=37: OT+clk(t,*I(x,y)); TWO=lambda a,b: OT+clk(37,*I(*a))+["--key-after","39","lshift","3000"]+clk(39.4,*I(*b))
IK=lambda x,y,*r: SEL(x,y,36)+ch(38.4,"i")+sum(r,[]); IC=lambda t,x,y: clk(t,*M(x,y+11)); SAVE=IC(48,38,193)
SETS["1"]={"ren":SEL(10,2)+ch(40,"r")+NAME(42,"other"),"rendraw":OT+dbl(36,*I(70,36))+ch(40,"r")+NAME(42,"other"),"rencancel":SEL(10,2)+ch(40,"r")+CAN,"renexists":SEL(10,2)+ch(40,"r")+NAME(42,"tool"),"rendisk":clk(33,*RAM)+ch(36,"r")+NAME(38,"Ramses"),"rentwo":TWO((10,2),(130,2))+ch(43,"r")+["--type-after","45","z","--press-after","46","return","--type-after","48","y","--press-after","49","return"],"renempty":SEL(10,2)+ch(40,"r")+NAME(42,""),"renslash":SEL(10,2)+ch(40,"r")+NAME(42,"a/b")}
SETS["2"]={"new":OT+ch(37,"n")+["--press-after","41","return"],"newname":OT+ch(37,"n")+NAME(40,"Fresh"),"newcancel":OT+ch(37,"n")+CAN,"newtwo":OT+ch(37,"n")+["--press-after","41","return"]+ch(43,"n"),"delask":SEL(10,2)+IM(40,8),"delok":SEL(10,2)+IM(40,8)+YES(44),"deldraw":SEL(70,36)+IM(40,8)+YES(44),"delcancel":SEL(10,2)+IM(40,8)+NO(44)}
SETS["3"]={"delprot":SEL(10,2)+IM(40,8)+YES(44),"deltwo":TWO((10,2),(70,36))+IM(43,8)+YES(47),"trash":SEL(190,36)+IM(40,10),"format":clk(33,*TEST)+IM(36,9),"formattwo":clk(33,*TEST)+["--key-after","35","lshift","3000"]+clk(35.4,*RAM)+IM(39,9),"delopen":OT+dbl(36,*I(70,36))+IM(40,8)+YES(44),"delleft":SEL(10,2)+ch(40,"l")+IM(42,8)+YES(46),"newram":dbl(32,*RAM)+ch(37,"n")+["--press-after","41","return"]}
SETS["4"]={"tool":IK(130,2),"proj":IK(10,2),"draw":IK(70,36),"trash":IK(190,36),"disk":clk(33,*RAM)+ch(36,"i"),"two":TWO((10,2),(130,2))+ch(43,"i"),"nodef":IK(190,2),"left":SEL(10,2)+ch(40,"l")+ch(43,"i")}
TY=lambda t,x: ["--type-after",str(t),x]; RET=lambda t: ["--press-after",str(t),"return"]
SETS["5"]={"stack":IK(130,2,IC(41,150,59),rk(43,"x"),TY(44.2,"9000"),RET(46),SAVE),"comment":IK(130,2,IC(41,200,92),TY(43.5,"Hello there"),SAVE),"bits":IK(130,2,IC(41,440,21),IC(44,440,76),SAVE),"ttnew":IK(130,2,IC(41,30,175),TY(43.5,"ABC=1"),RET(46),SAVE),"ttedit":IK(130,2,IC(41,200,107),TY(43.5,"5"),RET(46),SAVE),"ttdel":IK(130,2,IC(41,200,107),IC(44,88,175),SAVE),"deftool":IK(10,2,IC(41,200,108),TY(43.5,"2"),RET(46),IC(48,38,209)),"cancel":IK(130,2,IC(41,440,21),IC(44,425,193))}
SETS["6"]={"ttsel":IK(130,2,IC(41,200,107)),"ttnewsel":IK(130,2,IC(41,200,107),IC(43,30,175)),"ttnewed":IK(130,2,IC(41,200,107),IC(43,30,175),TY(45,"N=2"),RET(47)),"ttgone":IK(130,2,IC(41,200,107),IC(44,88,175)),"ttblank":IK(130,2,IC(41,200,107),rk(43,"x"),RET(46),SAVE),"savedisk":clk(33,*RAM)+ch(36,"i")+clk(41,*M(38,105)),"nofile":IK(250,2),"close":IK(130,2,IC(41,440,21),IC(44,10,5))}
BIT=lambda t,k: IC(t,440,21+11*k)
SETS["7"]={"bits2":IK(130,2,BIT(41,1),BIT(42.5,2),BIT(44,3),BIT(45.5,4),SAVE),"bitsdraw":IK(70,36,BIT(41,1),BIT(42.5,5),IC(48,38,193)),"savetest":clk(33,*TEST)+ch(36,"i")+clk(41,*M(38,105)),"wbi":clk(42,*M(425,204)),"wbinone":[],"wbidisk":[],"nofilesave":IK(250,2,IC(41,150,59),rk(43,"x"),TY(44.2,"9000"),IC(48,38,177)),"commentdraw":IK(70,36,IC(41,200,92),TY(43.5,"Note"),IC(48,38,193))}
# part 6: y and z the lists. VW: menu Window, View By k (icon, name, date, size); SW: Show k (only icons, all files)
def msub(t,y,k): return ["--mouse-to-after",str(t),"140","24","--click-after",str(t+0.5),"right","2500","--mouse-to-after",str(t+1),"140",str(y),"--mouse-to-after",str(t+1.4),"300",str(y),"--mouse-to-after",str(t+1.8),"300",str(y+18*k)]
VW=lambda t,k: msub(t,190,k)
SETS["elist"]={"byname":OT+VW(37,1),"bysel":OT+VW(37,1)+clk(42,*M(150,85))}
SW=lambda t,k: msub(t,172,k)
LP2=lambda k,x=18: M(54+x,61+9*k+4)                          # line k of the list in Test:, on its name
LN=lambda t,k,x=18: clk(t,*LP2(k,x))
SETS["y"]={"name":OT+VW(36,1),"date":OT+VW(36,2),"size":OT+VW(36,3),"allicon":OT+SW(36,1),"allname":OT+SW(36,1)+VW(41,1),"alldate":OT+SW(36,1)+VW(41,2),"allsize":OT+SW(36,1)+VW(41,3),"back":OT+VW(36,1)+VW(41,0)}
SETS["z"]={"line":OT+VW(36,1)+LN(41,3),"lines":OT+VW(36,1)+LN(41,3)+["--key-after","43","lshift","3000"]+LN(43.4,5),"dblline":OT+VW(36,1)+dbl(41,*LP2(7)),"snapname":OT+VW(36,1)+snapw(41,46),"snapall":OT+SW(35,1)+VW(39,2)+snapw(43,46),
 "child":OT+SW(35,1)+VW(39,1)+dbl(43,*LP2(3)),"linelist":OT+VW(36,1)+LN(41,3)+ch(44,"i"),"up":OT+SW(35,1)+VW(39,1)+["--mouse-to-after","43",*map(str,M(441,125)),"--click-after","44","left","300"],"down":OT+SW(35,1)+VW(39,1)+["--mouse-to-after","43",*map(str,M(441,133)),"--click-after","44","left","300"]}
SETS["Z"]={"drag":OT+VW(36,1)+drag(41,LP2(0),M(500,200)),"dragin":OT+VW(36,1)+drag(41,LP2(4),LP2(1)),"lineall":OT+VW(36,1)+ch(41,"a"),"reopen":OT+VW(36,3)+snapw(41,46)+ch(44.5,"k")+dbl(46,*TEST),"allreopen":OT+SW(36,1)+snapw(41,46)+ch(44.5,"k")+dbl(46,*TEST),
 "update":OT+VW(36,1)+pull(41,140,100),"del":OT+VW(36,1)+LN(41,4)+IM(43.5,8)+YES(47),"cleanlist":OT+SW(35,1)+VW(39,1)+rk(43,".")}
# G: in German. Needs OKGERMAN: a drawer with Locale/Catalogs/deutsch/Sys/workbench.catalog, Locale/Languages/deutsch.language and Prefs/Env-Archive/Sys/locale.prefs; none of them are ours to pass on
SETS["G"]={"info":IK(130,2),"disk":clk(33,*RAM)+ch(36,"i"),"ask":SEL(10,2)+IM(40,8),"ren":SEL(10,2)+rk(40,"r")+ch(41,"r"),"menu1":OT+["--mouse-to-after","38","60","24","--click-after","39","right","60000"],"menu2":OT+["--mouse-to-after","38","180","24","--click-after","39","right","60000"],"open":OT,"menu3":SEL(10,2)+["--mouse-to-after","42","270","24","--click-after","43","right","60000"]}
def german(sys):
    import shutil; g=os.environ.get("OKGERMAN","C:/Amiga/AmiKit"); D=lambda *p: os.path.join(sys,*p)
    for p in ("Locale/Catalogs/deutsch/Sys","Locale/Languages","Prefs/Env-Archive/Sys"): os.makedirs(D(p),exist_ok=True)
    shutil.copy(g+"/Locale/Catalogs/deutsch/Sys/workbench.catalog",D("Locale/Catalogs/deutsch/Sys/workbench.catalog")); shutil.copy(g+"/Locale/Languages/deutsch.language",D("Locale/Languages/deutsch.language"))
    p=bytearray(open(g+"/Prefs/Env-Archive/Sys/locale.prefs","rb").read()); i=p.index(b"LCLE")+8+16+32; p[i:i+300]=b"deutsch".ljust(30,b"\0")+bytes(270); open(D("Prefs/Env-Archive/Sys/locale.prefs"),"wb").write(p)
# 0: Information once more: the zoom gadget, more tool types than fit, a file in a drawer, a write-protected disk
SETS["F"]={"open":OT+drag(34,I(10,2),I(120,40)),"byname":OT+VW(36,1),"line":OT+VW(36,1)+LN(41,3),"sel":OT+clk(36,*I(10,2))+clk(41,*M(60,200))}
SETS["0"]={"zoom":IK(130,2,clk(42,*M(430,16))),"zoomback":IK(130,2,clk(42,*M(430,16)),clk(45,*M(430,16))),"manytt":IK(130,2,IC(41,446,163),IC(43,446,163),IC(45,200,107)),"manynew":IK(130,2,IC(41,446,163),IC(43,200,107),rk(45,"x"),TY(46,"Z=9"),RET(46.8),SAVE),
 "indraw":OT+dbl(36,*I(70,36))+ch(40,"a")+ch(42,"i"),"fullro":clk(33,*FL)+ch(36,"i")}
# 8: links in a drawer that goes, and a drawer that is a link: what they point to (RAM:keep) must stay; a disk that gets full, and what was copied until then; 9: memory after one round and after three
RD=dbl(32,*RAM)+ch(37,"a")+IM(40,8)+YES(44)
FD=OT+drag(38,I(70,36),FL)
SETS["8"]={"links":RD,"linktop":RD,"linkfile":RD,"fullrem":FD+NO(48.5)+YES(53),"fullkeep":FD+NO(48.5)+NO(53)}
SETS["9"]={"info1":SEL(130,2,35)+ch(37,"i")+IC(39.5,420,193)+ch(50,"k"),"info3":SEL(130,2,35)+sum([ch(37+k*4,"i")+IC(39.5+k*4,420,193) for k in range(3)],[])+ch(50,"k"),
 "ren1":SEL(10,2,35)+ch(37,"r")+NAME(38,"other")+ch(50,"k"),"ren3":SEL(10,2,35)+sum([ch(37+k*4,"r")+NAME(38+k*4,"other%d"%k) for k in range(3)],[])+ch(50,"k"),"base":SEL(10,2,35)+ch(50,"k")}
if len(sys.argv)<3:
    here=os.path.dirname(os.path.abspath(__file__)); bad=0
    for t in ("o","ox","m","mx","mem","memx","p","px","q","qx","r","rx","s","sx","n","nx","v","vx","a","ax","b","bx","c","cx","d","dx","e","ex","f","fx","g","gx","h","hx","i","ix","j","jx","k","kx","w","wx"): subprocess.run([sys.executable,os.path.abspath(__file__),R,t],check=True)
    P=lambda t,n:os.path.join(b.OUT,"boot","wbs-"+t+n,"test","pic")
    for t,ns in (("o",("ram","wb","quit","test")),("m",("loop","arrow","zoom","shift")),*((t,tuple(SETS[t])) for t in "pqrsvabcdefghijk")):
        for n in ns: print(n,subprocess.run([sys.executable,os.path.join(here,"wbpic.py"),P(t,n),P(t+"x",n)],capture_output=True,text=True).stdout.strip())
    for t in ("mem","memx"):
        for n in ("three","six"): print(t,n,[l.strip() for l in open(os.path.join(b.OUT,"boot","wbs-"+t+n,"test","avail.txt")) if l[:4] in("chip","fast")])
    raise SystemExit
S=SETS[TAG.rstrip("x")]
OWN=TAG.endswith('x') and not os.environ.get('INROM')     # INROM=1: an x set with the library that is in the ROM
PAT=os.environ.get("PAT","")      # a backdrop from wbpat.py: root, draw, both, pic; set epat
if PAT:
    import wbpat
    PATS=wbpat.write(os.path.join(b.OUT,"wbpat"))+[os.path.join(b.OUT,"wbpat","pic.iff")]
else: PATS=[]
FONT=os.environ.get("FONT","")      # Font prefs, set F: icon,13,helvetica,front,back,mode;sys,13,courier,1,0,0 - "late:" or "late44:" in front: 24 or 44 seconds after the start
if FONT:
    import struct
    fp=b"FORM\0\0\0\0PREFPRHD\0\0\0\x06"+bytes(6)
    for q in FONT.split(":")[-1].split(";"):
        k,h,nm,f,bk,m=q.split(","); fp+=b"FONT"+struct.pack(">I",156)+bytes(12)+struct.pack(">HHBBBBIHBB",0,("icon","sys","screen").index(k),int(f),int(bk),int(m),0,0,int(h),0,1 if nm=="topaz" else 0x42)+(nm+".font").encode().ljust(128,b"\0")
    fp=fp[:4]+struct.pack(">I",len(fp)-8)+fp[8:]; ff=os.path.join(b.OUT,"tmp","fp"+os.environ.get("NAME",""),"font.prefs"); os.makedirs(os.path.dirname(ff),exist_ok=True); open(ff,"wb").write(fp); PATS.append(ff)
    fl=os.path.join(os.path.dirname(ff),"fontlate.s"); open(fl,"w",newline="\n").write("C:Wait %s\nC:Copy >NIL: Test:font.prefs ENV:sys/font.prefs\n"%(FONT.split(":")[0][4:] or 24)); PATS.append(fl)
def first(n):
    old=TAG[0] in "olm"
    t='FailAt 30\n'+('Test:wbspy LOAD Test:workbench.library >Test:load.txt\n' if OWN else '')
    if PAT: t+='C:Copy >NIL: Test:p-%s ENV:sys/wbpattern.prefs\nC:Run >NIL: <NIL: C:IPrefs\nC:Wait 2\n'%PAT
    if FONT: t+='C:Run >NIL: <NIL: C:IPrefs\nC:Run >NIL: <NIL: C:Execute Test:fontlate.s\n' if FONT[:4]=='late' else 'C:Copy >NIL: Test:font.prefs ENV:sys/font.prefs\nC:Run >NIL: <NIL: C:IPrefs\nC:Wait 2\n'
    if n not in ("quit","quitok","quitrun","again") or old: t+='Test:wbspy ON >Test:on.txt\n'
    if old: t+='C:Copy Test:wbarg Test:slowtool\nC:Copy SYS:Utilities/Clock.info Test:slowtool.info\nC:Copy SYS:Utilities/Clock.info Test:wbarg.info\nC:Delete Test:slowtool.info\nC:Copy SYS:Prefs.info Test:drawer.info\nC:MakeDir Test:drawer\n'
    else: t+=MANY+(WBST if n=="start" else "")+("C:MakeDir SYS:WBStartup\nC:Copy Test:wbarg SYS:WBStartup/slow%s\nC:Copy Test:%s.info SYS:WBStartup/slow%s.info\nC:Run >NIL: <NIL: C:Execute Test:never.s\n"%("" if n=="waitslow3" else "-never",{"wait0":"w0","wait3":"w3","waitslow3":"w3","wait20":"w20"}.get(n,"small"),"" if n=="waitslow3" else "-never") if n[:4] in("neve","wait") else "")
    if TAG[0]=='h': return t+'C:Copy SYS:Set Test:draw ALL\nC:Copy SYS:Set.info Test:draw.info\nC:Run >NIL: <NIL: C:Execute Test:wbs4.s\n'
    t+={"existcopy":"Echo older >RAM:proj\nC:Copy Test:two.info RAM:proj.info\n","backdropfile":'Echo >Test:.backdrop ":proj*N:draw/in*N:nothere*N:draw"\n',"backdropplace":'Echo >Test:.backdrop ":two*N:gone*N:small*N:proj*N:tool"\n',"ramorder":"".join("Echo x >RAM:%s\nC:Copy Test:nopos.info \"RAM:%s.info\"\n"%(q if " " not in q else '"'+q+'"',q) for q in ("Second","a","x","A much longer name","tiny","b2","Z","k","lone")).replace("Echo x >RAM:lone\n","").replace('RAM:"A much longer name"','"RAM:A much longer name"')+"C:Delete Test:nopos.info\n","format":"C:Copy Test:wbarg SYS:System/Format\n","formattwo":"C:Copy Test:wbarg SYS:System/Format\n","delprot":"C:Protect Test:proj d SUB\n","diskcopy":"C:Copy Test:wbarg SYS:System/DiskCopy\n","copydisk":"C:Copy Test:wbarg SYS:System/DiskCopy\n","trash":"C:MakeDir Test:Trashcan\nC:Copy Test:Trashcan2 Test:Trashcan.info\nC:Delete Test:Trashcan2\n"}.get(n,"")
    if TAG[0]=="u": t+={"protected":"Echo older >RAM:proj\nC:Copy Test:two.info RAM:proj.info\nC:Protect RAM:proj r\n","replace":"Echo older >RAM:proj\nC:Copy Test:two.info RAM:proj.info\n","cancel":"Echo older >RAM:proj\nC:Copy Test:two.info RAM:proj.info\n","full":"C:Copy Test:big Test:proj\n"}.get(n,"")+("C:MakeDir Test:draw/a Test:draw/a/b Test:draw/a/b/c Test:draw/a/b/c/d Test:draw/a/b/c/d/e Test:draw/a/b/c/d/e/f Test:draw/a/b/c/d/e/f/g\nEcho bottom >Test:draw/a/b/c/d/e/f/g/last\nC:Protect Test:draw/a/b/c/d/e/f/g/last +s\n" if n[:4]=="deep" else "")+("C:Copy Test:big Test:draw/big\n" if n=="fulldraw" else "")
    if TAG[0] in 'efghijktuyzZGF0123456789': t+='Echo hello >Test:draw/in\nC:Copy Test:proj.info Test:draw/in.info\nC:MakeDir Test:draw/sub\nEcho deep >Test:draw/sub/deep\n'+('Echo old >Test:draw/proj\nC:Copy Test:two.info Test:draw/proj.info\n' if n=='exists' else '')+'C:Copy Test:proj Test:noticon\n'
    if n[:4]=="link": t+="C:Copy Test:draw.info RAM:\nC:MakeDir RAM:keep\nEcho kept >RAM:keep/f\n"+{"links":"C:MakeDir RAM:draw RAM:draw/in\nEcho x >RAM:draw/in/file\nC:MakeLink RAM:draw/hard RAM:keep FORCE\nC:MakeLink RAM:draw/hfile RAM:keep/f\nC:MakeLink RAM:draw/soft RAM:keep SOFT\n","linktop":"C:MakeLink RAM:draw RAM:keep FORCE\n","linkfile":"C:MakeLink RAM:draw RAM:keep/f\n"}[n]+"C:List RAM: ALL >Test:before.txt\n"
    if n[:4]=="many" and TAG[0]=="0": t+="C:Copy Test:long.info Test:tool.info\nC:Delete Test:long.info\n"
    if TAG[0]=="8" and n[:4]=="full": t+="C:Copy Test:big Test:draw/big\n"
    if TAG[0] in '34' and n=="trash": t+='Echo x >Test:Trashcan/old\nC:Copy Test:proj.info Test:Trashcan/old.info\nC:MakeDir Test:Trashcan/deep\nEcho y >Test:Trashcan/deep/er\n'
    if n[:3]=='wbi': t+='C:Run >NIL: <NIL: C:Execute Test:wbi.s\n'; open(os.path.join(b.OUT,'tmp','wbi.s' if n=='wbi' else n),'w',newline='\n').write('C:Wait 28\nTest:wbinfo >Test:wbi.txt %s\n'%{'wbi':'Test: tool','wbinone':'Test: noticon','wbidisk':'Test: Disk'}[n]); t=t.replace('Test:wbi.s','Test:'+('wbi.s' if n=='wbi' else n))
    if TAG[0] in 'abcd': t+='C:Run >NIL: <NIL: Test:wbapp %s\n'%APP[n]
    return t+('C:Run >NIL: <NIL: C:Execute Test:again.s\n' if n=='again' else '')+('C:Run >NIL: <NIL: C:Execute Test:wbs4.s\n' if TAG[0] in 'efghijktuyzZGF0123456789' else 'C:Run >NIL: <NIL: C:Execute Test:wbs.s\n')
s4=os.path.join(b.OUT,'wbs4.s'); open(s4,'w',newline='\n').write(open(s).read().replace('Echo end','C:MakeDir Test:ram\nC:Copy RAM: Test:ram ALL CLONE\nC:List RAM: ALL >Test:ram.txt\nC:List Test: ALL >Test:list.txt\nEcho end'))
nv=os.path.join(b.OUT,"never.s"); open(nv,"w",newline="\n").write("FailAt 30\n"+"".join("C:Wait 1\nC:Date >Test:ndate%02d.txt\nTest:wbspy LOOK >Test:nlook%02d.txt\n"%(k,k) for k in range(1,41)))
ag=os.path.join(b.OUT,"again.s"); open(ag,"w",newline="\n").write("FailAt 30\nC:Wait 40\nC:LoadWB\n")
def place(n):
    """set h: a drawer of icons to put in order, most without a place"""
    names=["a","Second","x","A much longer name","tiny","Under_score.txt","b2","Fonts","Z","middle name","k","last"]
    if n[-1]=="3": names+=["n%d"%k for k in range(12)]
    if n[-1] in "45": names=["p%02d"%k for k in range(63)]
    def f(sys):
        d=os.path.join(sys,"Set"); os.makedirs(d); N=-0x80000000
        for k,m in enumerate(names):
            put=n[-1]=="2" and k%2 or n[-1]=="3" and k%5==0
            x,y=((k*47)%260,(k*29)%90) if put else (N,N); w,h=(28,12) if n in("auto","clean") else (20+k*5%50,(8+k*3%20)&~1)
            if n[-1] in "45": x,y=5*k-20*(n[-1]=="5"),700-10*k; w,h=(28,12) if n[-1]=="4" else (60 if k%2 else 20,12)
            open(os.path.join(d,m),"w").write("x"); os.replace(icon("tmp-"+n+str(k),4,x,y,w=w,h=h),os.path.join(d,m+".info"))
        import struct; i=bytearray(open(icon("Set-"+n,2,70,36),"rb").read()); i[78:86]=struct.pack(">hhhh",*((200,100,300,90) if n[-1] not in "345" else (150,60,400,170))); open(os.path.join(sys,"Set.info"),"wb").write(i)
    return f
def floppy(n):
    if n[:4]!="full": return ()
    import shutil; a=os.path.abspath(os.path.join(b.OUT,"boot","small-%s%s.adf"%(TAG,n))); shutil.copy(os.path.join(b.OUT,"tmp","small.adf"),a)
    return [("[memory]",'[floppy]\ndrives = 2\n\n[floppy.df1]\npath = "%s"\nwrite_protected = %s\n\n[memory]'%(a.replace("\\","/"),"true" if n=="fullro" else "false"))]
def go(n): return n,b.boot(R,"wbs-"+TAG+os.environ.get("NAME","")+n,first(n),[os.path.join(b.OUT,"wbspy"),os.path.join(b.OUT,"wbarg"),os.path.join(b.OUT,"wbapp"),s]+([] if TAG[0] in "olm" else ICONS+([trash()] if n=="trash" else [])+([big()] if n[:4]=="full" else [])+([icon("nopos",4,-0x80000000,-0x80000000)] if n=="ramorder" else [])+([icon("long",3,130,2,None,["LINE%d=%d"%(k,k*k) for k in range(14)],20000)] if n[:4]=="many" and TAG[0]=="0" else [])+(START if n=="start" or n[:4]=="wait" else [])+([os.path.join(b.OUT,"tmp","wbi.s" if n=="wbi" else n),os.path.join(b.OUT,"wbinfo")] if n[:3]=="wbi" else [])+[nv,ag,s4]+PATS)+([os.path.join(b.OUT,"workbench.library")] if OWN else []),90 if n[:4] in("neve","wait") else 72,args=tuple(S[n]),machine=floppy(n),prepare=place(n) if TAG[0]=='h' else german if TAG[0]=='G' else None)
with cf.ThreadPoolExecutor(8) as ex: r=list(ex.map(go,S))
from PIL import Image
im=[Image.open(os.path.join(b.OUT,"boot","wbs-"+TAG+os.environ.get("NAME","")+n+".png")).convert("RGB") for n in S]; w,h=im[0].size; o=Image.new("RGB",(w*2,h*4))
for i,x in enumerate(im): o.paste(x,(i%2*w,i//2*h))
o.save(os.path.join(b.OUT,"tmp","wbs-"+TAG+os.environ.get("NAME","")+".png"))
