| SPDX-License-Identifier: MPL-2.0
| mathieeedoubtrans.library for OpenKick: roots, angles, powers and logarithms in IEEE double precision, with integers only. docs/doubtrans.md
| Assembled twice: for every 68000, and with CPU=20 for the long multiplications of a 68020, 68030 or 68040.
| Inside a number is: d0:d1 the mantissa, 0.5 to 1 with 64 bits; F_E the exponent; F_S the sign, 0 or -1. The frame is at a4. mul64 and its like leave d2:d3, a1 to a3 and a5 alone.
	.text
	.equ	F_E, 0
	.equ	F_S, 2
	.equ	F_RS, 4				| sign of what the reduction leaves
	.equ	F_N, 6				| how many times pi / 2 or ln 2
	.equ	F_R, 8
	.equ	F_X, 16
	.equ	F_O, 28				| 9 words
	.equ	F_B, 48
	.equ	F_Q, 56
	.equ	F_Y, 64
	.equ	F_YE, 72
	.equ	F_INV, 74
	.equ	F_XM, 76
	.equ	F_XE, 84
	.equ	F_NEG, 86
	.equ	F_L, 88				| 96 bits
	.equ	F_LE, 100
	.equ	F_LS, 102
	.equ	F_PTR, 104
	.equ	F_A, 108			| both arguments
	.equ	F_BIG, 124			| 160 bits and more
	.equ	F_SIZE, 160

#if CPU == 20
#define VECTORS	_dtr20
	.chip	68020
#else
#define VECTORS	_dtr0
#endif
#include "const.S"

	.globl	VECTORS
	.even
VECTORS: .long	atan, sin, cos, tan, sincos, sinh, cosh, tanh, exp, log, pow, sqrt, tieee, fieee, asin, acos, log10

| ---- multiplying and dividing

#if CPU == 20
| d0:d1 = d0:d1 * d2:d3, the upper half, at most 3 units too small
mul48:
mul64:	move.l	d1,d5
	mulu.l	d2,d6:d5
	move.l	d0,d7
	mulu.l	d3,d4:d7
	mulu.l	d2,d1:d0
	add.l	d7,d5
	addx.l	d4,d0
	moveq	#0,d7
	addx.l	d7,d1
	add.l	d6,d0
	addx.l	d7,d1
	exg	d0,d1
	rts
mul32:	mulu.l	d2,d4:d0
	move.l	d4,d0
	rts
| d0:d1 = d0:d1 * d2.w, the upper 64 of 80 bits
mul16:	swap	d2
	clr.w	d2
	moveq	#0,d3
	bra	mul64
| d0:d1 = d0:d1 * d2.w, the lower 64 bits
mullow:	and.l	#0xffff,d2
	mulu.l	d2,d0
	mulu.l	d2,d4:d1
	add.l	d4,d0
	rts
#else
| d0:d1 = d0:d1 * d2:d3, the upper half, at most 8 units too small: 10 of the 16 products. mul48: d0 has 16 bits
mul64:	move.w	d0,d5
	mulu.w	d2,d5				| a2 b2
	swap	d3
	move.w	d0,d7
	mulu.w	d3,d7				| a2 b1, the upper half
	clr.w	d7
	swap	d7
	move.l	d7,a0
	swap	d2
	move.w	d1,d7
	mulu.w	d2,d7				| a0 b3
	clr.w	d7
	swap	d7
	add.l	d7,a0
	move.w	d0,d6
	mulu.w	d2,d6				| a2 b3
	swap	d0
	move.w	d0,d4
	mulu.w	d2,d4				| a3 b3
	move.w	d0,d7
	mulu.w	d3,d7				| a3 b1
	add.l	d7,d5
	bcc.s	1f
	addq.l	#1,d4
1:	swap	d3
	move.w	d0,d7
	mulu.w	d3,d7				| a3 b0
	clr.w	d7
	swap	d7
	add.l	d7,a0
	swap	d1
	move.w	d1,d7
	mulu.w	d2,d7				| a1 b3
	add.l	d7,d5
	bcc.s	1f
	addq.l	#1,d4
1:	swap	d2
	mulu.w	d2,d1				| a1 b2
	clr.w	d1
	swap	d1
	add.l	a0,d1
	add.l	d1,d5
	bcc.s	1f
	addq.l	#1,d4
1:	mulu.w	d2,d0				| a3 b2
	add.l	d6,d0
	moveq	#0,d6
	addx.w	d6,d6
	swap	d6
	swap	d0
	move.w	d0,d6
	clr.w	d0
	add.l	d0,d5
	addx.l	d6,d4
	move.l	d4,d0
	move.l	d5,d1
	rts
mul48:	move.w	d0,d5
	mulu.w	d2,d5				| a2 b2
	swap	d3
	move.w	d0,d7
	mulu.w	d3,d7				| a2 b1
	swap	d3
	clr.w	d7
	swap	d7
	move.l	d7,a0
	swap	d2
	move.w	d1,d7
	mulu.w	d2,d7				| a0 b3
	clr.w	d7
	swap	d7
	add.l	d7,a0
	mulu.w	d2,d0				| a2 b3
	moveq	#0,d6
	swap	d1
	move.w	d1,d7
	mulu.w	d2,d7				| a1 b3
	swap	d2
	add.l	d7,d5
	addx.l	d6,d6
	mulu.w	d2,d1				| a1 b2
	clr.w	d1
	swap	d1
	add.l	a0,d1
	add.l	d5,d1
	moveq	#0,d5
	addx.l	d5,d6
	swap	d0
	move.w	d0,d5
	clr.w	d0
	add.l	d0,d1
	addx.l	d5,d6
	move.l	d6,d0
	rts
| d0 = d0 * d2, the upper half
mul32:	move.w	d0,d5
	mulu.w	d2,d5
	clr.w	d5
	swap	d5
	move.l	d0,d4
	swap	d4
	move.w	d4,d6
	mulu.w	d2,d6				| a1 b0
	swap	d2
	mulu.w	d2,d0				| a0 b1
	mulu.w	d2,d4				| a1 b1
	swap	d2
	clr.w	d0
	swap	d0
	clr.w	d6
	swap	d6
	add.l	d6,d0
	add.l	d4,d0
	rts
| d0:d1 = d0:d1 * d2.w, the upper 64 of 80 bits
mul16:	move.w	d1,d4
	mulu.w	d2,d4				| a0
	clr.w	d4
	swap	d4
	swap	d1
	mulu.w	d2,d1				| a1
	add.l	d4,d1
	move.w	d0,d5
	mulu.w	d2,d5				| a2
	swap	d0
	mulu.w	d2,d0				| a3
	moveq	#0,d4
	swap	d5
	move.w	d5,d4
	clr.w	d5
	add.l	d5,d1
	addx.l	d4,d0
	rts
| d0:d1 = d0:d1 * d2.w, the lower 64 bits
mullow:	move.w	d1,d4
	mulu.w	d2,d4				| a0
	swap	d1
	move.w	d1,d5
	mulu.w	d2,d5				| a1
	move.w	d0,d6
	mulu.w	d2,d6				| a2
	swap	d0
	mulu.w	d2,d0				| a3
	swap	d0
	clr.w	d0
	moveq	#0,d1
	swap	d5
	move.w	d5,d1
	clr.w	d5
	add.l	d5,d4
	addx.l	d1,d6
	add.l	d6,d0
	move.l	d4,d1
	rts
#endif

| d0:d1 = d0:d1 >> d4.w; d4 to d6 are lost
shr64:	cmp.w	#32,d4
	bcs.s	1f
	cmp.w	#64,d4
	bcc.s	3f
	move.l	d0,d1
	moveq	#0,d0
	sub.w	#32,d4
1:	cmp.w	#16,d4
	bcs.s	2f
	move.w	d0,d1
	swap	d1
	clr.w	d0
	swap	d0
	sub.w	#16,d4
2:	moveq	#-1,d5
	lsr.l	d4,d5
	lsr.l	d4,d1
	ror.l	d4,d0
	move.l	d0,d6
	and.l	d5,d0
	eor.l	d0,d6
	or.l	d6,d1
	rts
3:	moveq	#0,d0
	moveq	#0,d1
	rts

| d0:d1 with its top bit up, F_E as it should be; Z: it is 0. d4 is lost
norm:	tst.l	d0
	bmi.s	5f
	bne.s	1f
	move.l	d1,d0
	beq.s	5f
	moveq	#0,d1
	sub.w	#32,(a4)
	tst.l	d0
	bmi.s	5f
