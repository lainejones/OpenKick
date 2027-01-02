# SPDX-License-Identifier: MPL-2.0
# OpenKick - build under WSL with amiga-gcc in the PATH: make
CC = sh tools/cc.sh
MODFLAGS = -Os -fomit-frame-pointer -fno-auto-inc-dec -ffreestanding -fno-builtin -Wall -Wno-pointer-sign -nostdlib -s -Iout/inc
CLIFLAGS = -O2 -Wno-format -noixemul -Wall -Wno-pointer-sign -fomit-frame-pointer -s

UTIL = src/utility/entry.S src/utility/utility.c src/utility/end.S

$(shell mkdir -p out; [ out/inc/done -nt tools/longargs.sh ] || bash tools/longargs.sh out/inc)     # numbers go into system calls as whole long words
all: out/exec.mod out/workbench.library out/wbtask.mod out/burst.mod out/ramsey out/ffs.mod out/gadtools.library out/strap.mod out/ramdrive.mod out/card.mod out/carddisk.mod out/ramlib.mod out/dos.mod out/noclick.mod out/clicks out/battclock.mod out/battmem.mod out/clocktest out/cia.mod out/disk.mod out/trackdisk.mod out/ciacmp out/tdcmp out/tdreal out/misc.mod out/potgo.mod out/filesysres.mod out/rescmp out/conspeed out/utility.020 out/utility.000 out/resdump out/utilcmp out/boot.mod out/okmod.library out/procs out/okmmu.library out/mmutest out/dmatest out/borrow030 out/SoftKick out/reboot out/kicktag out/rawecho out/OkMMU out/ok060.library out/ok040.library out/sptest out/fpdenorm out/fppend out/fpuprog out/fpufast out/cpuregs out/fputest out/singbas.mod out/singbas.000 out/mathffp.mod out/ffpcmp out/mathtrans.library out/ftrcmp out/mathieeedoubbas.library out/dblcmp out/mathieeedoubtrans.library out/dtrcmp out/keymap.mod out/expansion.mod out/expansion-12.mod out/expansion-z3.mod out/packed.stub out/boards out/setkm out/trace.mod out/logput.mod out/trace4.mod out/bootlist.mod out/diskretry.mod out/diskretry-test.mod out/ram.mod out/icon.raw out/okicon.library out/iffparse.library out/layers.raw out/intuition.raw out/graphics.raw out/laycmp out/laywin out/scrlook out/gfxcmp out/blitcmp out/linecmp out/blitown out/gfxpatch out/iffcmp out/iffreal out/audcmp out/audreal out/timcmp out/timdrift out/kbdcmp out/gpcmp out/incmp out/concmp out/hancmp out/diskev out/audio.raw out/timer.raw out/input.raw out/console.raw out/conhand.mod out/shell.mod out/Shell-Edit out/iconcmp out/iconcol out/iconsay out/iconlist out/iconlog out/ramcmp out/rammisc out/dosnode out/fscmp out/doscmp out/dosvec out/dossys out/dosfile out/dosname out/dosmatch out/taskproc out/dosproc out/dosload out/dosproc out/dosours out/dospatch out/DiskSetup out/mathieeesingtrans.library out/strcmp out/timagain out/inhloop

out/utility.020: $(UTIL)
	$(CC) $(MODFLAGS) -m68060 -D__mc68020__ -o $@ $(UTIL)

out/utility.000: $(UTIL)
	$(CC) $(MODFLAGS) -m68000 -o $@ $(UTIL)

KEYM = src/keymap/entry.S src/keymap/keymap.c src/keymap/usa.S src/keymap/end.S
out/keymap.mod: $(KEYM)
	$(CC) $(MODFLAGS) -m68000 -o $@ $(KEYM)

# expansion-z3: machines with Zorro III (A3000, A4000); expansion-12: A1200
EXPA = src/expansion/entry.S src/expansion/expansion.c src/expansion/end.S
out/expansion.mod: $(EXPA)
	$(CC) $(MODFLAGS) -fno-strict-aliasing -m68000 -o $@ $(EXPA)
out/expansion-12.mod: $(EXPA)
	$(CC) $(MODFLAGS) -fno-strict-aliasing -m68020 -DCARDRAM -o $@ $(EXPA)
out/expansion-z3.mod: $(EXPA)
	$(CC) $(MODFLAGS) -fno-strict-aliasing -m68020 -DZORRO3 -o $@ $(EXPA)

RAMH = src/ram/entry.S src/ram/ram.c src/ram/end.S
out/ram.mod: $(RAMH)
	$(CC) $(MODFLAGS) -fno-strict-aliasing -m68000 -o $@ $(RAMH)

FFS = src/filesystem/entry.S src/filesystem/ffs.c src/filesystem/end.S
# ffs.mod is loaded from disk, ffsrom.mod is for a ROM. No -msmall-code: the module is larger than 32 KB, and the linker's detours ("using long jump") go wrong: Delete said "object is in use"
out/ffs.mod out/ffsrom.mod: $(FFS)
	$(CC) $(MODFLAGS) $(FFSX) $(if $(findstring ffsrom,$@),-DINROM) -fno-strict-aliasing -Wno-misleading-indentation -Wno-parentheses -fno-ivopts -m68000 -o $@ $(FFS)

out/hdfill: tests/hdfill.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -o $@ $<

out/ramcmp: tests/ramcmp.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -o $@ $<

out/rammisc: tests/rammisc.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -o $@ $<

CONH = src/conhand/entry.S src/conhand/conhand.c src/conhand/end.S
out/conhand.mod: $(CONH)
	$(CC) $(MODFLAGS) -fno-strict-aliasing -Wno-misleading-indentation -fno-ivopts -m68000 $(CONX) -o $@ $(CONH)

