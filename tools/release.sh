#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# release.sh DIR [MACHINE...]: the images of a release, on the PC, after `make`. Machines: a4000, a1200, a2000 (68020 or better, A500 and A600 too), a500 (any processor, 68000 too), cd32 (beside its extended ROM)
# rommaker/ makes the same images from its recipes
set -o pipefail; cd "$(dirname "$0")/.." || exit 1
d=$1; shift; [ "$d" ] || { sed -n 3,4p "$0"; exit 1; }
[ $# = 0 ] && set -- a4000 a1200 a2000 a500 cd32
mkdir -p "$d"
s() { a+=(--swap "$1=$2"); }
# what is the same in every machine
common() {
	a=(); s exec out/exec.mod
	s keymap.library out/keymap.mod; s ram-handler out/ram.mod; s audio.device out/audio.raw; s timer.device out/timer.raw; s input_40.1 out/input.raw
	s console.device out/console.raw; s con-handler out/conhand.mod; s shell out/shell.mod; s misc.resource out/misc.mod; s potgo.resource out/potgo.mod; s filesystem.resource out/filesysres.mod
	s cia.resource out/cia.mod; s disk.resource out/disk.mod; s battclock.resource out/battclock.mod; s battmem.resource out/battmem.mod; s gadtools.library out/gadtools.library; s mathffp.library out/mathffp.mod
	s ramlib out/ramlib.mod; s ramdrive out/ramdrive.mod; s dos.library out/dos.mod; s filesystem_40.1 out/ffs.mod; s workbench.library out/workbench.library; s wbtask out/wbtask.mod
	s layers.library out/layers.raw; s intuition.library out/intuition.raw; s graphics.lib out/graphics.raw; s romboot_40.1 out/strap.mod
	a+=(--drop bootmenu --add openkick.boot=out/boot.mod --add openkick.noclick=out/noclick.mod --add okicon.library=out/okicon.library)
}
for m in "$@"; do
	common
	if [ $m = a500 ]; then s mathieeesingbas.lib out/singbas.000; else s mathieeesingbas.lib out/singbas.mod; fi
	case $m in
	a4000) l=A4000.40.68; s bonus out/burst.mod; s utility.library out/utility.020; s trackdisk.device out/trackdisk.mod; s icon.library out/icon.raw; s scsi.device out/scsi-4813.mod; s 'expansion_40.2(A4000)' out/expansion-z3.mod
		a+=(--add openkick.diskretry=out/diskretry.mod --down misc.resource --up audio.device --up ram-handler --up con-handler);;
	a1200) l=A1200.40.68; s card.resource out/card.mod; s carddisk.device out/carddisk.mod; s utility.library out/utility.020; s trackdisk.device out/trackdisk.mod; s icon.library out/icon.raw; s scsi.device out/scsi-4813g.mod; s 'expansion_40.2(A1200)' out/expansion-12.mod; a+=(--pack --up con-handler --up ram-handler --up layers.library --up misc.resource --up cia.resource --up wbtask --up ramlib);;
	a2000 | a500) l=A2000.40.63; u=020; [ $m = a500 ] && u=000; s utility.library out/utility.$u; s trackdisk.device out/trackdisk.mod; s icon.library out/icon.raw; if [ $m = a500 ]; then s scsi.device out/scsi-4813g0.mod; else s scsi.device out/scsi-4813g.mod; fi	# the usual one needs a 68020
		s 'expansion_40.2(A500-600-2000)' out/expansion.mod; s card.resource out/card.mod; s carddisk.device out/carddisk.mod; a+=(--pack --up audio.device --up battclock.resource --up wbtask --up filesystem.resource --up con-handler --up potgo.resource --down ram-handler); [ $m = a500 ] && a+=(--up misc.resource);;
	cd32) l=CD32.40.60; s scsi.device out/scsi-4813g.mod; s utility.library out/utility.020; s trackdisk.device out/trackdisk.mod; s icon.library out/icon.raw; s 'expansion_40.2(CD32)' out/expansion-12.mod; a+=(--pack --drop card.resource --drop carddisk.device);;
	*) echo "no machine $m"; exit 1;;
	esac
	for x in $KEEP; do for i in "${!a[@]}"; do [[ ${a[i]} == "$x"* ]] && unset "a[i-1]" "a[i]"; done; done	# KEEP="layers.library ...": 3.1's module instead of ours, to find a fault
	python tools/okrom.py build modules/$l/layout.txt "$d/OpenKick-$m.rom" "${a[@]}" | tail -1 || exit 1
	python tools/okrom.py check "$d/OpenKick-$m.rom" | tail -1
done