1:	moveq	#0,d4
	cmp.l	#0x10000,d0
	bcc.s	2f
	swap	d0
	swap	d1
	move.w	d1,d0
	clr.w	d1
	moveq	#-16,d4
	tst.l	d0
	bmi.s	4f
2:	cmp.l	#0x1000000,d0
	bcc.s	3f
	lsl.l	#8,d0
	rol.l	#8,d1
	move.b	d1,d0
	clr.b	d1
	subq.w	#8,d4
	tst.l	d0
	bmi.s	4f
3:	subq.w	#1,d4
	add.l	d1,d1
	addx.l	d0,d0
	bpl.s	3b
4:	add.w	d4,(a4)
	tst.l	d0
5:	rts

| d0:d1 = d0:d1 / d2:d3, both with their top bit up; F_E, the difference of the exponents, is set right. A few units off
div64:	cmp.l	d2,d0
	bcs.s	2f
	bne.s	1f
	cmp.l	d3,d1
	bcs.s	2f
1:	lsr.l	#1,d0
	roxr.l	#1,d1
	addq.w	#1,(a4)
2:
#if CPU == 20
	cmp.l	d2,d0
	bcc.s	5f
	divu.l	d2,d0:d1
	move.l	d1,d4
	mulu.l	d3,d6:d1
	neg.l	d1
	subx.l	d6,d0
	bcc.s	4f
3:	subq.l	#1,d4
	add.l	d3,d1
	addx.l	d2,d0
	bcc.s	3b
4:	cmp.l	d2,d0
	bcc.s	6f
	divu.l	d2,d0:d1
	move.l	d1,d5
	mulu.l	d3,d6:d1			| the last digit may be 2 too large
	sub.l	d6,d0
	bcc.s	7f
	subq.l	#1,d5
	bra.s	7f
5:	move.l	d2,d7
	move.l	d3,d5
	moveq	#32,d6
	bsr	bits
	bra.s	4b
6:	moveq	#-1,d5
7:	move.l	d4,d0
	move.l	d5,d1
	rts
#else
	.macro	DIGIT	n
	move.l	d0,d4
	divu.w	d2,d4
	bvs.s	7f
	swap	d1
	move.l	d4,d0
	move.w	d1,d0
	clr.w	d1
	move.w	d4,F_Q+\n(a4)
	move.w	d4,d7
	mulu.w	d3,d7
	move.w	d4,d5
	mulu.w	F_B+6(a4),d5
	mulu.w	F_B+4(a4),d4
	moveq	#0,d6
	swap	d4
	move.w	d4,d6
	clr.w	d4
	add.l	d4,d5
	addx.l	d6,d7
	sub.l	d5,d1
	subx.l	d7,d0
	bcc.s	8f
	movem.l	F_B(a4),d4-d5
6:	subq.w	#1,F_Q+\n(a4)
	add.l	d5,d1
	addx.l	d4,d0
	bcc.s	6b
	bra.s	8f
7:	move.l	F_B(a4),d7
	move.l	F_B+4(a4),d5
	moveq	#16,d6
	bsr	bits
	move.w	d4,F_Q+\n(a4)
8:
	.endm
	movem.l	d2-d3,F_B(a4)
	move.l	d2,d3				| d3.w the second digit
	swap	d2				| d2.w the first
	DIGIT	0
	DIGIT	2
	DIGIT	4
	divu.w	d2,d0
	bvc.s	9f
	moveq	#-1,d0
9:	move.w	d0,d7				| at most 2 too large
	swap	d0
	move.w	d7,d5
	mulu.w	d3,d5
	swap	d1
	move.w	d1,d0
	sub.l	d5,d0
	bcc.s	1f
	subq.w	#1,d7
1:	move.l	F_Q(a4),d0
	move.w	F_Q+4(a4),d1
	swap	d1
	move.w	d7,d1
	rts
#endif
| d6 bits of the quotient one by one, where a division would overflow: d4 = the bits; d0:d1 the rest, d7:d5 what to divide by
bits:	moveq	#0,d4
	bra.s	4f
1:	add.l	d4,d4
	add.l	d1,d1
	addx.l	d0,d0
	bcs.s	2f
	cmp.l	d7,d0
	bcs.s	4f
	bne.s	2f
	cmp.l	d5,d1
	bcs.s	4f
2:	sub.l	d5,d1
	subx.l	d7,d0
	addq.l	#1,d4
4:	dbra	d6,1b
	rts

| d0 = the root of d0, 0.25 to 1; within a few units of 2 ^ -32. d1 to d3 are lost
root32:	move.l	d0,d2				| 16 bits: a straight line, then three times (r + a / r) / 2
	swap	d2
	lsr.w	#1,d2
	add.w	#0x7000,d2			| a / 2 + 0.44
	moveq	#2,d3
2:	move.l	d0,d1
	lsr.l	#1,d1
	divu.w	d2,d1
	lsr.w	#1,d2
	add.w	d1,d2
	bcc.s	3f
	moveq	#-1,d2
3:	dbra	d3,2b
	move.w	d2,d3				| 16 bits; the rest / 2 r
	mulu.w	d3,d3
	sub.l	d3,d0
	bcs.s	4f
	bsr.s	6f
	add.l	d2,d0
	bcc.s	5f
	moveq	#-1,d0
5:	rts
4:	neg.l	d0
	bsr.s	6f
	sub.l	d2,d0
	neg.l	d0
	rts
6:	lsl.l	#7,d0
	lsl.l	#7,d0
	divu.w	d2,d0
	swap	d2
	clr.w	d2
	and.l	#0xffff,d0
	add.l	d0,d0
	rts

| d0:d1 = the root of d0:d1, 0.25 to 1; within 2 ^ -59
root64:	movem.l	d0-d1,F_X(a4)
	bsr	root32
	move.l	d0,d2
	move.l	d2,F_R(a4)
	movem.l	F_X(a4),d0-d1
	lsr.l	#1,d0
	roxr.l	#1,d1
#if CPU == 20
	divu.l	d2,d0:d1
	move.l	d1,d4
	moveq	#0,d1
	divu.l	d2,d0:d1
	move.l	d4,d0
#else
	move.l	d2,d3
	swap	d2				| two digits of 16 bits each time, by 32 bits
	bsr.s	1f
	move.w	d4,F_Q(a4)
	bsr.s	1f
	move.w	d4,F_Q+2(a4)
	bsr.s	1f
	move.w	d4,F_Q+4(a4)
	bsr.s	1f
	move.w	d4,F_Q+6(a4)
	movem.l	F_Q(a4),d0-d1
#endif
	move.l	F_R(a4),d2
	lsr.l	#1,d2
	bcc.s	8f
	add.l	#0x80000000,d1
	bcc.s	8f
	addq.l	#1,d0
8:	add.l	d2,d0
	bcc.s	9f
	moveq	#-1,d0
	moveq	#-1,d1
9:	rts
#if CPU != 20
1:	move.l	d0,d4				| d4.w = the next 16 bits of d0:d1 / d3, d0:d1 the rest; d2.w is the upper half of d3
	divu.w	d2,d4
	bvs.s	4f
	swap	d1
	move.l	d4,d0
	move.w	d1,d0
	clr.w	d1
	move.w	d4,d5
	mulu.w	d3,d5
	sub.l	d5,d0
	bcc.s	3f
2:	subq.w	#1,d4
	add.l	d3,d0
	bcc.s	2b
3:	rts
4:	move.l	d3,d7
	moveq	#0,d5
	moveq	#16,d6
	bra	bits
#endif

| ---- in and out

	.macro	ENTER
	movem.l	d2-d7/a2-a5,-(sp)
	lea	-F_SIZE(sp),sp
	move.l	sp,a4
	bsr	open
	.endm
	.macro	LEAVE
	lea	F_SIZE(sp),sp
	movem.l	(sp)+,d2-d7/a2-a5
	tst.l	d0
	rts
	.endm

| the double in d0:d1 taken apart. Z: an ordinary number; else d7 = 1 it is 0, 2 infinite, 3 no number. d6 is lost
open:	move.l	d0,d7
	swap	d7
	move.w	d7,d6
	ext.l	d6
	swap	d6
	move.w	d6,F_S(a4)
	lsr.w	#4,d7
	and.w	#0x7ff,d7
	beq.s	3f
	cmp.w	#0x7ff,d7
	beq.s	5f
	sub.w	#1022,d7
	move.w	d7,(a4)
	and.l	#0xfffff,d0
	bset	#20,d0
	swap	d0				| 11 to the left
	ror.l	#5,d0
	swap	d1
	ror.l	#5,d1
	move.w	d1,d7
	and.w	#0x7ff,d7
	eor.w	d7,d1
	or.w	d7,d0
	moveq	#0,d7
	rts