ICON = src/icon/entry.S src/icon/icon.c src/icon/end.S
# what -Os turns on and makes this code bigger: 724 bytes in the Workbench
WBSMALL = -fno-inline-functions-called-once -fno-tree-forwprop -fno-move-loop-invariants -fno-tree-dominator-opts -fno-tree-pre -fno-tree-ch -fno-caller-saves
OKICON = src/okicon/entry.S src/okicon/okicon.c src/okicon/decode.c src/okicon/end.S
out/okicon.library: $(OKICON) src/okicon/decode.h src/icon/extra.h
	$(CC) $(MODFLAGS) -fno-strict-aliasing -Wno-misleading-indentation -fno-ivopts $(WBSMALL) -m68000 -o $@ $(OKICON)
out/icon.raw: $(ICON) src/icon/extra.h
	$(CC) $(MODFLAGS) -msmall-code -fno-strict-aliasing -m68000 -o $@ $(ICON)

TIME = src/timer/entry.S src/timer/timer.c src/timer/end.S
out/timer.raw: $(TIME)
	$(CC) $(MODFLAGS) -fno-strict-aliasing -Wno-misleading-indentation -m68000 -o $@ $(TIME)

CONS = src/console/entry.S src/console/console.c src/console/end.S
out/console.raw: $(CONS) Makefile
	$(CC) $(MODFLAGS) -fno-strict-aliasing -Wno-misleading-indentation -Wno-parentheses -fno-tree-scev-cprop -fno-ivopts -m68000 -o $@ $(CONS)

KEYB = src/input/kbentry.S src/input/keyboard.c src/input/kbend.S
out/keyboard41.raw: $(KEYB)
	$(CC) $(MODFLAGS) -DALONE -fno-strict-aliasing -Wno-misleading-indentation -m68000 -o $@ $(KEYB)

GAMEP = src/input/gpentry.S src/input/gameport.c src/input/gpend.S
out/gameport41.raw: $(GAMEP)
	$(CC) $(MODFLAGS) -DALONE -fno-strict-aliasing -Wno-misleading-indentation -m68000 -o $@ $(GAMEP)

INPUTD = src/input/inentry.S src/input/input.c src/input/inend.S
out/input41.raw: $(INPUTD)
	$(CC) $(MODFLAGS) -DALONE -fno-strict-aliasing -Wno-misleading-indentation -m68000 -o $@ $(INPUTD)

# the three as one module, in the place of 3.1's input_40.1
out/input.raw: $(GAMEP) $(KEYB) $(INPUTD)
	$(CC) $(MODFLAGS) -fno-strict-aliasing -Wno-misleading-indentation -m68000 -o $@ $(GAMEP) $(KEYB) $(INPUTD)

AUDI = src/audio/entry.S src/audio/audio.c src/audio/end.S
out/audio.raw: $(AUDI)
	$(CC) $(MODFLAGS) -fno-strict-aliasing -Wno-misleading-indentation -m68000 -o $@ $(AUDI)

GADT = $(addprefix src/gadtools/,entry.S image.c gadget.c listview.c message.c menu.c end.S)
GTFLAGS = $(MODFLAGS) -fno-strict-aliasing -Wno-misleading-indentation -Wno-parentheses -fno-ivopts -m68000
out/gadtools.library: $(GADT) src/gadtools/gadtools.h
	$(CC) $(GTFLAGS) -DNAME='"gadtools.library"' -DFLAGS=0x80 -DPRI=-120 -o $@ $(GADT)
out/oktools.library: $(GADT) src/gadtools/gadtools.h
	$(CC) $(GTFLAGS) -DNAME='"oktools.library"' -DFLAGS=0x80 -DPRI=0 -o $@ $(GADT)

WBL = $(addprefix src/workbench/,entry.S start.c icons.c window.c menu.c ask.c launch.c app.c drag.c files.c remove.c info.c text.c list.c back.c end.S)
# constant tables go with the code: a ROM module is one hunk
WBS = $(patsubst src/workbench/%.c,out/wb-%.s,$(filter %.c,$(WBL)))
out/wb-%.s: src/workbench/%.c src/workbench/workbench.h
	$(CC) $(GTFLAGS) $(WBSMALL) -msmall-code -S -o $@.tmp $< && sed 's/^\t\.data$$/\t.text/' $@.tmp > $@
out/workbench.library: $(WBS) src/workbench/entry.S src/workbench/end.S
	$(CC) $(GTFLAGS) -o $@ src/workbench/entry.S $(WBS) src/workbench/end.S

IFFP = src/iffparse/entry.S src/iffparse/iffparse.c src/iffparse/end.S
out/iffparse.library: $(IFFP)
	$(CC) $(MODFLAGS) -fno-strict-aliasing -m68000 -o $@ $(IFFP)

LAYE = src/layers/entry.S src/layers/layers.c src/layers/end.S
out/layers.raw: $(LAYE)
	$(CC) $(MODFLAGS) -msmall-code -fno-strict-aliasing -Wno-misleading-indentation -Wno-parentheses -fno-ivopts -m68000 -o $@ $(LAYE)
out/dragtime out/clickspy: CLIFLAGS += -fno-strict-aliasing
out/laywin out/dragtime out/clickspy out/scrlook: out/%: tests/%.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -Wno-parentheses -o $@ $<
out/laycmp: tests/laycmp.c
	$(CC) $(CLIFLAGS) -fno-auto-inc-dec -Wno-misleading-indentation -Wno-parentheses -Wno-format -o $@ $<

