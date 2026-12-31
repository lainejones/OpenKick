#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# the compiler for modules. A call too far for 16 bits (-msmall-code, more than 32 KB) gets a stub from amiga-gcc's linker, and for a static function the stub
# goes to the start of the object file instead: only "INFO: using long jump" tells. Here that is an error. tests/radfill.py shows what it did
out=$(m68k-amigaos-gcc "$@" 2>&1); r=$?
[ "$out" ] && printf '%s\n' "$out" >&2
case $out in *"using long jump"*) echo "cc.sh: a call too far for -msmall-code" >&2; exit 1;; esac
exit $r
