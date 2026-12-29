/* SPDX-License-Identifier: MPL-2.0 */
/* m68klen.c - how many words an instruction has, and what a 68060 lacks: tools/m68klen.py and check060.py in C (../tests/romamitest.py compares them) */
#include "rm.h"

#define BAD (-100)

static int word(const U8 *code, int n, int i)           /* behind the end: 0 */
{
	return 2 * i + 1 < n ? (int)be16(code + 2 * i) : 0;
}
#define W(i) word(code, n, (i))

/* extension words of an effective address whose own words begin at i */
static int ea(const U8 *code, int n, int i, int mode, int reg, int imm)
{
	static const U8 more[4] = {0, 0, 1, 2};
	int x;

	if (mode < 5)
		return 0;
	if (mode == 5 || (mode == 7 && (reg == 0 || reg == 2)))
		return 1;
	if (mode == 7 && reg == 1)
		return 2;
	if (mode == 7 && reg == 4)
		return imm;
	if (mode == 7 && reg != 3)
		return BAD;
	x = W(i);
	return x & 0x100 ? 1 + more[x >> 4 & 3] + more[x & 3] : 1;
}

static int len(const U8 *code, int n, int i)
{
	int op = W(i), mode = op >> 3 & 7, reg = op & 7, size = op >> 6 & 3, line = op >> 12, imm = size == 2 ? 2 : 1, k, m, r, x;
#define E(skip, im) ((skip) + ea(code, n, i + (skip), mode, reg, (im)))

	switch (line) {
	case 0:
		if (op & 0x100)
			return mode == 1 ? 2 : E(1, 1);
		k = op >> 9 & 7;
		if (k == 4)
			return E(2, 1);
		if (size == 3) {
			if (op == 0x0CFC || op == 0x0EFC)
				return 3;
			return k == 3 && mode < 2 ? 1 : E(2, 1);
		}
		if (k == 7)
			return E(2, 1);
		if (mode == 7 && reg == 4)
			return (k == 0 || k == 1 || k == 5) && size < 2 ? 2 : BAD;
		return E(1 + imm, 1);
	case 1: case 2: case 3:
		k = E(1, line == 2 ? 2 : 1);
		m = op >> 6 & 7;
		r = op >> 9 & 7;
		if (k < 0 || (m == 7 && r > 1))
			return BAD;
		return k + ea(code, n, i + k, m, r, 1);
	case 4:
		if (op == 0x4AFC)
			return 1;
		if ((op & 0x1C0) == 0x1C0 && (op & 0xE38) != 0x800)
			return E(1, 1);                                 /* lea */
		if (op & 0x100) {
			if ((op & 0xFFF8) == 0x49C0)
				return 1;
			return op & 0x40 ? BAD : E(1, op & 0x80 ? 1 : 2);       /* chk */
		}
		if ((op & 0xF80) == 0xE00 || (op & 0xF80) == 0xE80) {
			if (op >= 0x4E80)
				return E(1, 1);                         /* jsr jmp */
			if (op < 0x4E40 || op == 0x4E78 || op == 0x4E79 || op >= 0x4E7C)
				return BAD;
			return (op & 0xFFF8) == 0x4E50 || op == 0x4E72 || op == 0x4E74 || op == 0x4E7A || op == 0x4E7B ? 2 : 1;
		}
		if ((op & 0xFFF8) == 0x4808)
			return 3;                                       /* link.l */
		if ((op & 0xFB80) == 0x4880)
			return mode == 0 && !(op & 0x400) ? 1 : E(2, 1);        /* ext movem */
		if ((op & 0xFF80) == 0x4C00)
			return E(2, 2);                                 /* mul div .l */
		return E(1, imm);
	case 5:
		if (size == 3) {
			if (mode == 1)
				return 2;
			if (mode == 7 && reg > 1)
				return reg == 2 ? 2 : reg == 3 ? 3 : 1;
		}
		return E(1, 1);
	case 6:
		return (op & 0xFF) == 0 ? 2 : (op & 0xFF) == 0xFF ? 3 : 1;
	case 7:
		return op & 0x100 ? BAD : 1;
	case 10:
		return BAD;
	case 14:
		return size == 3 ? op & 0x800 ? E(2, 1) : E(1, 1) : 1;
	case 15:
		if ((op & 0xE00) == 0x200) {                            /* FPU */
			static const U8 fimm[8] = {2, 2, 6, 6, 1, 4, 1, 1};

			k = op >> 6 & 7;
			if (k == 0) {
				x = W(i + 1);
				return E(2, (x & 0xE000) == 0x4000 ? fimm[x >> 10 & 7] : 2);
			}
			if (k == 1) {
				if (mode == 1)
					return 3;
				if (mode == 7 && reg >= 2 && reg <= 4)
					return reg == 2 ? 3 : reg == 3 ? 4 : 2;
				return E(2, 1);
			}
			return k < 4 ? k : k < 6 ? E(1, 1) : BAD;
		}
		if ((op & 0xFE0) == 0x600)
			return 3;                                       /* move16 */
		if ((op & 0xFF8) == 0x620)
			return 2;
		if (op == 0xF800)
			return 3;                                       /* lpstop */
		if ((op & 0xE00) == 0x400)
			return 1;                                       /* cinv cpush pflush */
		return (op & 0xFC0) == 0 ? E(2, 1) : BAD;               /* 68030 MMU */
	}
	k = op >> 6 & 7;                                                /* 8 9 B C D */
	if (k == 3 || k == 7)
		return E(1, k == 7 && line != 8 && line != 12 ? 2 : 1);
	if (k > 3 && mode < 2)
		return line == 8 && (k == 5 || k == 6) ? 2 : 1;
	return E(1, imm);
}

int m68k_len(const U8 *code, int n, int at)
{
	int k = len(code, n, at / 2);

	return k < 1 ? 1 : k;
}

/* only what gcc writes, not movep, chk2 and cmp2: those are a table or a string */
const char *m68k_bad(const U8 *code, int n, int at, int words)
{
	int op = be16(code + at), x = word(code, n, at / 2 + 1);

	if (words > 1 && (op & 0xFF80) == 0x4C00 && (x & 0x87F8) == 0x0400 && (op & 0x38) != 8)
		return op & 0x40 ? "div.l, 64 bit dividend" : "mul.l, 64 bit product";
	if ((op == 0x0CFC || op == 0x0EFC) && words > 2 && !((x | word(code, n, at / 2 + 2)) & 0x0E38))      /* bits that are 0 in a real one */
		return "cas2";
	return 0;
}