# graphics.library: begun. gfxcmp has our calls beside 3.1's (tests/gfxtest.py), gfxpatch puts them into a running 3.1
GFXO = out/gfx_region.o out/gfx_rast.o out/gfx_bitmap.o out/gfx_blit.o out/gfx_blitfast.o out/gfx_draw.o out/gfx_text.o out/gfx_textfast.o out/gfx_pixel.o out/gfx_pixelfast.o out/gfx_gel.o out/gfx_color.o out/gfx_view.o out/gfx_vport.o out/gfx_merge.o out/gfx_frame.o out/gfx_sprite.o out/gfx_modes.o out/gfx_video.o out/gfx_start.o out/gfx_lock.o out/gfx_own.o
out/gfx_own.o out/gfx_lock.o out/gfx_blitfast.o out/gfx_textfast.o out/gfx_pixelfast.o: out/gfx_%.o: src/graphics/%.S
	$(CC) -m68000 -c -o $@ $<
out/gfx_%.o: src/graphics/%.c src/graphics/graphics.h src/graphics/walk.h
	$(CC) $(MODFLAGS) -fno-strict-aliasing -Wno-misleading-indentation -Wno-parentheses -fno-ivopts -m68000 -c -o $@ $<
out/blitown out/drawprobe out/linemap out/textmap out/pixmap out/gelmap out/colmap out/viewmap out/modemap out/monmap out/modecall out/modespy out/loadmap out/sprmap out/vsmap: out/%: tests/%.c tests/fonts.h
	$(CC) $(CLIFLAGS) -fno-auto-inc-dec -Wno-misleading-indentation -o $@ $<
out/gfxcmp out/blitcmp out/linecmp out/textcmp out/pixcmp out/gelcmp out/colcmp out/viewcmp out/loadcmp out/sprcmp out/vscmp out/modecmp out/dbcmp out/moncmp out/startcmp out/gfxbench: out/%: tests/%.c tests/gfxcopy.h tests/gfxworld.h tests/fonts.h src/graphics/calls.h $(GFXO)
	$(CC) $(CLIFLAGS) -fno-auto-inc-dec -Wno-misleading-indentation -Wno-parentheses -Wno-format -Wno-overflow -o $@ $< $(GFXO)
out/viewcmp: tests/viewmap.c
out/loadcmp: tests/loadmap.c
out/sprcmp: tests/sprmap.c
out/vscmp: tests/vsmap.c
out/modecmp: tests/modecall.c
out/dbcmp: tests/modemap.c
out/moncmp out/startcmp: tests/monmap.c
# intuition.library: begun. intcmp has our calls beside 3.1's (tests/inttest.py)
INTO = out/int_class.o out/int_image.o out/int_misc.o out/int_sysimage.o out/int_screen.o out/int_display.o out/int_pubscreen.o out/int_window.o out/int_winmove.o out/int_gadget.o out/int_gadclass.o out/int_input.o out/int_gadact.o out/int_menu.o out/int_request.o out/int_sysreq.o out/int_alert.o out/int_pointer.o out/int_settings.o
out/int_%.o: src/intuition/%.c src/intuition/intuition.h src/intuition/screen.h src/intuition/window.h src/intuition/gadget.h src/intuition/input.h
	$(CC) $(MODFLAGS) -fno-strict-aliasing -Wno-misleading-indentation -Wno-parentheses -fno-ivopts -m68000 -c -o $@ $< -Wno-parentheses -Wno-misleading-indentation -Wno-unused-parameter
out/intuition.raw: src/intuition/entry.S src/intuition/vectors.c src/intuition/math.S src/intuition/end.S src/intuition/calls.h $(INTO) out/int_start.o
	$(CC) $(MODFLAGS) -m68000 -o $@ src/intuition/entry.S src/intuition/vectors.c out/int_start.o $(INTO) src/intuition/math.S src/intuition/end.S
out/gfx_topaz.c: tools/mkfont.py src/graphics/topaz.txt
	python3 $^ $@
out/gfx_topaz.o: out/gfx_topaz.c
	$(CC) $(MODFLAGS) -m68000 -c -o $@ $<
out/graphics.raw: src/graphics/entry.S src/graphics/vectors.c src/graphics/end.S src/graphics/muldi.S src/intuition/math.S src/graphics/calls.h $(GFXO) out/gfx_font.o out/gfx_topaz.o
	$(CC) $(MODFLAGS) -m68000 -o $@ src/graphics/entry.S src/graphics/vectors.c out/gfx_font.o $(GFXO) out/gfx_topaz.o src/graphics/muldi.S src/intuition/math.S src/graphics/end.S
out/devraw out/timalive out/icrmask out/afterdump out/big64 out/appstep out/oddstack out/wbwin out/winflags out/patched out/reqstack out/fills out/rtgscr out/rtgpen out/vechook out/vbchain out/cpuvecs out/devclose out/inherit out/sysout out/sysio out/gfxinner out/gfxtrace out/gfxmem out/cprlife out/monhook out/dmaon out/nullrect out/framespy out/ibpriv out/weighname out/tofwait out/fontflags out/rdcmp out/ldcmp out/grab out/gtcmp out/ptrhot out/sprdbl out/dualpf out/ptrpos out/sprres out/copinit out/shifts out/gfxkeep out/spralloc out/msinit out/omcall out/dilook out/gfxspy out/gfxlook out/intlook out/ipspy out/setcmp: out/%: tests/%.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -o $@ $<
out/intcmp: tests/intcmp.c src/intuition/calls.h $(INTO)
	$(CC) $(CLIFLAGS) -fno-auto-inc-dec -Wno-misleading-indentation -Wno-parentheses -Wno-format -Wno-overflow -Wno-unused-variable -o $@ $< $(INTO)

