#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""iconwb.py ROM ... - tests/iconwb.c in Copperline, on each ROM: what its icon.library tells the Workbench, before and after LoadWB"""
import os,sys,concurrent.futures as cf
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import boottest as b
F="FailAt 30\nTest:iconwb >Test:before.txt\nC:LoadWB\nC:Wait 6\nTest:iconwb >Test:after.txt\nEcho end >Test:end.txt\n"
def go(r): n="iconwb-"+os.path.basename(r)[:-4]; b.boot(r,n,F,[os.path.join(b.OUT,"iconwb")],done=("end.txt","end")); return n
with cf.ThreadPoolExecutor(4) as ex:
    for n in ex.map(go,sys.argv[1:]):
        for f in ("before","after"): print("==",n,f); print(open(os.path.join(b.OUT,"boot",n,"test",f+".txt"),encoding="latin-1").read())
