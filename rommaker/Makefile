# SPDX-License-Identifier: MPL-2.0
# The ROM maker's Amiga program, under WSL: "make" gives out/RomMaker, "make test" the same without the window, for the tests on the PC.
# OpenKick's modules come from the Makefile above this one.
CC = m68k-amigaos-gcc
CLIFLAGS = -O2 -Wno-format -noixemul -Wall -Wno-pointer-sign -fomit-frame-pointer -s
SRC = $(addprefix amiga/, main.c gui.c build.c output.c recipe.c code.c pack.c m68klen.c hash.c text.c sys.c)

all: out/RomMaker
test: out/rommaker-pc

out/romtab.h: mkromtab.py rommaker.py ../tools/kickroms.py
	mkdir -p out
	python3 mkromtab.py $@
out/RomMaker: $(SRC) amiga/rm.h out/romtab.h
	$(CC) -m68000 $(CLIFLAGS) -Iout -o $@ $(SRC)
out/rommaker-pc: $(SRC) amiga/rm.h out/romtab.h
	cc -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wno-pointer-sign -Iout -o $@ $(filter-out amiga/gui.c, $(SRC))

.PHONY: all test