3:	add.l	d0,d0
	lsr.l	#1,d0
	move.l	d0,d7
	or.l	d1,d7
	beq.s	4f
	move.w	#-1021+11,(a4)			| very small
	bsr	norm
	moveq	#0,d7
	rts
4:	moveq	#1,d7
	rts
5:	moveq	#2,d7
	move.l	d0,d6
	and.l	#0xfffff,d6
	or.l	d1,d6
	beq.s	6f
	moveq	#3,d7
6:	tst.l	d7
	rts

| the mantissa d0:d1 with F_E and F_S as a double, rounded
mkd:	move.w	(a4),d4
	add.w	#1022-1,d4
	rol.l	#5,d0				| 11 to the right
	swap	d0
	rol.l	#5,d1
	swap	d1
	move.l	#0x1fffff,d6
	move.l	d0,d7
	and.l	d6,d0
	eor.l	d0,d7
	move.l	d1,d5
	and.l	d6,d1
	eor.l	d1,d5
	or.l	d7,d1
	cmp.w	#0x7fe,d4
	bcc.s	5f
1:	lsl.w	#4,d4
	swap	d4
	clr.w	d4
	add.l	d4,d0
	add.l	d5,d5
	bcc.s	3f
	bne.s	2f
	btst	#0,d1
	beq.s	3f
2:	addq.l	#1,d1
	bcc.s	3f
	addq.l	#1,d0
3:	tst.w	F_S(a4)
	bpl.s	4f
	bset	#31,d0
4:	rts
5:	tst.w	d4
	bpl.s	7f
	neg.w	d4				| below 2 ^ -1022
	cmp.w	#56,d4
	bcs.s	6f
	moveq	#56,d4
6:	subq.w	#1,d4
	bcs.s	8f
	lsr.l	#1,d0
	roxr.l	#1,d1
	roxr.l	#1,d5
	bcc.s	6b
	bset	#0,d5
	bra.s	6b
8:	moveq	#0,d4
	bra.s	1b
7:	bsr.s	inf0
	bra.s	3b
inf0:	move.l	#0x7ff00000,d0
	moveq	#0,d1
	rts

finish:	bsr	mkd
leave:	LEAVE
| answers for special arguments
retnan:	bset	#19,d0				| what is no number stays what it is
	bra.s	leave
nan:	move.l	#0x7fffffff,d0
	moveq	#-1,d1
	bra.s	leave
zero:	moveq	#0,d0				| with the sign F_S
	bra.s	1f
one:	move.l	#0x3ff00000,d0
	bra.s	1f
infinite: move.l #0x7ff00000,d0
1:	moveq	#0,d1
	tst.w	F_S(a4)
	bpl	leave
	bset	#31,d0
	bra	leave
plusone: clr.w	F_S(a4)
	bra	one
pluszero: clr.w	F_S(a4)
	bra	zero
plusinf: clr.w	F_S(a4)
	bra	infinite

| ---- double and single

tieee:	movem.l	d2-d4,-(sp)
	move.l	d0,d3
	move.l	d0,d2
	swap	d2
	lsr.w	#4,d2
	and.l	#0x7ff,d2
	and.l	#0xfffff,d0
	cmp.w	#0x7ff,d2
	beq.s	7f
	lsl.l	#3,d0				| 3 to the left
	rol.l	#3,d1
	moveq	#7,d4
	and.l	d1,d4
	or.l	d4,d0
	eor.l	d4,d1
	sub.w	#1023-127,d2
	ble.s	4f
	cmp.w	#255,d2
	bge.s	8f
	swap	d2
	lsl.l	#7,d2
	add.l	d2,d0
1:	add.l	d1,d1
	bcc.s	3f
	bne.s	2f
	btst	#0,d0
	beq.s	3f
2:	addq.l	#1,d0
3:	tst.l	d3
	bpl.s	31f
	bset	#31,d0
31:	movem.l	(sp)+,d2-d4
	tst.l	d0
	rts
4:	bset	#23,d0				| very small
	cmp.w	#-25,d2
	bgt.s	5f
	moveq	#-25,d2
5:	lsr.l	#1,d0
	roxr.l	#1,d1
	bcc.s	6f
	bset	#0,d1
6:	addq.w	#1,d2
	ble.s	5b
	bra.s	1b
7:	or.l	d1,d0
	beq.s	8f
	move.l	#0x7fffffff,d0
	bra.s	3b
8:	move.l	#0x7f800000,d0
	bra.s	3b

fieee:	movem.l	d2-d3,-(sp)
	move.l	d0,d3
	add.l	d0,d0
	beq.s	4f
	move.l	#1023-127,d2
	cmp.l	#0x1000000,d0
	bcs.s	3f
	cmp.l	#0xff000000,d0
	bcs.s	1f
	add.w	#1024-128,d2
	move.l	d0,d1
	lsl.l	#8,d1
	beq.s	1f
	bset	#23,d0				| no number, the quiet kind
1:	ror.l	#4,d0				| 3 to the right, with the 1 from doubling
	move.l	d0,d1
	and.l	#0x0fffffff,d0
	eor.l	d0,d1
	swap	d2
	lsl.l	#4,d2
	add.l	d2,d0
2:	tst.l	d3
	bpl.s	21f
	bset	#31,d0
21:	movem.l	(sp)+,d2-d3
	tst.l	d0
	rts
3:	addq.w	#1,d2				| very small
31:	subq.w	#1,d2
	add.l	d0,d0
	cmp.l	#0x1000000,d0
	bcs.s	31b
	and.l	#0xffffff,d0
	bra.s	1b
4:	moveq	#0,d1
	bra.s	2b

| ---- angles: from |x| to what is left of it after so many times pi / 2 (F_N), at most pi / 4, sign F_RS

arg:	clr.l	F_RS(a4)			| and F_N
	move.w	(a4),d7
	bmi.s	9f
	bne.s	1f
	cmp.l	#PIQ_H,d0
	bcs.s	9f
1:	cmp.w	#16,d7
	bgt	big
	lea	c_pi2(pc),a1
	bra.s	reduce
9:	rts

| d0:d1 less F_N times the constant at a1, exactly: 144 bits. 0.5 <= the number < 2 ^ 16
reduce:	moveq	#16,d4
	sub.w	(a4),d4
	moveq	#-1,d6
	lsr.l	d4,d6
	ror.l	d4,d0
	ror.l	d4,d1
	move.l	d1,d2
	and.l	d6,d1
	eor.l	d1,d2				| the last 32 bits
	move.l	d0,d3
	and.l	d6,d0
	eor.l	d0,d3
	or.l	d3,d1
	movem.l	d0-d2,F_X(a4)
	move.w	18(a1),d4			| how many times?
	move.w	d0,d7
	mulu.w	d4,d7
	clr.w	d7
	swap	d7
	swap	d0
	mulu.w	d0,d4
	add.l	d4,d7
	mulu.w	20(a1),d0
	clr.w	d0
	swap	d0
	add.l	d0,d7
	tst.w	22(a1)
	beq.s	1f
	add.l	d7,d7
1:	add.l	#0x8000,d7
	swap	d7
	move.w	d7,F_N(a4)
	move.w	d7,d4
	mulu.w	(a1)+,d4
	move.w	d4,F_O(a4)
	move.w	d7,d0
	mulu.w	(a1)+,d0
	move.w	d7,d4
	mulu.w	(a1)+,d4
	move.l	d4,F_O+2(a4)
	move.w	d7,d1
	mulu.w	(a1)+,d1
	move.w	d7,d4
	mulu.w	(a1)+,d4
	move.l	d4,F_O+6(a4)
	move.w	d7,d2
	mulu.w	(a1)+,d2
	move.w	d7,d4
	mulu.w	(a1)+,d4
	move.l	d4,F_O+10(a4)
	move.w	d7,d3
	mulu.w	(a1)+,d3
	mulu.w	(a1)+,d7
	move.l	d7,F_O+14(a4)
	move.w	d7,d4
	swap	d4
	clr.w	d4
	add.l	F_O+12(a4),d3
	move.l	F_O+8(a4),d5
	addx.l	d5,d2
	move.l	F_O+4(a4),d5
	addx.l	d5,d1
	move.l	F_O(a4),d5
	addx.l	d5,d0
	sub.l	F_X+8(a4),d2
	move.l	F_X+4(a4),d5
	subx.l	d5,d1
	move.l	F_X(a4),d5
	subx.l	d5,d0
	bmi.s	2f
	st	F_RS(a4)			| n times the constant is more than x: the rest is below 0
	bra.s	3f
