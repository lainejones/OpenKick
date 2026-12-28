#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# under WSL, in the OpenKick drawer: out/bd.adf, a floppy whose boot block looks whether rt_Init of dos.library comes back, and whose script runs tests/doslib.c. For tests/dosboot.py
export PATH=/opt/amiga/bin:$PATH
m68k-amigaos-gcc -O2 -noixemul -w -Wno-pointer-sign -o out/doslib tests/doslib.c || exit
m68k-amigaos-gcc -nostdlib -s -o out/bootdos tests/bootdos.S || exit
python3 - <<'P'
import struct
d=open('out/bootdos','rb').read(); i=d.find(b'DOS\1'); b=bytearray(d[i:i+1024]); n=struct.unpack('>I',d[i-4:i])[0]*4; b=bytearray(d[i:i+n]+bytes(1024-n)); b[4:8]=bytes(4)
s=0
for k in range(0,1024,4):
    s+=struct.unpack('>I',b[k:k+4])[0]
    if s>0xffffffff: s=(s&0xffffffff)+1
b[4:8]=struct.pack('>I',~s&0xffffffff); open('out/bootdos.raw','wb').write(b)
P
cd out; rm -f bd.adf; X=~/amitools-venv/bin/xdftool; printf 'Test:doslib >Test:out.txt\n' > bd.ss
$X bd.adf create + format BD ffs + makedir S + write bd.ss S/Startup-Sequence; $X bd.adf boot write bootdos.raw 2>&1
python3 - <<'P'
b=open('bootdos.raw','rb').read(); d=bytearray(open('bd.adf','rb').read()); d[:1024]=b; open('bd.adf','wb').write(d)
P