out/menufrag out/menufree out/wbcycle out/srtest out/logocmp out/a6cmp out/regcmp out/ginfo out/alertret out/devname: out/%: tests/%.c
	$(CC) $(CLIFLAGS) -fno-auto-inc-dec -Wno-misleading-indentation -Wno-parentheses -Wno-format -Wno-unused -o $@ $<

out/scrcmp out/wincmp out/gadcmp out/inpcmp out/reqcmp: out/%: tests/%.c tests/ourint.h src/intuition/calls.h $(INTO)
	$(CC) $(CLIFLAGS) -fno-auto-inc-dec -Wno-misleading-indentation -Wno-parentheses -Wno-format -Wno-overflow -Wno-unused -o $@ $< $(INTO)

out/gfxpatch: tests/gfxpatch.c src/graphics/calls.h $(GFXO)
	$(CC) $(CLIFLAGS) -o $@ $< $(GFXO)

out/iffcmp: tests/iffcmp.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -Wno-unused -o $@ $<

out/conspeed: tests/conspeed.c
	$(CC) $(CLIFLAGS) -o $@ $< -lamiga
out/cia.mod: src/res/cia.S
	$(CC) $(MODFLAGS) -m68000 -o $@ $<
DISKR = src/res/diskentry.S src/res/disk.c src/expansion/end.S
out/disk.mod: $(DISKR)
	$(CC) $(MODFLAGS) -fno-strict-aliasing -Wno-misleading-indentation -m68000 -o $@ $(DISKR)
TRACKD = src/trackdisk/entry.S src/trackdisk/trackdisk.c src/expansion/end.S
out/trackdisk.mod: $(TRACKD)
	$(CC) $(MODFLAGS) -fno-strict-aliasing -Wno-misleading-indentation -Wno-parentheses -fno-ivopts -m68000 -o $@ $(TRACKD)
BATT = src/res/battentry.S src/res/batt.c src/expansion/end.S
out/battclock.mod: $(BATT) src/res/clockchip.h
	$(CC) $(MODFLAGS) -fno-strict-aliasing -Wno-misleading-indentation -m68000 -o $@ $(BATT)
out/battmem.mod: $(BATT) src/res/clockchip.h
	$(CC) $(MODFLAGS) -DMEM -fno-strict-aliasing -Wno-misleading-indentation -m68000 -o $@ $(BATT)
out/clocktest: tests/clocktest.c src/res/clockchip.h
	$(CC) $(CLIFLAGS) -fno-auto-inc-dec -Wno-misleading-indentation -o $@ $<
out/noclick.mod: src/noclick/noclick.S
	$(CC) $(MODFLAGS) -m68000 -o $@ $<
out/wbtask.mod: src/wbtask/wbtask.S
	$(CC) $(MODFLAGS) -m68000 -o $@ $<
out/burst.mod: src/ramsey/burst.S
	$(CC) $(MODFLAGS) -m68040 -o $@ $<
out/ramsey: tests/ramsey.c
	$(CC) $(CLIFLAGS) -o $@ $<
out/clicks: tests/clicks.c
	$(CC) $(CLIFLAGS) -o $@ $<
out/misc.mod: src/res/misc.S
	$(CC) $(MODFLAGS) -m68000 -o $@ $<
out/potgo.mod: src/res/potgo.S
	$(CC) $(MODFLAGS) -m68000 -o $@ $<
out/filesysres.mod: src/res/filesysres.S
	$(CC) $(MODFLAGS) -m68000 -o $@ $<
out/ciacmp: tests/ciacmp.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -o $@ $<
out/tdcmp: tests/tdcmp.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -o $@ $<
out/tdreal: tests/tdreal.c
	$(CC) $(CLIFLAGS) -fno-ivopts -Wno-format -o $@ $<
out/rescmp: tests/rescmp.c
	$(CC) $(CLIFLAGS) -o $@ $<
out/concmp: tests/concmp.c tests/conlook.h
	$(CC) $(CLIFLAGS) -o $@ $<
out/diskev: tests/diskev.c
	$(CC) $(CLIFLAGS) -o $@ $<
out/bcplunit: tests/bcplunit.c
	$(CC) $(CLIFLAGS) -Wno-unused -Wno-misleading-indentation -o $@ $<
out/bcpltrace: tests/bcpltrace.c
	$(CC) $(CLIFLAGS) -Wno-unused -Wno-misleading-indentation -o $@ $<
out/hancmp: tests/hancmp.c tests/conlook.h
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -Wno-char-subscripts -o $@ $<
out/incmp: tests/incmp.c
	$(CC) $(CLIFLAGS) -o $@ $<
out/gpcmp: tests/gpcmp.c
	$(CC) $(CLIFLAGS) -o $@ $<
out/kbdcmp: tests/kbdcmp.c
	$(CC) $(CLIFLAGS) -o $@ $<
out/timdrift: tests/timdrift.c
	$(CC) $(CLIFLAGS) -o $@ $<
out/timcmp: tests/timcmp.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -Wno-unused -o $@ $<
out/timagain: tests/timagain.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -o $@ $<
out/inhloop: tests/inhloop.c
	$(CC) $(CLIFLAGS) -o $@ $<
out/audreal: tests/audreal.c
	$(CC) $(CLIFLAGS) -o $@ $<
out/audcmp: tests/audcmp.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -Wno-unused -o $@ $<

out/iffreal: tests/iffreal.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -Wno-unused -o $@ $<

out/iconcmp: tests/iconcmp.c tests/utilcmp_call.S
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -Wno-unused -o $@ $^

out/iconsay: tests/iconsay.c tests/utilcmp_call.S
	$(CC) $(CLIFLAGS) -o $@ $^

out/iconcol: tests/iconcol.c tests/utilcmp_call.S
	$(CC) $(CLIFLAGS) -o $@ $^

