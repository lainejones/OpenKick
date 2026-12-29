# SPDX-License-Identifier: MPL-2.0
# The ROM maker's and the ROM tool's Amiga programs, under WSL: "make" gives out/RomMaker and out/RomTool, "make test" the same without the window, for the tests on the PC.
# OpenKick's modules come from the Makefile above this one.
CC = m68k-amigaos-gcc
CLIFLAGS = -O2 -Wno-format -noixemul -Wall -Wno-pointer-sign -fomit-frame-pointer -s
SRC = $(addprefix amiga/, main.c gui.c build.c output.c recipe.c code.c pack.c m68klen.c hash.c text.c sys.c)

TOOL = $(addprefix amiga/, toolmain.c toolgui.c split.c edit.c code.c hash.c text.c sys.c)

all: out/RomMaker out/RomTool
test: out/rommaker-pc out/romtool-pc

out/romtab.h: mkromtab.py rommaker.py ../tools/kickroms.py
	mkdir -p out
	python3 mkromtab.py $@
out/RomMaker: $(SRC) amiga/rm.h out/romtab.h
	$(CC) -m68000 $(CLIFLAGS) -Iout -o $@ $(SRC)
out/rommaker-pc: $(SRC) amiga/rm.h out/romtab.h
	cc -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wno-pointer-sign -Iout -o $@ $(filter-out amiga/gui.c, $(SRC))

# the ROM tool
out/modtab.h: mkmodtab.py modtable.json
	mkdir -p out
	python3 mkmodtab.py $@
out/RomTool: $(TOOL) amiga/rt.h amiga/rm.h out/modtab.h
	$(CC) -m68000 $(CLIFLAGS) -DROMTOOL -Iout -o $@ $(TOOL)
out/romtool-pc: $(filter-out amiga/toolgui.c, $(TOOL)) amiga/rt.h amiga/rm.h out/modtab.h
	cc -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-sanitize=alignment -Wall -Wno-pointer-sign -DROMTOOL -Iout -o $@ $(filter-out amiga/toolgui.c, $(TOOL))

.PHONY: all test