2:	neg.l	d4
	negx.l	d3
	negx.l	d2
	negx.l	d1
	negx.l	d0
3:	move.w	#16,(a4)
| d0 to d4 with its top bit up; not all 0
tail:	tst.l	d0
	bne.s	2f
	move.l	d1,d0
	move.l	d2,d1
	move.l	d3,d2
	move.l	d4,d3
	moveq	#0,d4
	sub.w	#32,(a4)
	bra.s	tail
2:	cmp.l	#0xffff,d0
	bhi.s	3f
	swap	d0
	swap	d1
	move.w	d1,d0
	swap	d2
	move.w	d2,d1
	clr.w	d2
	sub.w	#16,(a4)
3:	tst.l	d0
	bmi.s	4f
	subq.w	#1,(a4)
	add.l	d2,d2
	addx.l	d1,d1
	addx.l	d0,d0
	bpl.s	3b
4:	rts

| 2 ^ 16 and more: times the bits of 2 / pi that matter
big:	movem.l	d0-d1,F_X(a4)
	lea	F_BIG(a4),a2
	move.l	a2,a0
	moveq	#8,d0
1:	clr.l	(a0)+
	dbra	d0,1b
	move.w	(a4),d6
	moveq	#0,d5
	move.w	d6,d4
	sub.w	#55,d4
	bmi.s	2f
	lsr.w	#4,d4				| words of 2 / pi that make multiples of 4
	move.w	d4,d5
	lsl.w	#4,d4
	sub.w	d4,d6
	add.w	d5,d5
2:	lea	t_2pi(pc),a1
	add.w	d5,a1
	moveq	#12,d5
3:	move.w	(a1)+,d2
	lea	F_X(a4),a0
	move.l	a2,a3
	moveq	#3,d3
4:	move.w	(a0)+,d0
	mulu.w	d2,d0
	add.l	d0,(a3)
	bcc.s	6f
	move.l	a3,a5
5:	addq.l	#1,-(a5)
	bcs.s	5b
6:	addq.l	#2,a3
	dbra	d3,4b
	addq.l	#2,a2
	dbra	d5,3b
	subq.w	#2,d6				| from here on: two bits before the point, then the fraction
	move.w	d6,d7
	lsr.w	#4,d7
	add.w	d7,d7
	movem.l	F_BIG(a4,d7.w),d0-d4
	and.w	#15,d6
	bra.s	8f
7:	add.l	d4,d4
	addx.l	d3,d3
	addx.l	d2,d2
	addx.l	d1,d1
	addx.l	d0,d0
8:	dbra	d6,7b
	moveq	#0,d7
	moveq	#1,d6
9:	add.l	d4,d4
	addx.l	d3,d3
	addx.l	d2,d2
	addx.l	d1,d1
	addx.l	d0,d0
	addx.w	d7,d7
	dbra	d6,9b
	tst.l	d0
	bpl.s	1f
	addq.w	#1,d7
	neg.l	d4
	negx.l	d3
	negx.l	d2
	negx.l	d1
	negx.l	d0
	st	F_RS(a4)
1:	move.w	d7,F_N(a4)
	clr.w	(a4)
	bsr	tail
	move.l	#PIQ_H,d2
	move.l	#PIQ_L,d3
	bsr	mul64
	addq.w	#1,(a4)
	bra	norm

	.macro	SQUARE	k			| F_R = d0:d1; d2:d3 = its square with F_E, times 2 ^ k
	movem.l	d0-d1,F_R(a4)
	move.l	d0,d2
	move.l	d1,d3
	bsr	mul64
	move.w	(a4),d4
	add.w	d4,d4
	.if	\k
	add.w	#\k,d4
	.endif
	neg.w	d4
	bsr	shr64
	move.l	d0,d2
	move.l	d1,d3
	.endm
	.macro	LESS				| d0:d1 = F_R - F_R * d0:d1 * d2:d3
	bsr	mul64
	movem.l	F_R(a4),d2-d3
	bsr	mul64
	sub.l	d1,d3
	subx.l	d0,d2
	move.l	d2,d0
	move.l	d3,d1
	.endm

sinpart: P_SIN
	LESS
	bra	norm
cospart: P_COS
	bsr	mul64
	clr.w	(a4)
	neg.l	d1
	negx.l	d0
	bcs	norm
	move.l	#0x80000000,d0			| 1
	addq.w	#1,(a4)
	rts
| the sine of d4 quarters and the rest, z in d2:d3, the sign so far in F_S
trig:	btst	#1,d4
	beq.s	1f
	not.w	F_S(a4)
1:	btst	#0,d4
	bne	cospart
	move.b	F_RS(a4),d5
	ext.w	d5
	eor.w	d5,F_S(a4)
	bra	sinpart

badarg:	subq.w	#1,d7				| 0, infinite, no number
	beq	zero
	subq.w	#1,d7
	beq	nan
	bra	retnan
sin:	ENTER
	bne.s	badarg
	cmp.w	#-32,(a4)
	blt	finish				| x itself
	bsr	arg
	SQUARE	0
	move.w	F_N(a4),d4
	bsr	trig
	bra	finish
cos:	ENTER
	bne.s	1f
	clr.w	F_S(a4)
	bsr	arg
	SQUARE	0
	move.w	F_N(a4),d4
	addq.w	#1,d4
	bsr	trig
	bra	finish
1:	subq.w	#1,d7
	bne	2f
	bra	plusone
2:	addq.w	#1,d7
	bra	badarg
sincos:	move.l	a0,-(sp)
	movem.l	d2-d7/a2-a5,-(sp)
	lea	-F_SIZE(sp),sp
	move.l	sp,a4
	move.l	F_SIZE+40(a4),F_PTR(a4)
	move.w	#1,F_NEG(a4)
	bsr	open
	bne.s	5f
	move.w	F_S(a4),F_INV(a4)
	clr.w	F_S(a4)
	bsr	arg
	move.w	(a4),F_YE(a4)
	SQUARE	0
	movem.l	d2-d3,F_X(a4)
	move.w	F_N(a4),d4
	addq.w	#1,d4
	bsr	trig
	bsr	mkd
	move.l	F_PTR(a4),a0
	movem.l	d0-d1,(a0)
	move.w	F_YE(a4),(a4)
	move.w	F_INV(a4),F_S(a4)
	movem.l	F_X(a4),d2-d3
	move.w	F_N(a4),d4
	bsr	trig
	bsr	mkd
1:	lea	F_SIZE(sp),sp
	movem.l	(sp)+,d2-d7/a2-a5
	addq.l	#4,sp
	tst.l	d0
	rts
5:	move.l	F_PTR(a4),a0
	subq.w	#1,d7
	beq.s	7f
	subq.w	#1,d7
	bne.s	6f
	move.l	#0x7fffffff,d0
	moveq	#-1,d1
6:	bset	#19,d0
	movem.l	d0-d1,(a0)
	bra.s	1b
7:	move.l	#0x3ff00000,(a0)+
	clr.l	(a0)
	moveq	#0,d1
	moveq	#0,d0
	tst.w	F_S(a4)
	bpl.s	1b
	bset	#31,d0
	bra.s	1b

tan:	ENTER
	bne	badarg
	cmp.w	#-32,(a4)
	blt	finish
	bsr	arg
	move.w	(a4),F_XE(a4)
	SQUARE	0
	movem.l	d2-d3,F_X(a4)
	bsr	sinpart
	movem.l	d0-d1,F_Y(a4)
	move.w	(a4),F_YE(a4)
	movem.l	F_X(a4),d2-d3
	bsr	cospart
	move.b	F_RS(a4),d5
	ext.w	d5
	eor.w	d5,F_S(a4)
	movem.l	F_Y(a4),d2-d3
	move.w	F_YE(a4),d4
	btst	#0,F_N+1(a4)
	bne.s	1f
	exg	d0,d2
	exg	d1,d3
	sub.w	(a4),d4
	move.w	d4,(a4)
	bra.s	2f
1:	not.w	F_S(a4)
	sub.w	d4,(a4)
2:	bsr	div64
	bra	finish

| ---- powers of 2 and e