out/iconlist: tests/iconlist.c tests/utilcmp_call.S
	$(CC) $(CLIFLAGS) -o $@ tests/iconlist.c tests/utilcmp_call.S

out/iconlog: tests/iconlog.c
	$(CC) $(CLIFLAGS) -o $@ $<

out/dosnode: tests/dosnode.c
	$(CC) $(CLIFLAGS) -o $@ $<

out/packed.stub: src/packed/entry.S
	$(CC) $(MODFLAGS) -m68000 -o $@ $<

out/boards: tests/boards.c
	$(CC) $(CLIFLAGS) -o $@ $<

out/chiprev: tests/chiprev.c
	$(CC) $(CLIFLAGS) -o $@ $<

out/setkm: tests/setkm.c
	$(CC) $(CLIFLAGS) -o $@ $<

# 68000 code: one build for every machine
out/boot.mod: src/boot/entry.S src/boot/boot.c src/boot/end.S
	$(CC) $(MODFLAGS) -m68000 -o $@ $^

CARD = src/card/entry.S src/card/card.c src/expansion/end.S
out/card.mod: $(CARD)
	$(CC) $(MODFLAGS) -fno-strict-aliasing -fno-ivopts -Wno-misleading-indentation -m68000 -o $@ $(CARD)

CDISK = src/carddisk/entry.S src/carddisk/carddisk.c src/expansion/end.S
out/carddisk.mod: $(CDISK)
	$(CC) $(MODFLAGS) -fno-strict-aliasing -fno-ivopts -Wno-misleading-indentation -m68000 -o $@ $(CDISK)

out/ramdrive.mod: src/ramdrive/entry.S src/ramdrive/ramdrive.c src/ramdrive/end.S
	$(CC) $(MODFLAGS) -fno-strict-aliasing -fno-ivopts -Wno-misleading-indentation -m68000 -o $@ $^

out/strap.mod: src/strap/entry.S src/strap/strap.c src/strap/menu.c src/strap/screen.c src/strap/end.S src/strap/screen.h src/strap/art.h
	$(CC) $(MODFLAGS) -fno-strict-aliasing -fno-ivopts -Wno-misleading-indentation -m68000 -o $@ $(filter-out %.h,$^)

EXEC = src/exec/entry.S src/exec/exec.c src/exec/fast.S src/exec/end.S
out/whdquit.slave: tests/whdquit.S
	$(CC) -nostdlib -m68000 -s -o $@ $<

out/exec.mod: $(EXEC)
	$(CC) $(MODFLAGS) -fno-strict-aliasing -fno-ivopts -fno-delete-null-pointer-checks -Wno-misleading-indentation -m68000 -o $@ $(EXEC)

out/ramlib.mod: src/ramlib/entry.S src/ramlib/ramlib.c src/ramlib/end.S
	$(CC) $(MODFLAGS) -fno-strict-aliasing -fno-ivopts -Wno-misleading-indentation -m68000 -o $@ $^

out/okmod.library: tests/okmod.S
	$(CC) -m68000 -nostdlib -s -o $@ $<

out/resdump: tests/resdump.c
	$(CC) $(CLIFLAGS) -o $@ $<

out/utilcmp: tests/utilcmp.c tests/utilcmp_call.S
	$(CC) $(CLIFLAGS) -o $@ $^

out/procs: tests/procs.c
	$(CC) -m68020 $(CLIFLAGS) -o $@ $<

MMU = src/mmu/entry.S src/mmu/mmu.c src/mmu/super.S src/mmu/end.S
out/okmmu.library: $(MMU) include/okmmu.h
	$(CC) $(MODFLAGS) -m68060 -o $@ $(MMU)

out/OkMMU: src/mmu/okmmu_cmd.c include/okmmu.h
	$(CC) -m68060 $(CLIFLAGS) -o $@ $<

out/mmutest: tests/mmutest.c tests/cpuregs.S src/mmu/super.S include/okmmu.h
	$(CC) -m68060 $(CLIFLAGS) -o $@ tests/mmutest.c tests/cpuregs.S src/mmu/super.S

out/dmatest: tests/dmatest.c tests/dmahw.S src/mmu/super.S include/okmmu.h
	$(CC) -m68060 $(CLIFLAGS) -o $@ tests/dmatest.c tests/dmahw.S src/mmu/super.S

out/SoftKick: src/softkick/softkick.c src/softkick/softhw.S src/mmu/super.S
	$(CC) -m68030 $(CLIFLAGS) -o $@ $^

out/cdiskapi: tests/cdiskapi.c
	$(CC) $(CLIFLAGS) -m68000 -o $@ $<
out/cardapi: tests/cardapi.c
	$(CC) $(CLIFLAGS) -m68000 -o $@ $<

out/ideodd: tests/ideodd.c
	$(CC) $(CLIFLAGS) -m68000 -o $@ $<

out/devspeed: tests/devspeed.c
	$(CC) $(CLIFLAGS) -m68000 -o $@ $<

out/execspeed: tests/execspeed.c
	$(CC) $(CLIFLAGS) -m68000 -o $@ $<

out/execapi: tests/execapi.c
	$(CC) $(CLIFLAGS) -m68000 -o $@ $<

out/execoff: tests/execoff.c
	$(CC) -m68000 $(CLIFLAGS) -o $@ $<

out/reboot: tests/reboot.c
	$(CC) -m68000 $(CLIFLAGS) -o $@ $<

out/rawecho: tests/rawecho.c
	$(CC) $(CLIFLAGS) -o $@ tests/rawecho.c

out/kicktag: tests/kicktag.c
	$(CC) $(CLIFLAGS) -o $@ tests/kicktag.c

