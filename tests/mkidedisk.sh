#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# mkidedisk.sh OUT.hdf - run under WSL. An IDE disk with an RDB: OKB0 (IdeBoot, 3.1 Workbench,
# bootable) and OKS0 (IdeScratch). The 3.1 ROM's own file system runs both.
# mkidedisk.sh OUT.hdf PFS3AIO - OKS0 is an unformatted PFS3 partition, its file system in the RDB.
# BIG=1: 7.5 GB as the A2000's CF card, OKS0 from 5.3 GB on (the file is sparse). SYSDIR=drawer: what goes on OKB0.
set -e -o pipefail; OUT=$(realpath "$1")
B=~/amitools-venv/bin; T=$(mktemp -d); trap 'rm -rf $T' EXIT
D=$T/d.hdf; TYPE=DOS3; [ -z "$2" ] || { TYPE=PFS3; cp "$2" $T/fs; }
CYLS=96; START=66; END=95; [ -z "$BIG" ] || { CYLS=15636; START=11000; END=15600; }
$B/rdbtool $D create chs=$CYLS,16,63 + init rdb_cyls=2 + add name=OKB0 dostype=DOS3 start=2 end=65 bootable=True pri=0 \
    + add name=OKS0 dostype=$TYPE start=$START end=$END >/dev/null
cp -r "${SYSDIR:-/mnt/c/Tools/Copperline/ok31}" $T/sys
[ -z "$2" ] || $B/rdbtool $D fsadd $T/fs dostype=PFS3 version=19.2 >/dev/null
for p in 0 $([ -z "$2" ] && echo 1); do $B/xdftool $D open part=$p + format $([ $p = 0 ] && echo IdeBoot || echo IdeScratch) DOS3 >/dev/null; done
cd $T/sys
a=(); for f in *; do a+=(+ write "$f"); done
$B/xdftool $D open part=0 "${a[@]}" >/dev/null
$B/rdbtool $D info; $B/xdftool $D open part=0 + root show >/dev/null
rm -f "$OUT"
if [ -n "$BIG" ]; then
    W=$(wslpath -w "$(dirname "$OUT")")\\$(basename "$OUT"); : > "$OUT"
    /mnt/c/Windows/System32/fsutil.exe sparse setflag "$W" >/dev/null
    python3 - "$D" "$OUT" <<'P'
import os, sys
a, b = open(sys.argv[1], "rb"), open(sys.argv[2], "r+b")
n, pos = os.path.getsize(sys.argv[1]), 0
b.truncate(n)
while pos < n:
    try:
        pos = os.lseek(a.fileno(), pos, os.SEEK_DATA)
    except OSError:
        break
    end = os.lseek(a.fileno(), pos, os.SEEK_HOLE)
    a.seek(pos); b.seek(pos); b.write(a.read(end - pos)); pos = end
P
else
    cp $D "$OUT"
fi
