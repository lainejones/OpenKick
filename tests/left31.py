#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""left31.py DIR - do the images in DIR (tools/release.sh) still hold runs of 24 or more bytes from a module of 3.1? Expected: key tables, command templates, colour and number tables, exec's list calls"""
import sys
for m,l in (("a4000","A4000.40.68"),("a1200","A1200.40.68"),("a2000","A2000.40.63"),("a500","A2000.40.63"),("cd32","CD32.40.60")):
    import glob,os
    src=[f for f in glob.glob("modules/%s/*"%l) if not f.endswith("layout.txt")]
    img=open(sys.argv[1]+"/OpenKick-%s.rom"%m,"rb").read(); N=24
    idx={}
    for f in src:
        d=open(f,"rb").read()
        for i in range(0,len(d)-N): 
            w=d[i:i+N]
            if len(set(w))>6: idx.setdefault(w,(os.path.basename(f),i))
    i=0; hits=[]
    while i<len(img)-N:
        h=idx.get(img[i:i+N])
        if h:
            j=i+N
            d=open("modules/%s/%s"%(l,h[0]),"rb").read(); k=h[1]+N
            while j<len(img) and k<len(d) and img[j]==d[k]: j+=1;k+=1
            hits.append((j-i,hex(i),h[0],img[i:j][:48])); i=j
        else: i+=1
    hits.sort(key=lambda x:-x[0]); print(m,len(hits),"runs, bytes",sum(h[0] for h in hits)); [print("  ",h) for h in hits[:14]]