out/borrow030: tests/borrow030.c tests/borrowhw.S src/mmu/super.S
	$(CC) -m68030 $(CLIFLAGS) -o $@ $^

out/cpuregs: tests/cpuregs.c tests/cpuregs.S src/mmu/super.S
	$(CC) -m68060 $(CLIFLAGS) -o $@ $^

out/fputest: tests/fputest.c
	$(CC) -m68000 $(CLIFLAGS) -o $@ $<

SING = src/singbas/entry.S src/singbas/singbas.c src/singbas/end.S
out/singbas.mod: $(SING)
	$(CC) $(MODFLAGS) -m68060 -o $@ $(SING)
out/singbas.000: $(SING)
	$(CC) $(MODFLAGS) -m68000 -o $@ $(SING)

FFP = src/mathffp/ffp.S src/mathffp/end.S
out/mathffp.mod: $(FFP)
	$(CC) $(MODFLAGS) -m68000 -o $@ $(FFP)
out/ffpcmp: tests/ffpcmp.c tests/mathcall.S $(FFP)
	$(CC) -m68000 -O1 -fno-auto-inc-dec -fno-ivopts -noixemul -Wall -Wno-pointer-sign -Wno-parentheses -Wno-format -Wno-misleading-indentation -DOURS -DTEST -s -o $@ $^

FTR = src/mathtrans/ftr.S src/mathtrans/end.S
out/mathtrans.library: $(FTR) src/mathtrans/const.S
	$(CC) $(MODFLAGS) -m68000 -o $@ $(FTR)
out/ftrcmp: tests/ftrcmp.c tests/mathcall.S $(FTR) src/mathtrans/const.S
	$(CC) -m68000 -O1 -fno-auto-inc-dec -fno-ivopts -noixemul -Wall -Wno-pointer-sign -Wno-parentheses -Wno-format -Wno-misleading-indentation -DOURS -DTEST -s -o $@ tests/ftrcmp.c tests/mathcall.S $(FTR)

DBL = src/doubbas/dbl.S src/doubbas/end.S
out/mathieeedoubbas.library: $(DBL)
	$(CC) $(MODFLAGS) -m68000 -o $@ $(DBL)
out/dblcmp: tests/dblcmp.c tests/mathcall.S $(DBL)
	$(CC) -m68000 -O1 -fno-auto-inc-dec -fno-ivopts -noixemul -Wall -Wno-pointer-sign -Wno-parentheses -Wno-format -Wno-misleading-indentation -DOURS -DTEST -s -o $@ tests/dblcmp.c tests/mathcall.S $(DBL)

DTR = out/dtr0.o out/dtr20.o out/dtrfpu.o
out/dtr0.o out/dtr20.o: out/dtr%.o: src/doubtrans/dtr.S src/doubtrans/const.S
	$(CC) -m68000 -DCPU=$* -c -o $@ $<
out/dtrfpu.o: src/doubtrans/fpu.S src/doubtrans/const.S
	$(CC) -m68000 -c -o $@ $<
out/mathieeedoubtrans.library: src/doubtrans/lib.S $(DTR) src/doubtrans/end.S
	$(CC) $(MODFLAGS) -m68000 -o $@ $^
out/dtrcmp: tests/dtrcmp.c tests/mathcall.S $(DTR)
	$(CC) -m68000 -O1 -fno-auto-inc-dec -fno-ivopts -noixemul -Wall -Wno-pointer-sign -Wno-parentheses -Wno-format -Wno-misleading-indentation -DOURS -s -o $@ $^

STR = out/str0.o out/str20.o out/strfpu.o
out/str0.o out/str20.o: out/str%.o: src/mathtrans/ftr.S src/mathtrans/const.S
	$(CC) -m68000 -DSINGLE -DCPU=$* -c -o $@ $<
out/strfpu.o: src/singtrans/fpu.S src/singtrans/const.S
	$(CC) -m68000 -c -o $@ $<
out/mathieeesingtrans.library: src/singtrans/lib.S $(STR) src/singtrans/end.S
	$(CC) $(MODFLAGS) -m68000 -o $@ $^
out/strcmp: tests/strcmp.c tests/mathcall.S $(STR)
	$(CC) -m68000 -O1 -fno-auto-inc-dec -fno-ivopts -noixemul -Wall -Wno-pointer-sign -Wno-parentheses -Wno-format -Wno-misleading-indentation -DOURS -s -o $@ $^

out/logput.mod: tests/logput.S
	$(CC) -m68000 -nostdlib -s -o $@ $<

out/trace.mod: tests/trace.S
	$(CC) -m68000 -nostdlib -s -o $@ $<

out/trace4.mod: tests/trace.S
	$(CC) -DLIGHT -m68000 -nostdlib -s -o $@ $<

out/bootlist.mod: tests/bootlist.S
	$(CC) -m68000 -nostdlib -s -o $@ $<

out/diskretry.mod: src/diskretry/retry.S
	$(CC) -m68000 -nostdlib -s -o $@ $<

# always finds "no disk": for the emulator
out/diskretry-test.mod: src/diskretry/retry.S
	$(CC) -DTEST -m68000 -nostdlib -s -o $@ $<

.PHONY: all

SP = third_party/m68060sp
out/%.bin: $(SP)/%.sa tools/sa2bin.py
	python3 tools/sa2bin.py $< $@

out/ok060.library: src/cpu060/ok060.S out/isp.bin out/fpsp.bin
	$(CC) -m68060 -nostdlib -s -o $@ $<

# Motorola's 68040 package is source in Motorola's syntax; the script that came with it makes gas syntax of it
FP4 = third_party/m68040fpsp
FP4S = bindec binstr decbin do_func gen_except get_op kernel_ex res_func round sacos sasin satan satanh scosh setox sgetem sint slogn slog2 \
	smovecr srem_mod scale ssin ssinh stan stanh sto_res stwotox tbldo util x_bsun x_fline x_operr x_ovfl x_snan x_store x_unfl x_unimp \
	x_unsupp bugfix
