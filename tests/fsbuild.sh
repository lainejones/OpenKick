#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# under WSL, in the OpenKick drawer: out/fscmp for tests/fstest.py
export PATH=/opt/amiga/bin:$PATH
m68k-amigaos-gcc -O2 -noixemul -Wall -Wno-pointer-sign -Wno-misleading-indentation -Wno-parentheses -Wno-format -fno-auto-inc-dec -o out/fscmp tests/fscmp.c
m68k-amigaos-gcc -O2 -noixemul -Wall -Wno-pointer-sign -Wno-format -fno-auto-inc-dec -o out/notereal tests/notereal.c
