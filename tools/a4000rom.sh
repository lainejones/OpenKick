#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# a4000rom.sh OUT.rom [more arguments of okrom.py build]: the test ROM of the A4000 with every module of ours. SCSI= FS= TIMER= GADTOOLS=: other files for the disk driver, the file system, timer.device and gadtools.library
# Runs on the PC, after `make`. Packed: what is only needed once in a while
set -e; o=$1; shift; p="python tools/packrom.py out/packed.stub"; m=modules/A4000.40.68
$p out/okicon.library out/okiconpk.mod >/dev/null; $p "${GADTOOLS:-out/gadtools.library}" out/gadpk.mod >/dev/null; $p $m/workbench.library_40.5 out/wbpk.mod >/dev/null
s() { a+=(--swap "$1=$2"); }; a=()
s utility.library out/utility.020; s mathieeesingbas.lib out/singbas.mod; s keymap.library out/keymap.mod; s ram-handler out/ram.mod; s audio.device out/audio.raw; s timer.device "${TIMER:-out/timer.raw}"; s input_40.1 out/input.raw
s console.device out/console.raw; s con-handler out/conhand.mod; s shell out/shell.mod; s misc.resource out/misc.mod; s potgo.resource out/potgo.mod; s filesystem.resource out/filesysres.mod; s cia.resource out/cia.mod; s disk.resource out/disk.mod
s battclock.resource out/battclock.mod; s battmem.resource out/battmem.mod; s gadtools.library out/gadpk.mod; s trackdisk.device out/trackdisk.mod; s scsi.device "${SCSI:-out/scsi-488.mod}"; s 'expansion_40.2(A4000)' out/expansion-z3.mod
s ramlib out/ramlib.mod; s ramdrive out/ramdrive.mod; s icon.library out/icon.raw; s dos.library out/dos.mod; s filesystem_40.1 "${FS:-out/ffs.mod}"; s workbench.library out/wbpk.mod; s layers.library out/layers.raw; s intuition.library out/intuition.raw; s graphics.lib out/graphics.raw
s romboot_40.1 out/strap.mod
python tools/okrom.py build $m/layout.txt "$o" "${a[@]}" --drop bootmenu --add openkick.boot=out/boot.mod --add openkick.noclick=out/noclick.mod --add okicon.library=out/okiconpk.mod --add openkick.diskretry=out/diskretry.mod --down misc.resource --up audio.device --up ram-handler --up con-handler "$@"