| 2 ^ (F_N + d0:d1)
pow2:	move.l	d0,d4
	swap	d4
	lsr.w	#6,d4
	moveq	#31,d7
	and.w	d4,d7
	lsl.w	#3,d7
	lea	t_exp2(pc),a3
	add.w	d7,a3
	lsr.w	#5,d4
	lsl.w	#3,d4
	lea	t_exp1(pc),a2
	add.w	d4,a2
	ror.l	#6,d0				| 10 to the left
	swap	d0
	ror.l	#6,d1
	swap	d1
	move.w	d1,d7
	and.w	#0x3ff,d7
	eor.w	d7,d1
	and.w	#0xfc00,d0
	or.w	d7,d0
	move.l	d0,d2
	move.l	d1,d3
	P_EXP
	bsr	mul64
	movem.l	d0-d1,F_R(a4)
	movem.l	(a3),d2-d3
	bsr	mul64
	add.l	d3,d1
	addx.l	d2,d0
	movem.l	F_R(a4),d2-d3
	add.l	d3,d1
	addx.l	d2,d0
	movem.l	(a2),d2-d3
	bsr	mul64
	add.l	d3,d1
	addx.l	d2,d0
	bcc.s	1f
	moveq	#-1,d0
1:	move.w	F_N(a4),(a4)
	addq.w	#1,(a4)
	rts

| e ^ (d0:d1 with F_E, F_S); the number is below 2 ^ 11
expo:	clr.l	F_RS(a4)
	tst.w	(a4)
	bmi.s	1f
	lea	c_ln2(pc),a1
	bsr	reduce
1:	movem.l	c_log2e(pc),d2-d3
	bsr	mul64
	moveq	#-1,d4
	sub.w	(a4),d4
	bsr	shr64
	move.b	F_RS(a4),d5
	tst.w	F_S(a4)
	bpl.s	2f
	not.b	d5
	neg.w	F_N(a4)
2:	tst.b	d5
	beq	pow2
	neg.l	d1
	negx.l	d0
	bcc	pow2
	subq.w	#1,F_N(a4)
	bra	pow2

exp:	ENTER
	bne.s	2f
	cmp.w	#11,(a4)
	bgt.s	3f
	cmp.w	#-60,(a4)
	blt	plusone
	bsr	expo
	clr.w	F_S(a4)
	bra	finish
2:	subq.w	#1,d7
	beq	plusone
	subq.w	#1,d7
	bne	retnan
3:	tst.w	F_S(a4)
	bmi	pluszero
	bra	plusinf

| e ^ |x| in d2:d3 with F_E, and 1 / that in d0:d1 to the same scale; the sign goes to F_NEG
both:	move.w	F_S(a4),F_NEG(a4)
	clr.w	F_S(a4)
	bsr	expo
	move.l	d0,d2
	move.l	d1,d3
	moveq	#0,d0
	moveq	#0,d1
	move.w	(a4),d4
	cmp.w	#35,d4
	bgt.s	1f
	movem.l	d2-d3,F_Y(a4)
	move.w	d4,F_YE(a4)
	neg.w	(a4)
	addq.w	#1,(a4)
	bset	#31,d0
	bsr	div64
	move.w	F_YE(a4),d4
	sub.w	(a4),d4
	bsr	shr64
	movem.l	F_Y(a4),d2-d3
	move.w	F_YE(a4),(a4)
1:	rts

	.macro	CARRY				| what came out at the top goes back in
	bcc.s	1f
	roxr.l	#1,d0
	roxr.l	#1,d1
	addq.w	#1,(a4)
1:
	.endm
sinh:	ENTER
	bne	3f
	cmp.w	#-1,(a4)
	bge	2f
	cmp.w	#-32,(a4)
	blt	finish
	SQUARE	4
	P_SINH
	bsr	mul64
	movem.l	F_R(a4),d2-d3
	bsr	mul64
	add.l	d3,d1
	addx.l	d2,d0
	CARRY
	bra	finish
2:	cmp.w	#11,(a4)
	bgt	infinite
	bsr	both
	sub.l	d1,d3
	subx.l	d0,d2
	move.l	d2,d0
	move.l	d3,d1
	bsr	norm
	subq.w	#1,(a4)
	move.w	F_NEG(a4),F_S(a4)
	bra	finish
3:	subq.w	#1,d7
	beq	zero
	subq.w	#1,d7
	beq	infinite
	bra	retnan
cosh:	ENTER
	bne.s	3f
	cmp.w	#11,(a4)
	bgt	plusinf
	cmp.w	#-32,(a4)
	blt	plusone
	bsr	both
	add.l	d3,d1
	addx.l	d2,d0
	CARRY
	subq.w	#1,(a4)
	bra	finish
3:	subq.w	#1,d7
	beq	plusone
	subq.w	#1,d7
	beq	plusinf
	bra	retnan
tanh:	ENTER
	bne	3f
	cmp.w	#-1,(a4)
	bge	2f
	cmp.w	#-32,(a4)
	blt	finish
	SQUARE	4
	P_TANH
	LESS
	bsr	norm
	bra	finish
2:	cmp.w	#5,(a4)
	bgt	one
	move.w	F_S(a4),F_NEG(a4)
	clr.w	F_S(a4)
	addq.w	#1,(a4)				| (e ^ 2x - 1) / (e ^ 2x + 1)
	bsr	expo
	move.w	F_NEG(a4),F_S(a4)
	movem.l	d0-d1,F_X(a4)
	move.l	#0x80000000,d0
	moveq	#0,d1
	move.w	(a4),d4
	subq.w	#1,d4
	bsr	shr64
	movem.l	d0-d1,F_R(a4)
	movem.l	F_X(a4),d2-d3
	move.w	(a4),F_YE(a4)
	add.l	d3,d1
	addx.l	d2,d0
	CARRY
	movem.l	d0-d1,F_Y(a4)
	move.w	F_YE(a4),d4
	move.w	(a4),F_YE(a4)
	move.w	d4,(a4)
	movem.l	F_X(a4),d0-d1
	movem.l	F_R(a4),d2-d3
	sub.l	d3,d1
	subx.l	d2,d0
	bsr	norm
	movem.l	F_Y(a4),d2-d3
	move.w	F_YE(a4),d4
	sub.w	d4,(a4)
	bsr	div64
	bra	finish
3:	subq.w	#1,d7
	beq	zero
	subq.w	#1,d7
	beq	one
	bra	retnan

| ---- logarithms

| F_X (64 bits) times 96 bits at a1: 160 bits to F_BIG
bigmul:	lea	F_BIG(a4),a2
	clr.l	(a2)
	clr.l	4(a2)
	clr.l	8(a2)
	clr.l	12(a2)
	clr.l	16(a2)
	lea	F_X(a4),a0
#if CPU == 20
	moveq	#1,d3
1:	move.l	(a0)+,d2
	move.l	a2,a3
	moveq	#2,d4
2:	move.l	(a1)+,d0
	mulu.l	d2,d1:d0
	add.l	d0,4(a3)
	move.l	(a3),d5
	addx.l	d1,d5
	movem.l	d5,(a3)				| (leaves the flags alone)
	addq.l	#4,a3
	bcc.s	4f
	lea	-4(a3),a5
3:	addq.l	#1,-(a5)
	bcs.s	3b
4:	dbra	d4,2b
	lea	-12(a1),a1
	addq.l	#4,a2
	dbra	d3,1b
	rts
#else
	moveq	#3,d3
1:	move.w	(a0)+,d2
	move.l	a2,a3
	moveq	#5,d4
2:	move.w	(a1)+,d0
	mulu.w	d2,d0
	add.l	d0,(a3)
	bcc.s	4f
	move.l	a3,a5
3:	addq.l	#1,-(a5)
	bcs.s	3b
4:	addq.l	#2,a3
	dbra	d4,2b
	lea	-12(a1),a1
	addq.l	#2,a2
	dbra	d3,1b
	rts
#endif

| log2(1 +- d2:d3 * 2 ^ -11), minus if F_RS, as F_BIG * 2 ^ -10: 160 bits. d2:d3 is below 0.36; F_X is to be the same number with its top bit up, F_E its exponent
precise: tst.b	F_RS(a4)
	bne.s	1f
	P_LOGQP
	bra.s	2f
1:	P_LOGQM
2:	movem.l	F_X(a4),d2-d3
	bsr	mul64
	moveq	#12,d7				| that much less than log2(e) / 2: another 12 bits, and F_E, down
	sub.w	(a4),d7
	moveq	#0,d2
	move.w	d7,d4
	cmp.w	#64,d4
	bcc.s	5f
	move.l	d1,d2
3:	cmp.w	#32,d4
	bcs.s	4f
	move.l	d1,d2
	move.l	d0,d1
	moveq	#0,d0
	sub.w	#32,d4
	bra.s	45f