# (gas exports every constant, and some files use the same short names for different ones)
out/fpsp040/%.s: $(FP4)/%.sa
	@mkdir -p out/fpsp040
	sh $(FP4)/asm2gas $< | sed -E 's/\b(X|XDCARE|XFRAC|XFRACLO|N)\b/\1_$*/g' >$@
out/fpsp040/fpsp.defs: $(FP4)/fpsp.h
	@mkdir -p out/fpsp040
	sh $(FP4)/asm2gas $< >$@
out/ok040.library: src/cpu040/ok040.S src/cpu040/skel040.S src/cpu040/end.S out/fpsp040/fpsp.defs $(FP4S:%=out/fpsp040/%.s)
	$(CC) -m68040 -nostdlib -s -Wa,-Iout/fpsp040 -o $@ src/cpu040/ok040.S src/cpu040/skel040.S $(FP4)/copyright.s $(FP4S:%=out/fpsp040/%.s) src/cpu040/end.S

out/sptest: tests/sptest.c tests/sptest.S out/itest.bin out/ftest.bin
	$(CC) -m68060 $(CLIFLAGS) -o $@ tests/sptest.c tests/sptest.S

out/swprobe: tests/swprobe.c
	$(CC) -m68020 $(CLIFLAGS) -o $@ $<

out/exprobe: tests/exprobe.c
	$(CC) -m68020 $(CLIFLAGS) -o $@ $<

FPUPROG = -m68020 -m68881 -O2 -noixemul -w -s
out/fpdenorm out/fppend: out/%: tests/%.c tests/sptest.S out/itest.bin out/ftest.bin
	$(CC) -m68060 $(CLIFLAGS) -w -o $@ $< tests/sptest.S
out/fpuprog: tests/fpuprog.c
	$(CC) $(FPUPROG) -o $@ $< -lm
out/fpufast: tests/fpuprog.c
	$(CC) $(FPUPROG) -ffast-math -o $@ $< -lm

SHEL = src/shell/entry.S src/shell/shell.c src/shell/commands.c src/shell/end.S
out/shell.mod: $(SHEL) src/shell/shell.h src/shedit/call.h
	$(CC) $(MODFLAGS) -msmall-code -mregparm=3 -fno-strict-aliasing -Wno-misleading-indentation -m68000 -o $@ $(SHEL)
# only for tests/clinit.py, which makes the .tmp.c
out/clinit-r%.mod: src/shell/clinit-r%.tmp.c tests/clinit.c
	$(CC) $(MODFLAGS) $(POKE) -mregparm=3 -fno-strict-aliasing -w -m68000 -o $@ src/shell/entry.S $< src/shell/commands.c src/shell/end.S
out/clinit-o%.mod: src/shell/clinit-o%.tmp.c tests/clinit.c src/dos/cliinit.c src/dos/dos.h
	$(CC) $(MODFLAGS) $(POKE) -DOURS -mregparm=3 -fno-strict-aliasing -w -m68000 -o $@ src/shell/entry.S $< src/shell/commands.c src/dos/cliinit.c src/shell/end.S
SHED = src/shedit/start.S src/shedit/edit.c src/shedit/disk.c
out/Shell-Edit: $(SHED) src/shedit/edit.h src/shedit/call.h
	$(CC) $(MODFLAGS) -fno-strict-aliasing -Wno-misleading-indentation -m68000 -o $@ $(SHED)

