#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# images.sh [DIR] - from the sources to the ROM images, no 3.1 ROM needed: make, the IDE driver from ../IDESCSI (or IDESCSI in the environment), the recipes in rommaker/recipes. DIR: out/images
set -eo pipefail; cd "$(dirname "$0")/.."
d=$(realpath -m "${1:-out/images}"); ide=$(realpath "${IDESCSI:-../IDESCSI}") || exit 1; j=-j$(nproc)
[ -f "$ide/Makefile" ] || { echo "IDESCSI is not in $ide: git clone it there, or set IDESCSI"; exit 1; }
command -v m68k-amigaos-gcc >/dev/null || { echo "m68k-amigaos-gcc (amiga-gcc) is not in the PATH"; exit 1; }
make $j all >/dev/null
b() { make $j -C "$ide" "$@" >/dev/null; }
pack() { python3 tools/packmod.py "$ide/$1/scsi.device" "$2" "$ide/$1/loader.hunk"; }
b SMALL=1 GIVEBACK=1; pack out/small/giveback out/scsi-4813.mod
b BOARD=GAYLE SMALL=1 GIVEBACK=1; pack out/gayle/small/giveback out/scsi-4813g.mod
b BOARD=GAYLE SMALL=1 GIVEBACK=1 CPU=68000; pack out/gayle/small/giveback/68000 out/scsi-4813g0.mod
mkdir -p "$d/parts"; cd rommaker
for m in a500 a2000 a1200 a4000 cd32; do IDESCSI="$ide" python3 rommaker.py make recipes/$m.json "$d/parts" | grep -v "^note"; cp "$d/parts/$m.rom" "$d/OpenKick-$m.rom"; done
ls -l "$d"/*.rom