4:	moveq	#0,d2
45:	moveq	#-1,d5				| d0:d1:d2 >> d4
	lsr.l	d4,d5
	lsr.l	d4,d2
	ror.l	d4,d1
	ror.l	d4,d0
	move.l	d1,d6
	and.l	d5,d1
	eor.l	d1,d6
	or.l	d6,d2
	move.l	d0,d6
	and.l	d5,d0
	eor.l	d0,d6
	or.l	d6,d1
	bra.s	6f
5:	moveq	#0,d0
	moveq	#0,d1
6:	movem.l	c_log2e(pc),d3-d5
	tst.b	F_RS(a4)
	bne.s	7f
	sub.l	d2,d5
	subx.l	d1,d4
	subx.l	d0,d3
	bra.s	8f
7:	add.l	d2,d5
	addx.l	d1,d4
	addx.l	d0,d3
8:	lea	F_L(a4),a1
	movem.l	d3-d5,(a1)
	bra	bigmul

| F_L, F_LE, F_LS = log2 of d0:d1 with F_E; Z: it is 0. F_NEG not 0: 80 bits have to be right, not 60
lg:	clr.w	F_LS(a4)
	move.w	(a4),d7
	move.l	d0,d4
	swap	d4
	lsr.w	#8,d4
	lsr.w	#1,d4
	and.w	#63,d4
	cmp.w	#NLOW,d4
	bcc.s	1f
	subq.w	#1,d7
1:	move.w	d7,F_YE(a4)			| the whole number
	move.w	d4,F_INV(a4)			| which c
	bne.s	2f
	bclr	#31,d0				| c is 1
	bra.s	5f
2:	cmp.w	#63,d4
	bne.s	3f
	lsr.l	#1,d0
	roxr.l	#1,d1
	bset	#31,d0
	bra.s	5f
3:	move.w	d4,a1
	swap	d0				| 9 to the right
	rol.l	#7,d0
	swap	d1
	rol.l	#7,d1
	move.l	#0x7fffff,d5
	move.l	d0,d6
	and.l	d5,d0
	eor.l	d0,d6
	and.l	d5,d1
	or.l	d6,d1
	add.w	d4,d4
	lea	t_logc(pc),a0
	move.w	(a0,d4.w),d2
	bsr	mullow
	cmp.w	#NLOW,a1
	bcc.s	4f
	add.l	d1,d1
	addx.l	d0,d0
4:	bchg	#31,d0
5:	movem.l	d0-d1,F_R(a4)			| r = m c - 1, exactly, 2 ^ 63 times
	move.l	d0,d4				| k = 4096 (r - r ^ 2)
	swap	d4
	move.w	d4,d5
	muls.w	d5,d5
	add.l	d5,d5
	swap	d5
	sub.w	d5,d4
	addq.w	#4,d4
	asr.w	#3,d4
	move.w	d4,F_N(a4)
	bne.s	6f
	tst.w	F_YE(a4)
	bne.s	6f
	tst.w	F_INV(a4)
	beq	near1
	cmp.w	#63,F_INV(a4)
	beq	near1
6:	move.w	d4,d2
	beq.s	8f
	bpl.s	7f
	neg.w	d2
7:	bsr	mullow
	move.l	d0,d2
	move.l	d1,d3
	movem.l	F_R(a4),d0-d1
	bra.s	9f
8:	moveq	#0,d2
	moveq	#0,d3
9:	bsr	left12
	tst.w	F_N(a4)
	bmi.s	1f
	sub.l	d3,d1
	subx.l	d2,d0
	bra.s	2f
1:	add.l	d3,d1
	addx.l	d2,d0
2:	btst	#0,F_N+1(a4)
	beq.s	3f
	bchg	#31,d0				| the rest: (1 + r) (1 - k / 4096) - 1, exactly, 2 ^ 75 times
3:	clr.b	F_RS(a4)
	tst.l	d0
	bpl.s	4f
	st	F_RS(a4)
	neg.l	d1
	negx.l	d0
4:	move.l	d0,d2
	move.l	d1,d3
	move.l	d0,d4
	or.l	d1,d4
	bne.s	5f
	moveq	#0,d2
	moveq	#0,d3
	moveq	#0,d4
	bra	total
5:	tst.w	F_NEG(a4)
	bne	8f
	tst.b	F_RS(a4)
	bne.s	6f
	P_LOGP
	bra.s	7f
6:	P_LOGM
7:	bsr	mul64
	moveq	#0,d4
	bra.s	9f
8:	clr.w	(a4)
	bsr	norm
	movem.l	d0-d1,F_X(a4)
	bsr	precise
	movem.l	F_BIG(a4),d0-d2
	move.w	(a4),d4
	neg.w	d4
	bra.s	81f
80:	lsr.l	#1,d0
	roxr.l	#1,d1
	roxr.l	#1,d2
81:	dbra	d4,80b
	move.l	d2,d4
9:	move.l	#0x3fffff,d5			| 10 to the right: d2:d3:d4
	moveq	#10,d6
	lsr.l	d6,d4
	ror.l	d6,d1
	ror.l	d6,d0
	move.l	d1,d3
	and.l	d5,d3
	eor.l	d3,d1
	or.l	d1,d4
	move.l	d0,d2
	and.l	d5,d2
	eor.l	d2,d0
	or.l	d0,d3
total:	move.l	d2,a1
	move.l	d3,a2
	move.l	d4,a3
	move.w	F_YE(a4),d0
	ext.l	d0
	move.w	F_INV(a4),d5
	bsr.s	log12
	lea	t_log1(pc),a0
	bsr.s	addlog
	move.w	F_N(a4),d5
	add.w	#64,d5
	bsr.s	log12
	lea	t_log2(pc),a0
	movem.l	d1-d3,-(sp)
	bsr.s	addlog
	move.l	(sp)+,d5
	move.l	(sp)+,d6
	add.l	(sp)+,d3
	addx.l	d6,d2
	addx.l	d5,d1
	moveq	#0,d5
	addx.l	d5,d0
	move.l	a1,d5
	move.l	a2,d6
	move.l	a3,d4
	tst.b	F_RS(a4)
	bne.s	1f
	add.l	d4,d3
	addx.l	d6,d2
	addx.l	d5,d1
	moveq	#0,d5
	addx.l	d5,d0
	bra.s	2f
1:	sub.l	d4,d3
	subx.l	d6,d2
	subx.l	d5,d1
	moveq	#0,d5
	subx.l	d5,d0
2:	tst.l	d0
	bpl.s	3f
	st	F_LS(a4)
	neg.l	d3
	negx.l	d2
	negx.l	d1
	negx.l	d0
3:	moveq	#0,d4
	move.w	#32,(a4)
	bsr	tail
lgend:	movem.l	d0-d2,F_L(a4)
	move.w	(a4),F_LE(a4)
	tst.l	d0
	rts
log12:	add.w	d5,d5				| 12 bytes each
	add.w	d5,d5
	move.w	d5,d6
	add.w	d5,d5
	add.w	d6,d5
	rts
addlog:	movem.l	(a0,d5.w),d1-d3			| 96 bits from a table, and its sign to d0
	tst.l	d1
	bpl.s	1f
	subq.l	#1,d0
1:	rts
left12:	moveq	#12,d4
	lsl.l	d4,d0
	rol.l	d4,d1
	move.w	d1,d5
	and.w	#0xfff,d5
	eor.w	d5,d1
	or.w	d5,d0
	rts
near1:	move.l	d0,d4				| next to 1: the digits count from the first one on
	or.l	d1,d4
	beq.s	3f
	clr.b	F_RS(a4)
	tst.l	d0
	bpl.s	1f
	st	F_RS(a4)
	st	F_LS(a4)
	neg.l	d1
	negx.l	d0
1:	bsr	left12
	movem.l	d0-d1,-(sp)
	clr.w	(a4)
	bsr	norm
	movem.l	d0-d1,F_X(a4)
	movem.l	(sp)+,d2-d3
	bsr	precise
	sub.w	#10,(a4)
	movem.l	F_BIG(a4),d0-d3
	moveq	#0,d4
	bsr	tail
	bra	lgend
3:	movem.l	d0-d1,F_L(a4)
	rts

badlog:	cmp.w	#3,d7
	beq	retnan
	subq.w	#1,d7
	bne.s	1f
	st	F_S(a4)				| log 0
	st	F_S+1(a4)
	bra	infinite
1:	tst.w	F_S(a4)
	bmi	nan
	bra	infinite
	.macro	LOGARITHM	h, l
	ENTER
	bne	badlog
	tst.w	F_S(a4)
	bmi	nan
	clr.w	F_NEG(a4)
	bsr	lg
	beq	pluszero
	move.b	F_LS(a4),d5
	ext.w	d5
	move.w	d5,F_S(a4)
	move.l	#\h,d2
	move.l	#\l,d3
	bsr	mul64
	bsr	norm
	.endm
