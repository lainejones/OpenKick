#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# in WSL: the boot blocks and modules that tests/straptest.py starts from, into out/strap
set -e
cd "$(dirname "$0")/.."
export PATH=/opt/amiga/bin:$PATH
mkdir -p out/strap
make out/chiprev
block() {
	m68k-amigaos-gcc -m68000 $2 -c -x assembler-with-cpp tests/bootsay.S -o "out/strap/$1.o"
	m68k-amigaos-objcopy -O binary "out/strap/$1.o" "out/strap/$1.bin"
}
block s0 -DANSWER=0
block s1 -DANSWER=1
block s2 "-DANSWER=0 -DDUMP"
for x in bootpoint bootnode; do
	m68k-amigaos-gcc -m68000 -nostdlib -x assembler-with-cpp "tests/$x.S" -o "out/strap/$x.mod"
done
