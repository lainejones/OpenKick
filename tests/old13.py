#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""old13.py DISK.adf OURS.rom [CASE...] - the disk commands of Workbench 1.3 (BCPL) on a floppy, with 3.1 (roms/A2000.40.63.rom) and ours: texts and the disk afterwards.
DISK: a copy of a Workbench 1.3 disk, which is not here. Cases: inst fmt fmt2 copy doc; about a minute each. LIM: seconds."""
import sys,os,shutil,hashlib,difflib,re; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); import boottest as b, concurrent.futures as cf
C={'inst':'''DF1:c/Install DF0:
Echo "rc $RC $Result2"
DF1:c/Install DF0: CHECK
Echo "rc $RC $Result2"
DF1:c/Install DF0: NOBOOT
Echo "rc $RC $Result2"
DF1:c/Install DF0: CHECK
Echo "rc $RC $Result2"
DF1:c/Install DF0:
DF1:c/Lock DF0: ON
Echo "rc $RC $Result2"
DF1:c/Install DF0:
Echo "rc $RC $Result2"
DF1:c/Lock DF0: OFF
DF1:c/Install DF7:
Echo "rc $RC $Result2"
''','fmt2':'''DF1:System/Format <Test:nl DRIVE DF0: NAME "Old One" NOICONS
C:Info DF0:
C:Wait 1
C:Info DF0:
C:Wait 9
C:Info DF0:
''','fmt':'''DF1:System/Format <Test:nl DRIVE DF0: NAME "Old One" NOICONS
Echo "rc $RC $Result2"
DF1:c/Info
DF1:c/Install DF0:
Echo "rc $RC $Result2"
DF1:c/Install DF0: CHECK
Echo "rc $RC $Result2"
DF1:c/Relabel DF0: Newer
Echo "rc $RC $Result2"
DF1:c/Copy DF1:s DF0:s ALL
Echo "rc $RC $Result2"
DF1:c/List DF0: NODATES
DF1:c/Dir DF0: ALL
DF1:c/Delete DF0:s/SPAT DF0:s/DPAT
DF1:c/Install DF0: NOBOOT
Echo "rc $RC $Result2"
DF1:c/Lock DF0: ON
Echo x >DF0:x
DF1:c/Lock DF0: OFF
''','copy':'''DF1:System/DiskCopy <Test:nl DF1: TO DF0:
Echo "rc $RC $Result2"
DF1:c/Info
DF1:c/Dir DF0:
''','doc':'''DF1:c/DiskDoctor <Test:nl DF0:
Echo "rc $RC $Result2"
DF1:c/Dir DF0: ALL
DF1:c/Info
'''}
def one(j):
    rom,k=j; n='dk-%s-%s'%(os.path.basename(rom)[:9],k); P=[]
    for i,src in enumerate(('out/fs/DOS0.adf' if k in('doc','inst') else None,sys.argv[1])):
        p=os.path.abspath('out/tmp/%s-%d.adf'%(n,i)).replace('\\','/'); P.append(p)
        if src: shutil.copy(src,p)
        else: open(p,'wb').write(bytes(901120))
    m='[floppy]\ndrives = 2\n\n'+''.join('[floppy.df%d]\npath = "%s"\nwrite_protected = false\n\n'%(i,p) for i,p in enumerate(P))
    how=dict(cpu='68000',fpu=False,machine=[('profile = "A4000"','profile = "A500Plus"'),('motherboard = "8M"\n',''),('[memory]',m+'[memory]')])
    D='out/tmp/dkf/'+n; os.makedirs(D,exist_ok=True); open(D+'/cmds','w',newline='\n').write('\n'.join((l.split(' ',1)[0]+' >>Test:o.txt '+(l.split(' ',1)+[''])[1]) if l and not l.startswith('Echo x') else l for l in C[k].split('\n'))); open(D+'/nl','w',newline='\n').write('\n'*9)
    s=560
    t=b.boot(rom,n,'Stack 20000\nFailAt 100\nExecute >Test:o.txt Test:cmds\nEcho fin >Test:fin\n',[D+'/cmds',D+'/nl'],s,done=('fin','fin'),limit=int(os.environ.get("LIM","105")),args=['--screenshot-after','60','out/tmp/'+n+'-60.png','--screenshot-after','200','out/tmp/'+n+'-200.png']+(sum([['--key-after',str(q),'return','100'] for q in (45,60,300)],[]) if k=='copy' else []),**how)
    r=open(t+'/o.txt',encoding='latin1').read(); r=re.sub(r'\x9b[0-9;]*[ -/]*[@-~]','<c>',r).replace('\r','\r\n')
    return k,r+'\nended %s'%os.path.exists(t+'/fin'),P[0]
if __name__=='__main__':
    K=sys.argv[3:] or list(C); J=[(r,k) for k in K for r in ('roms/A2000.40.63.rom',sys.argv[2])]
    with cf.ThreadPoolExecutor(6) as ex: R=list(ex.map(one,J))
    for i in range(0,len(R),2):
        a,o=R[i],R[i+1]; print('=====',a[0]); print(a[1][-1500:] if len(a[1])<1500 else a[1][:700]+'\n...\n'+a[1][-700:])
        print('--- diff'); print('\n'.join(difflib.unified_diff(a[1].split('\n'),o[1].split('\n'),'3.1','ours',lineterm='',n=0)) or 'the same')
        x,y=open(a[2],'rb').read(),open(o[2],'rb').read(); print('blocks different on the disk:',[q for q in range(1760) if x[q*512:q*512+512]!=y[q*512:q*512+512]][:20], 'all zero' if not any(x) else '')