log:	LOGARITHM LN2_H, LN2_L
	bra	finish
log10:	LOGARITHM LG2X2_H, LG2X2_L
	subq.w	#1,(a4)
	bra	finish

| d0:d1 to the power of d2:d3
pow:	movem.l	d2-d7/a2-a5,-(sp)
	lea	-F_SIZE(sp),sp
	move.l	sp,a4
	movem.l	d0-d3,F_A(a4)
	move.l	d2,d4
	add.l	d4,d4
	or.l	d3,d4
	beq	plusone				| x ^ 0, 1 ^ y: always 1
	tst.l	d1
	bne.s	1f
	cmp.l	#0x3ff00000,d0
	beq	plusone
1:	move.l	d2,d0
	move.l	d3,d1
	bsr	open
	cmp.w	#3,d7
	bne.s	2f
	movem.l	F_A(a4),d2-d3			| y is none: x, if that is none, too
	add.l	d2,d2
	tst.l	d3
	beq.s	11f
	addq.l	#1,d2
11:	cmp.l	#0xffe00000,d2
	bls	retnan
	movem.l	F_A(a4),d0-d1
	bra	retnan
2:	movem.l	d0-d1,F_Y(a4)
	move.w	F_S(a4),F_XE(a4)		| y's sign
	move.w	(a4),F_YE(a4)
	move.w	d7,-(sp)
	moveq	#0,d5				| 0 y is no whole number, 1 odd, 2 even
	tst.w	d7
	bne.s	25f
	move.w	(a4),d4
	ble.s	3f
	cmp.w	#53,d4
	bgt.s	25f
	subq.w	#1,d4
	cmp.w	#32,d4
	bcs.s	21f
	sub.w	#32,d4
	move.l	d4,d6				| the upper half has to be 0 behind the point, and it is before it
	move.l	d1,d0
	moveq	#0,d1
	move.l	d6,d4
21:	lsl.l	d4,d0
	tst.w	d4
	beq.s	22f
	move.l	d1,d6
	lsl.l	d4,d1
	sub.w	#32,d4
	neg.w	d4
	lsr.l	d4,d6
	or.l	d6,d0
22:	add.l	d0,d0
	scs	d6
	or.l	d1,d0
	bne.s	3f
	moveq	#1,d5
	tst.b	d6
	bne.s	3f
25:	moveq	#2,d5
3:	movem.l	F_A(a4),d0-d1
	move.w	d5,F_INV(a4)
	bsr	open
	move.w	(sp)+,d6			| y's kind
	cmp.w	#3,d7
	beq	retnan
	cmp.w	#2,d6
	bne.s	4f
	cmp.w	#1,d7				| y infinite
	beq.s	33f
	cmp.w	#2,d7
	beq.s	32f
	move.l	d0,d4
	bclr	#31,d4
	or.l	d1,d4
	bne.s	31f
	cmp.w	#1,(a4)
	beq	plusone				| -1
31:	tst.w	(a4)
	ble.s	33f
32:	tst.w	F_XE(a4)
	bmi	pluszero
	bra	plusinf
33:	tst.w	F_XE(a4)
	bmi	plusinf
	bra	pluszero
4:	tst.w	F_S(a4)				| the sign: only from an odd power
	bpl.s	5f
	move.w	F_INV(a4),d5
	bne.s	41f
	tst.w	d7
	beq	nan
41:	subq.w	#1,d5
	beq.s	5f
	clr.w	F_S(a4)
5:	subq.w	#1,d7
	beq	7f
	subq.w	#1,d7
	beq	6f
	move.w	F_YE(a4),d4			| y = 1 to 16, or -1 to -16: multiplied out
	cmp.w	#5,d4
	bgt.s	51f
	tst.w	F_INV(a4)
	bne	whole
51:	st	F_NEG(a4)
	bsr	pushlg
	beq	one
	movem.l	F_Y(a4),d2-d3
	movem.l	d2-d3,F_X(a4)
	lea	F_L(a4),a1
	bsr	bigmul
	move.w	F_YE(a4),d4
	add.w	F_LE(a4),d4
	move.b	F_LS(a4),d5
	ext.w	d5
	move.w	F_XE(a4),d6
	eor.w	d6,d5				| the exponent's sign
	cmp.w	#12,d4
	bgt	8f
	cmp.w	#-64,d4
	blt	one
	movem.l	F_BIG(a4),d0-d2
	clr.w	F_N(a4)
	tst.w	d4
	ble.s	52f
	move.l	d0,d6
	moveq	#32,d7
	sub.w	d4,d7
	lsr.l	d7,d6
	move.w	d6,F_N(a4)
	lsl.l	d4,d0
	move.l	d1,d6
	lsr.l	d7,d6
	or.l	d6,d0
	lsl.l	d4,d1
	lsr.l	d7,d2
	or.l	d2,d1
	bra.s	53f
52:	neg.w	d4
	move.w	d5,-(sp)
	bsr	shr64
	move.w	(sp)+,d5
53:	tst.w	d5
	bpl.s	54f
	neg.w	F_N(a4)
	neg.l	d1
	negx.l	d0
	bcc.s	54f
	subq.w	#1,F_N(a4)
54:	bsr	pow2
	bra	finish
| x to the power of a small whole number, d4 its exponent: a square for every digit after the first, and once more x where it is 1
whole:	move.l	F_Y(a4),d5
	rol.l	d4,d5				| the number; its first digit is not needed any more
	and.w	#31,d5
	moveq	#5,d6
	sub.w	d4,d6
	lsl.w	d6,d5
	move.w	d5,F_INV(a4)
	subq.w	#2,d4
	move.w	d4,F_N(a4)
	movem.l	d0-d1,F_XM(a4)
	move.w	(a4),F_RS(a4)
	bra.s	3f
1:	move.l	d0,d2
	move.l	d1,d3
	bsr	mul64
	asl.w	(a4)
	bsr.s	up
	lsl.w	F_INV(a4)
	btst	#4,F_INV+1(a4)
	beq.s	2f
	movem.l	F_XM(a4),d2-d3
	bsr	mul64
	move.w	F_RS(a4),d4
	add.w	d4,(a4)
	bsr.s	up
2:	subq.w	#1,F_N(a4)
3:	tst.w	F_N(a4)
	bpl.s	1b
	tst.w	F_XE(a4)
	bpl	finish
	move.l	d0,d2
	move.l	d1,d3
	move.l	#0x80000000,d0
	moveq	#0,d1
	neg.w	(a4)
	addq.w	#1,(a4)
	bsr	div64
	bra	finish
up:	tst.l	d0				| the top bit up again: at most one place
	bmi.s	1f
	add.l	d1,d1
	addx.l	d0,d0
	subq.w	#1,(a4)
1:	rts
6:	tst.w	F_XE(a4)			| x infinite
	bmi	zero
	bra	infinite
7:	tst.w	F_XE(a4)			| x = 0
	bmi	infinite
	bra	zero
8:	tst.w	d5
	bmi	zero
	bra	infinite
| lg uses F_YE and F_INV
pushlg:	move.w	F_YE(a4),-(sp)
	bsr	lg
	move.w	(sp)+,F_YE(a4)
	tst.l	F_L(a4)
	rts

| ---- roots

| d0:d1 = the root of d0:d1 with F_E; F_Y keeps what was under it, 0.25 to 1
rootx:	btst	#0,1(a4)
	beq.s	1f
	lsr.l	#1,d0
	roxr.l	#1,d1
	addq.w	#1,(a4)
1:	asr.w	(a4)
	bra	root64

sqrt:	ENTER
	bne	8f
	tst.w	F_S(a4)
	bmi	nan
	btst	#0,1(a4)
	beq.s	1f
	lsr.l	#1,d0
	roxr.l	#1,d1
	addq.w	#1,(a4)
1:	asr.w	(a4)
	movem.l	d0-d1,F_Y(a4)
	bsr	root64
	move.w	d1,d4				| next to the middle between two numbers? then its square decides
	and.w	#0x7ff,d4
	sub.w	#0x400-128,d4
	cmp.w	#256,d4
	bcc	finish
	and.w	#0xf800,d1
	or.w	#0x400,d1
	movem.l	d0-d1,F_R(a4)
	moveq	#10,d4
	bsr	shr64
	movem.l	d0-d1,F_X(a4)
	lea	F_X(a4),a1
	sub.l	a2,a2				| the lower 64 bits of the square
	sub.l	a3,a3
	moveq	#3,d7
