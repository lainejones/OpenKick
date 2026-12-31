#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""radfill.py NAME=ROM ... - tests/hdfill.c on a 50 MB drive in fast memory with the ROM's file system, 68030 and 68040: many files, large ones, deleted, renamed, overwritten, all read again (100 s)"""
import sys,os,concurrent.futures as cf; os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..')); sys.path.insert(0,'tests'); import boottest as b
open('out/RADX','w',newline='\n').write('Device = ramdrive.device\nUnit = 5\nFlags = 0\nSurfaces = 2\nBlocksPerTrack = 32\nReserved = 2\nInterleave = 0\nLowCyl = 0\nHighCyl = 1599\nBuffers = 300\nBufMemType = 1\nDosType = %s\nStackSize = 4000\nPriority = 5\nGlobVec = -1\nMount = 1\nFileSystem = \n'%os.environ.get('DT','0x444F5303'))
s=open('out/RADX').read().replace('FileSystem = \n',''); open('out/RADX','w',newline='\n').write(s)
def g(x):
    n,rom,cpu=x
    a='FailAt 30\nStack 20000\nMount Test:RADX\nC:Info RADX:\nSYS:System/Format <NIL: >Test:f DRIVE RADX: NAME Rx FFS QUICK NOICONS\nTest:hdfill >Test:o RADX: 8\nTest:hdfill >>Test:o RADX: VERIFY 8\nTest:hdfill >>Test:o RADX: CLEAN\nEcho >Test:e end\n'
    d=b.boot(rom,'rf-%s-%s'%(n,cpu),a,['out/RADX','out/hdfill'],seconds=400,done=('e','end'),cpu=cpu,limit=100,machine=(('motherboard = "8M"','motherboard = "8M"\nz3 = "128M"'),))
    o=open(d+'/o',encoding='latin1').read() if os.path.exists(d+'/o') else '-'
    return n,cpu,os.path.exists(d+'/e'),o[-420:]
J=[(*x.split('='),c) for x in sys.argv[1:] for c in ('68030','68040')]
with cf.ThreadPoolExecutor(6) as e:
    for r in e.map(g,J): print(*r,sep='\n'); print()
