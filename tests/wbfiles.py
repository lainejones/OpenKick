# SPDX-License-Identifier: MPL-2.0
# what a scene left on the disks: files with sizes, and what an icon file says about its place
import os,struct,sys
def tree(p):
    r={}
    for d,ds,fs in os.walk(p):
        for f in ds: r[os.path.relpath(os.path.join(d,f),p).replace("\\","/")+"/"]="drawer"
        for f in fs:
            q=os.path.join(d,f); k=os.path.relpath(q,p).replace("\\","/"); b=open(q,"rb").read()
            if k in("pic","look.txt","log.txt","ram.txt","list.txt","avail.txt","on.txt","load.txt","workbench.library","autorun") or f.startswith("arg-"): continue
            v="%d bytes"%len(b)
            if b[:2]==b"\xe3\x10":
                v+=" type %d at %d,%d"%((b[48],)+struct.unpack(">ii",b[58:66])); v=v.replace("-2147483648,-2147483648","none")
                if b[66:70]!=bytes(4): v+=" window %d,%d %dx%d origin %d,%d"%(struct.unpack(">4h",b[78:86])+struct.unpack(">ii",b[126:134])); v+=" flags %s"%b[-6:].hex() if b[47]==1 else ""
            elif f.startswith("."): v+=" "+repr(b)
            r[k]=v
    return r
if __name__=="__main__":
    base=tree("out/boot/wbs-ehold/test")
    for n in sys.argv[1:]:
        t=tree("out/boot/wbs-%s/test"%n); print("==",n); [print("  +",k,v) for k,v in sorted(t.items()) if base.get(k)!=v and not k.startswith(("ram/ENV","ram/Clip","ram/T/"))]; [print("  -",k) for k in base if k not in t]
        for l in open("out/boot/wbs-%s/test/log.txt"%n,encoding="latin-1"):
            pass