2:	move.l	a2,d0
	move.l	a3,d1
	swap	d0
	swap	d1
	move.w	d1,d0
	clr.w	d1
	move.l	d0,a2
	move.l	d1,a3
	move.w	(a1)+,d2
	movem.l	F_X(a4),d0-d1
	bsr	mullow
	move.l	a2,d2
	move.l	a3,d3
	add.l	d3,d1
	addx.l	d2,d0
	move.l	d0,a2
	move.l	d1,a3
	dbra	d7,2b
	move.l	F_Y+4(a4),d2
	moveq	#12,d4
	lsl.l	d4,d2
	neg.l	d1
	subx.l	d0,d2				| what was under the root less the square
	smi	d4
	movem.l	F_R(a4),d0-d1
	and.w	#0xf800,d1
	tst.b	d4
	bne	finish
	or.w	#0x600,d1
	bra	finish
8:	cmp.w	#3,d7
	beq	retnan
	subq.w	#1,d7
	beq	zero
	tst.w	F_S(a4)
	bmi	nan
	bra	infinite

| ---- angles from their tangent, sine and cosine

| the angle whose tangent is F_Y (F_YE) / F_XM (F_XE), both above 0; F_NEG: the cosine is below 0
atn:	clr.w	F_INV(a4)
	clr.l	F_RS(a4)
	movem.l	F_Y(a4),d0-d1
	movem.l	F_XM(a4),d2-d3
	move.w	F_XE(a4),d4
	sub.w	F_YE(a4),d4
	bmi.s	1f
	bne.s	2f
	cmp.l	d0,d2
	bcs.s	1f
	bne.s	2f
	cmp.l	d1,d3
	bcc.s	2f
1:	st	F_INV(a4)			| more than 45 degrees: the other way round
	neg.w	d4
	exg	d0,d2
	exg	d1,d3
	movem.l	d0-d1,F_Y(a4)
	movem.l	d2-d3,F_XM(a4)
	move.w	F_XE(a4),d5
	move.w	F_YE(a4),F_XE(a4)
	move.w	d5,F_YE(a4)
2:	cmp.w	#7,d4
	bcc	small
	bsr	shr64				| y to x's exponent; i = 32 y / x
	move.l	d0,d5
	lsr.l	#5,d5
	divu.w	F_XM(a4),d5
	add.w	#32,d5
	lsr.w	#6,d5
	beq	small
	move.w	d5,F_N(a4)
	movem.l	d0-d1,F_R(a4)
	lsl.w	#8,d5
	add.w	d5,d5
	add.w	d5,d5
	move.w	d5,a1
	move.w	d5,d2
	bsr	mul16
	movem.l	F_XM(a4),d2-d3
	lsr.l	#1,d2
	roxr.l	#1,d3
	add.l	d3,d1
	addx.l	d2,d0
	clr.w	(a4)
	bsr	norm
	movem.l	d0-d1,F_BIG(a4)			| x + y i / 32
	move.w	(a4),F_YE(a4)
	movem.l	F_XM(a4),d0-d1
	move.w	a1,d2
	bsr	mul16
	movem.l	F_R(a4),d2-d3
	lsr.l	#1,d2
	roxr.l	#1,d3
	sub.l	d1,d3
	subx.l	d0,d2
	bpl.s	3f
	st	F_RS(a4)
	neg.l	d3
	negx.l	d2
3:	move.l	d2,d0
	move.l	d3,d1
	clr.w	(a4)
	bsr	norm				| y - x i / 32
	beq.s	5f
	movem.l	F_BIG(a4),d2-d3
	move.w	F_YE(a4),d4
	sub.w	d4,(a4)
	bsr	div64
	bsr.s	atq
	moveq	#0,d4
	sub.w	(a4),d4
	bsr	shr64
5:	move.w	F_N(a4),d4
	lsl.w	#3,d4
	lea	t_atan(pc),a0
	movem.l	(a0,d4.w),d2-d3
	tst.b	F_RS(a4)
	bne.s	6f
	add.l	d1,d3
	addx.l	d0,d2
	bra.s	7f
6:	sub.l	d1,d3
	subx.l	d0,d2
7:	move.l	d2,d0
	move.l	d3,d1
	clr.w	(a4)
	bra	turn
| the angle of q = d0:d1 with F_E, which is below 1 / 60
atq:	cmp.w	#-32,(a4)
	blt	1f
	SQUARE	11
	P_ATAN
	LESS
1:	rts
small:	movem.l	F_Y(a4),d0-d1
	move.w	F_YE(a4),d4
	sub.w	F_XE(a4),d4
	move.w	d4,(a4)
	bsr	div64
	bsr	atq
	move.b	F_INV(a4),d4
	or.b	F_NEG(a4),d4
	beq	norm
	moveq	#0,d4
	sub.w	(a4),d4
	bsr	shr64
turn:	move.b	F_INV(a4),d4			| pi / 2 - it, pi - it, pi / 2 + it
	or.b	F_NEG(a4),d4
	beq	norm
	moveq	#2,d4
	move.w	d4,(a4)
	bsr	shr64
	move.l	#PIQ_H,d2
	move.l	#PIQ_L,d3
	tst.b	F_INV(a4)
	beq.s	1f
	lsr.l	#1,d2
	roxr.l	#1,d3
	tst.b	F_NEG(a4)
	beq.s	1f
	add.l	d3,d1
	addx.l	d2,d0
	bra	norm
1:	sub.l	d1,d3
	subx.l	d0,d2
	move.l	d2,d0
	move.l	d3,d1
	bra	norm

halfpi:	moveq	#1,d4
	bra.s	1f
pi:	moveq	#2,d4
1:	move.w	d4,(a4)
	move.l	#PIQ_H,d0
	move.l	#PIQ_L,d1
	bra	finish

atan:	ENTER
	bne.s	2f
	cmp.w	#-32,(a4)
	blt	finish
	movem.l	d0-d1,F_Y(a4)
	move.w	(a4),F_YE(a4)
	move.l	#0x80000000,F_XM(a4)
	clr.l	F_XM+4(a4)
	move.w	#1,F_XE(a4)
	clr.w	F_NEG(a4)
	bsr	atn
	bra	finish
2:	subq.w	#1,d7
	beq	zero
	subq.w	#1,d7
	beq	halfpi
	bra	retnan

| the root of 1 - x ^ 2, x = d0:d1 with F_E, below 1 and not tiny. x stays at F_Y (F_YE)
other:	movem.l	d0-d1,F_Y(a4)
	move.w	(a4),d4
	move.w	d4,F_YE(a4)
	neg.w	d4
	bsr	shr64
	movem.l	d0-d1,F_X(a4)
	neg.l	d1
	negx.l	d0
	clr.w	(a4)
	bsr	norm
	movem.l	F_X(a4),d2-d3
	lsr.l	#1,d2
	roxr.l	#1,d3
	bset	#31,d2
	bsr	mul64
	addq.w	#1,(a4)
	bsr	norm
	bra	rootx
| Z: |x| is 1; N: it is more
is1:	tst.w	(a4)
	ble.s	2f
	cmp.w	#1,(a4)
	bne.s	1f
	cmp.l	#0x80000000,d0
	bne.s	1f
	tst.l	d1
	beq.s	3f
1:	moveq	#-1,d4
	rts
2:	moveq	#1,d4
3:	rts

asin:	ENTER
	bne	badarg
	bsr.s	is1
	bmi	nan
	beq	halfpi
	cmp.w	#-32,(a4)
	blt	finish
	bsr	other
	movem.l	d0-d1,F_XM(a4)
	move.w	(a4),F_XE(a4)
	clr.w	F_NEG(a4)
	bsr	atn
	bra	finish
acos:	ENTER
	bne.s	5f
	move.w	F_S(a4),F_NEG(a4)
	clr.w	F_S(a4)
	bsr.s	is1
	bmi	nan
	bne.s	1f
	tst.w	F_NEG(a4)
	bmi	pi
	bra	zero
1:	cmp.w	#-60,(a4)
	blt	halfpi
	bsr	other
	movem.l	F_Y(a4),d2-d3
	movem.l	d2-d3,F_XM(a4)
	move.w	F_YE(a4),F_XE(a4)
	movem.l	d0-d1,F_Y(a4)
	move.w	(a4),F_YE(a4)
	bsr	atn
	bra	finish
5:	subq.w	#1,d7
	beq.s	6f
	subq.w	#1,d7
	beq	nan
	bra	retnan
6:	clr.w	F_S(a4)
	bra	halfpi

	TABLES