# the commands of C:, each a file of its own (docs/ccmd.md)
CCMD = $(patsubst src/c/%.c,out/c/%,$(wildcard src/c/*.c))
out/c: $(CCMD)
out/libcmath.a: src/c/math.S
	m68k-amigaos-as -m68000 -o out/cmath.o $< && rm -f $@ && m68k-amigaos-ar rcs $@ out/cmath.o
out/c/%: src/c/%.c src/c/cmd.h src/c/entry.S out/libcmath.a
	@mkdir -p out/c
	m68k-amigaos-gcc -m68000 -Os -fomit-frame-pointer -noixemul -fno-ivopts -fno-auto-inc-dec -fno-builtin -fno-toplevel-reorder -Wall -Wno-pointer-sign -nostartfiles -nostdlib -s -o $@ src/c/entry.S $< -Lout -lcmath
out/fakevol: tests/fakevol.c
	m68k-amigaos-gcc -O1 -m68000 -noixemul -Wall -Wno-pointer-sign -o $@ $<
.PHONY: out/c

# checks and repairs disks, on disk with OpenBench (docs/diskrepair.md). -fbbb=-: see DiskSetup, below
DISKREPAIR = src/diskrepair/diskrepair.c src/diskrepair/other.c src/diskrepair/pfs.c src/diskrepair/sfs.c src/diskrepair/gui.c
out/DiskRepair: $(DISKREPAIR)
	m68k-amigaos-gcc -m68000 -Os -fbbb=- -noixemul -fomit-frame-pointer -fno-auto-inc-dec -fno-ivopts -Wall -Wno-pointer-sign -Wno-parentheses -Wno-format -Wno-misleading-indentation -s -o $@ $<

# puts files in one piece (docs/diskdefrag.md); DiskDefragT writes a log of everything it writes and can scatter a disk, for tests/defragtest.py
out/DiskDefrag out/DiskDefragT: src/diskdefrag/diskdefrag.c src/diskdefrag/others.c $(DISKREPAIR)
	m68k-amigaos-gcc $(if $(filter %T,$@),-DTEST) -m68000 -Os -fbbb=- -noixemul -fomit-frame-pointer -fno-auto-inc-dec -fno-ivopts -Wall -Wno-pointer-sign -Wno-parentheses -Wno-format -Wno-misleading-indentation -Wno-unused-function -s -o $@ $<

# partitions and formats hard drives (docs/disksetup.md): AmiPart by John Hertell with our changes (third_party/amipart), and
# our own start, memory calls and Install in src/disksetup; no C library.  out/ds/NAME.s is for tools/regcheck.py and halfcheck.py
# -fbbb=-: this compiler's own late optimizer made a wrong address of (a2) after (a2)+ in devices.c, with all the flags against it
DSF = -m68000 -Os -fbbb=- -noixemul -fomit-frame-pointer -fno-auto-inc-dec -fno-ivopts -fno-tree-loop-distribute-patterns -fno-strict-aliasing -DNO_INLINE_STDARG -Wall -Wno-pointer-sign -Wno-unused-function -Wno-maybe-uninitialized -Wno-format -Wno-incompatible-pointer-types -Ithird_party/amipart/src -Isrc/disksetup
DSC = $(wildcard src/disksetup/*.c third_party/amipart/src/*.c)
DSO = $(patsubst %.c,out/ds/%.o,$(notdir $(DSC)))
vpath %.c src/disksetup third_party/amipart/src
$(DSO): out/ds/%.o: %.c $(wildcard src/disksetup/*.h third_party/amipart/src/*.h)
	@mkdir -p out/ds
	m68k-amigaos-gcc $(DSF) -c -o $@ $<
$(DSO:.o=.s): out/ds/%.s: %.c out/ds/%.o
	m68k-amigaos-gcc $(DSF) -w -S -o $@ $<
out/DiskSetup: src/disksetup/start.S src/disksetup/math.S $(DSO)
	m68k-amigaos-gcc -m68000 -noixemul -nostdlib -s -o $@ $^

# a public screen of a chosen height, for tests/setupwin.py
out/pubscr out/setspb out/fsread out/fsfrag: out/%: tests/%.c
	m68k-amigaos-gcc -m68000 -O1 -noixemul -fno-auto-inc-dec -fno-ivopts -Wall -Wno-pointer-sign -Wno-parentheses -Wno-misleading-indentation -s -o $@ $<
out/partio: tests/partio.c $(DISKREPAIR)
	$(CC) -m68000 -O1 -noixemul -fno-auto-inc-dec -fno-ivopts -Wno-pointer-sign -s -o $@ $<

# a drive with chosen commands for more than 4 GB, for tests/bigtest.py
out/bigdrive.device: tests/bigdrive.c
	m68k-amigaos-gcc -m68020 -O1 -noixemul -fomit-frame-pointer -fno-toplevel-reorder -fno-auto-inc-dec -fno-ivopts -Wall -Wno-pointer-sign -Wno-parentheses -nostartfiles -nostdlib -s -o $@ $<
out/bigcount: tests/bigcount.c
	m68k-amigaos-gcc -O1 -noixemul -Wall -Wno-pointer-sign -Wno-format -s -o $@ $<

# dos.library: begun. text.c is done, dospatch puts it into a running 3.1 (tests/dostest.py)
DOSF = -msmall-code $(filter-out -nostdlib -s,$(MODFLAGS)) -fno-strict-aliasing -Wno-misleading-indentation -Wno-parentheses -fno-ivopts -m68000
out/dos_%.o: src/dos/%.c src/dos/dos.h
	$(CC) $(DOSF) $(WBSMALL) -c -o $@ $<
out/fscmp: tests/fscmp.c
	$(CC) $(CLIFLAGS) -w -o $@ $<
out/doscmp: tests/doscmp.c
	$(CC) $(CLIFLAGS) -w -o $@ $<
out/dosvec: tests/dosvec.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -o $@ $<
out/dossys: tests/dossys.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -o $@ $<
out/dosfile: tests/dosfile.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -Wno-unused-value -o $@ $<
out/dosname: tests/dosname.c tests/dosfile.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -Wno-unused-value -Wno-unused-function -o $@ $<
out/dosmatch: tests/dosmatch.c tests/dosfile.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -Wno-unused-value -Wno-unused-function -o $@ $<
out/dosload: tests/dosload.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -Wno-unused-value -o $@ $<
out/taskproc: tests/taskproc.c
	$(CC) -O1 -noixemul -w -o $@ $<
out/dosproc: tests/dosproc.c
	$(CC) $(CLIFLAGS) -Wno-misleading-indentation -Wno-unused-value -o $@ $<
out/dosours: tests/doscmp.c tests/ours.h tests/dostext.c src/dos/text.c src/dos/dos.h
	$(CC) $(CLIFLAGS) -w -DOURS -o $@ tests/doscmp.c tests/dostext.c src/dos/text.c
DOSO = text proc file buffer var assign load run match cliinit sys kernel
out/dos.mod: src/dos/entry.S src/dos/glue.S src/dos/start.c src/dos/end.S src/dos/dos.h $(DOSO:%=out/dos_%.o)
	$(CC) $(DOSF) -nostdlib -s -o $@ src/dos/entry.S src/dos/glue.S $(DOSO:%=out/dos_%.o) src/dos/start.c src/dos/end.S
out/dospatch: tests/dospatch.c src/dos/start.c src/dos/glue.S out/dos_text.o out/dos_proc.o out/dos_file.o out/dos_buffer.o out/dos_var.o out/dos_assign.o out/dos_load.o out/dos_run.o out/dos_match.o out/dos_cliinit.o out/dos_sys.o out/dos_kernel.o
	$(CC) $(CLIFLAGS) -DPATCH -Wno-misleading-indentation -o $@ $^
