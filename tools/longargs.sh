#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# longargs.sh DIR: the compiler's call macros for the system libraries once more, in DIR/inline, with every number as a long word.
# As they come they put a WORD or UBYTE into its register and leave the upper half as it was. The ROM does not care, but
# patches (Picasso96) read all 32 bits, and 3.1's own modules always pass clean long words. DIR goes first in the include path.
set -e
src=$(dirname "$(command -v m68k-amigaos-gcc)")/../m68k-amigaos/ndk-include/inline
mkdir -p "$1/inline"
for f in graphics layers intuition gadtools exec dos keymap utility expansion; do
    sed -E 's/\b(WORD|BYTE|BOOL|short), (___[A-Za-z0-9_]+, d[0-7])/LONG, \2/g; s/\b(UWORD|UBYTE), (___[A-Za-z0-9_]+, d[0-7])/ULONG, \2/g' "$src/$f.h" > "$1/inline/$f.h"
done
touch "$1/done"
