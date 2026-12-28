#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# makes out/busrig.so from tests/busrig.c and amitools' copy of Musashi (WSL)
A=${AMITOOLS:-$HOME/amitools-src}; M=$A/machine/musashi; cd "$(dirname "$0")/.."
T=$(mktemp -d); cp $A/machine/my_conf.h $T/; cp tests/busrig.c $T/
for f in $T/busrig.c $M/m68kcpu.c $M/softfloat/softfloat.c $A/gen/m68kops.c; do
    gcc -O2 -fPIC -w -DMUSASHI_CNF='"my_conf.h"' -I$T -I$M -I$A/gen -I$M/softfloat -c $f -o $T/$(basename $f .c).o &
done; wait
gcc -shared -o out/busrig.so $T/*.o -lm && ls -la out/busrig.so; rm -r $T
