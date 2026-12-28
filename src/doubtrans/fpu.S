| SPDX-License-Identifier: MPL-2.0
| mathieeedoubtrans.library with an FPU: a 68881 or 68882 has the functions itself; a 68040 or 68060 only adds, multiplies, divides and takes roots, with 64 bits.
| Special numbers, and those out of the range named at CHECK, go to the integer version (dtr.S). FPCR is 0 (64 bits, to the nearest) while calculating.
#include "const.S"
	.text
	.globl	_dtrfpu, _dtrfpx
	.even
_dtrfpu: .long	satan, ssin, scos, stan, ssincos, ssinh, scosh, stanh, sexp, slog, xpow, xsqrt, otieee, ofieee, sasin, sacos, slog10
_dtrfpx: .long	xatan, xsin, xcos, xtan, xsincos, xsinh, xcosh, xtanh, xexp, xlog, xpow, xsqrt, otieee, ofieee, xasin, xacos, xlog10

	.macro	INTEGER	n
	move.l	_dtr0+4*\n,a1
	jmp	(a1)
	.endm
otieee:	INTEGER	12
ofieee:	INTEGER	13

| the rest is for |x| from lo to below hi, given as the upper half of a double
	.macro	CHECK	lo, hi, n
	move.l	d0,a1
	bclr	#31,d0
	cmp.l	#\lo,d0
	bcs.s	1f
	cmp.l	#\hi,d0
	bcs.s	2f
1:	move.l	a1,d0
	INTEGER	\n
2:	move.l	a1,d0
	.endm

	.chip	68040
	.macro	LOAD				| fp0 = d0:d1
	movem.l	d0-d1,-(sp)
	fmove.d	(sp)+,fp0
	.endm
	.macro	ENTER	regs
	fmove.l	fpcr,-(sp)
	fmovem.x \regs,-(sp)
	LOAD
	moveq	#0,d1
	fmove.l	d1,fpcr
	.endm
	.macro	LEAVE	regs
	fmove.d	fp0,-(sp)
	movem.l	(sp)+,d0-d1
	fmovem.x (sp)+,\regs
	fmove.l	(sp)+,fpcr
	tst.l	d0
	rts
	.endm

| ---- 68881 and 68882

	.macro	OWN	op, lo, hi, n
	CHECK	\lo, \hi, \n
	LOAD
	\op\().x fp0
	fmove.d	fp0,-(sp)
	movem.l	(sp)+,d0-d1
	tst.l	d0
	rts
	.endm
	.chip	68020/68881
satan:	OWN	fatan, 0x3cb00000, 0x7ff00000, 0
| The chip has too few digits of pi: the sine of the double next to pi has 15 right bits. So above 0.78 the quarters are taken off here (turn), and it does the rest.
	.macro	SHORT				| d0 and |x|: at most 0.78?
	move.l	d0,a1
	bclr	#31,d0
	cmp.l	#0x3fe90000,d0
	exg	d0,a1				| (leaves the flags alone)
	.endm
	.macro	ANSWER
	fmove.d	fp0,-(sp)
	movem.l	(sp)+,d0-d1
	tst.l	d0
	rts
	.endm
ssin:	CHECK	0x3cb00000, 0x40f00000, 1
	SHORT
	bcc.s	1f
	LOAD
	fsin.x	fp0
	ANSWER
1:	ENTER	fp2
	bsr	turn
	bsr	part
	LEAVE	fp2
scos:	CHECK	0x3cb00000, 0x40f00000, 2
	SHORT
	bcc.s	1f
	LOAD
	fcos.x	fp0
	ANSWER
1:	ENTER	fp2
	bsr	turn
	addq.w	#1,d0
	bsr.s	part
	LEAVE	fp2
| fp0 = the sine of fp0 and d0 quarters
part:	btst	#0,d0
	bne.s	1f
	fsin.x	fp0
	bra.s	2f
1:	fcos.x	fp0
2:	btst	#1,d0
	beq.s	3f
	fneg.x	fp0
3:	rts
stan:	CHECK	0x3cb00000, 0x40f00000, 3
	SHORT
	bcc.s	1f
	LOAD
	ftan.x	fp0
	ANSWER
1:	ENTER	fp2
	bsr	turn
	ftan.x	fp0
	btst	#0,d0
	beq.s	2f
	fmove.w	#-1,fp1
	fdiv.x	fp0,fp1
	fmove.x	fp1,fp0
2:	LEAVE	fp2
ssincos: CHECK	0x3cb00000, 0x40f00000, 4
	SHORT
	bcc.s	1f
	LOAD
	fsincos.x fp0,fp1:fp0
	fmove.d	fp1,(a0)
	ANSWER
1:	ENTER	fp2
	bsr	turn
	fsincos.x fp0,fp1:fp0			| fp0 the sine, fp1 the cosine
	btst	#0,d0
	beq.s	2f
	fmove.x	fp0,fp2				| a quarter on: the sine is the cosine, the cosine minus the sine
	fmove.x	fp1,fp0
	fneg.x	fp2
	fmove.x	fp2,fp1
2:	btst	#1,d0
	beq.s	3f
	fneg.x	fp0
	fneg.x	fp1
3:	fmove.d	fp1,(a0)
	LEAVE	fp2
ssinh:	OWN	fsinh, 0x3cb00000, 0x40862000, 5
scosh:	OWN	fcosh, 0x3cb00000, 0x40862000, 6
stanh:	OWN	ftanh, 0x3cb00000, 0x40440000, 7
sexp:	OWN	fetox, 0x3cb00000, 0x40862000, 8
	.macro	POSITIVE n			| 2 ^ -1022 and up
	cmp.l	#0x00100000,d0
	blt.s	1f
	cmp.l	#0x7ff00000,d0
	blt.s	2f
1:	INTEGER	\n
2:
	.endm
	.macro	OWNLOG	op, n
	POSITIVE \n
	LOAD
	\op\().x fp0
	fmove.d	fp0,-(sp)
	movem.l	(sp)+,d0-d1
	tst.l	d0
	rts
	.endm
slog:	OWNLOG	flogn, 9
slog10:	OWNLOG	flog10, 16
sasin:	OWN	fasin, 0x3cb00000, 0x3ff00000, 14
sacos:	OWN	facos, 0x3cb00000, 0x3ff00000, 15
	.chip	68040

| ---- 68040 and 68060

| \a = the polynomial at \p, \n numbers, of \z; a1 is lost
	.macro	HORNER	p, n, a, z
	lea	\p(pc),a1
	fmove.x	(a1)+,\a
	.rept	\n-1
	fmul.x	\z,\a
	fadd.x	(a1)+,\a
	.endr
	.endm

xsqrt:	POSITIVE 11
	movem.l	d0-d1,-(sp)
	fmove.l	fpcr,d0
	fmove.l	#0x80,fpcr			| rounded once, to 53 bits
	fsqrt.d	(sp)+,fp0
	fmove.l	d0,fpcr
	fmove.d	fp0,-(sp)
	movem.l	(sp)+,d0-d1
	tst.l	d0
	rts

| fp0 less d0 times pi / 2; fp1 its square; fp2 is lost
turn:	lea	f_2pi(pc),a1
	fmove.x	(a1)+,fp1
	fmul.x	fp0,fp1
	fmove.l	fp1,d0
	fmove.l	d0,fp1
	fmove.x	(a1)+,fp2
	fmul.x	fp1,fp2
	fsub.x	fp2,fp0
	fmove.x	(a1)+,fp2
	fmul.x	fp1,fp2
	fsub.x	fp2,fp0
	fmul.x	(a1),fp1
	fsub.x	fp1,fp0
	fmove.x	fp0,fp1
	fmul.x	fp1,fp1
	rts
| fp2 = the sine or cosine of fp0
sine:	HORNER	f_sin, 8, fp2, fp1
	fmul.x	fp1,fp2
	fmul.x	fp0,fp2
	fadd.x	fp0,fp2
	rts
cosine:	HORNER	f_cos, 8, fp2, fp1
	fmul.x	fp1,fp2
	fadd.w	#1,fp2
	rts
| and of d0 quarters more
quarter: btst	#0,d0
	bne.s	1f
	bsr	sine
	bra.s	2f
1:	bsr	cosine
2:	btst	#1,d0
	beq.s	3f
	fneg.x	fp2
3:	rts

xsin:	CHECK	0x3df00000, 0x40f00000, 1
	ENTER	fp2
	bsr	turn
	bsr	quarter
	fmove.x	fp2,fp0
	LEAVE	fp2
xcos:	CHECK	0x3df00000, 0x40f00000, 2
	ENTER	fp2
	bsr	turn
	addq.w	#1,d0
	bsr	quarter
	fmove.x	fp2,fp0
	LEAVE	fp2
xsincos: CHECK	0x3df00000, 0x40f00000, 4
	ENTER	fp2
	bsr	turn
	addq.w	#1,d0
	bsr	quarter
	fmove.d	fp2,(a0)
	subq.w	#1,d0
	bsr	quarter
	fmove.x	fp2,fp0
	LEAVE	fp2
xtan:	CHECK	0x3df00000, 0x40f00000, 3
	ENTER	fp2-fp3
	bsr	turn
	bsr	sine
	fmove.x	fp2,fp3
	bsr	cosine
	btst	#0,d0
	bne.s	1f
	fdiv.x	fp2,fp3
	fmove.x	fp3,fp0
	bra.s	2f
1:	fdiv.x	fp3,fp2
	fneg.x	fp2
	fmove.x	fp2,fp0
2:	LEAVE	fp2-fp3

| fp0 = the angle with the sine fp0 and the cosine fp1 (times anything), both not below 0; d1 not 0: the cosine is below 0. fp2 and fp3 are lost
angle:	fcmp.x	fp1,fp0
	fbngt	1f
	fmove.x	fp0,fp2
	fmove.x	fp1,fp0
	fmove.x	fp2,fp1
	addq.w	#2,d1				| 0 it, 1 pi - it, 2 pi / 2 - it, 3 pi / 2 + it
1:	fmove.x	fp0,fp2
	fdiv.x	fp1,fp2
	fmove.x	fp2,fp3
	fmul.w	#32,fp3
	fmove.l	fp3,d0
	tst.l	d0
	beq.s	2f
	fmove.l	d0,fp2
	fmul.s	#0x3d000000,fp2
	fmove.x	fp2,fp3
	fmul.x	fp1,fp3
	fneg.x	fp3
	fadd.x	fp0,fp3				| y - x i / 32
	fmul.x	fp0,fp2
	fadd.x	fp1,fp2				| x + y i / 32
	fdiv.x	fp2,fp3
	fmove.x	fp3,fp2
2:	fmove.x	fp2,fp1
	fmul.x	fp1,fp1
	HORNER	f_atan, 5, fp0, fp1
	fmul.x	fp1,fp0
	fmul.x	fp2,fp0
	fadd.x	fp2,fp0
	mulu.w	#12,d0
	lea	f_atn(pc),a1
	fadd.x	(a1,d0.l),fp0
	subq.w	#1,d1
	bcs.s	5f
	beq.s	4f
	subq.w	#1,d1
	bne.s	3f
	fneg.x	fp0
3:	fadd.x	f_pi2(pc),fp0
	rts
4:	fneg.x	fp0
	fadd.x	f_pi(pc),fp0
5:	rts

xatan:	CHECK	0x3df00000, 0x43f00000, 0
	move.l	d0,-(sp)
	ENTER	fp2-fp3
	fabs.x	fp0
	fmove.w	#1,fp1
	bsr	angle
	tst.l	28(sp)
	bpl.s	1f
	fneg.x	fp0
1:	fmove.d	fp0,-(sp)
	movem.l	(sp)+,d0-d1
	fmovem.x (sp)+,fp2-fp3
	fmove.l	(sp)+,fpcr
	addq.l	#4,sp
	tst.l	d0
	rts
| fp1 = the root of 1 - fp0 ^ 2; fp2 is lost
other:	fmove.w	#1,fp1
	fsub.x	fp0,fp1
	fmove.w	#1,fp2
	fadd.x	fp0,fp2
	fmul.x	fp2,fp1
	fsqrt.x	fp1
	rts
xasin:	CHECK	0x3df00000, 0x3ff00000, 14
	move.l	d0,-(sp)
	ENTER	fp2-fp3
	fabs.x	fp0
	bsr	other
	bsr	angle
	tst.l	28(sp)
	bpl.s	1f
	fneg.x	fp0
1:	fmove.d	fp0,-(sp)
	movem.l	(sp)+,d0-d1
	fmovem.x (sp)+,fp2-fp3
	fmove.l	(sp)+,fpcr
	addq.l	#4,sp
	tst.l	d0
	rts
xacos:	CHECK	0x3c300000, 0x3ff00000, 15
	move.l	d0,a1
	ENTER	fp2-fp3
	fabs.x	fp0
	bsr	other
	fmove.x	fp0,fp2
	fmove.x	fp1,fp0
	fmove.x	fp2,fp1
	move.l	a1,d0
	bpl.s	1f
	moveq	#1,d1
1:	bsr	angle
	LEAVE	fp2-fp3

| fp0 = e ^ fp0; or, at scale, 2 ^ (d0 / 32) * e ^ fp0 with that being at most 1 / 90. fp1, fp2, d0, d1 and a1 are lost
power:	lea	f_32ln(pc),a1
	fmove.x	(a1)+,fp1
	fmul.x	fp0,fp1
	fmove.l	fp1,d0
	fmove.l	d0,fp1
	fmove.x	(a1)+,fp2
	fmul.x	fp1,fp2
	fsub.x	fp2,fp0
	fmul.x	(a1),fp1
	fsub.x	fp1,fp0
scale:	HORNER	f_exp, 8, fp1, fp0
	fmul.x	fp0,fp1
	moveq	#31,d1
	and.w	d0,d1
	mulu.w	#12,d1
	lea	f_exp2(pc),a1
	fmove.x	(a1,d1.l),fp0
	fmul.x	fp0,fp1
	fadd.x	fp1,fp0
	asr.l	#5,d0
	add.w	#16383,d0
	swap	d0
	clr.w	d0
	clr.l	-(sp)
	move.l	#0x80000000,-(sp)
	move.l	d0,-(sp)
	fmul.x	(sp)+,fp0
	rts

xexp:	CHECK	0x3c300000, 0x40880000, 8
	ENTER	fp2
	bsr	power
	LEAVE	fp2
| fp2 = x + x ^ 3 ..., the hyperbolic sine for |x| up to 1/2; fp1 is lost
smallh:	fmove.x	fp0,fp1
	fmul.x	fp1,fp1
	HORNER	f_sinh, 7, fp2, fp1
	fmul.x	fp1,fp2
	fmul.x	fp0,fp2
	fadd.x	fp0,fp2
	rts
| fp0 = e ^ |x|, fp1 = 1 / that
pair:	fabs.x	fp0
	bsr	power
	fmove.w	#1,fp1
	fdiv.x	fp0,fp1
	rts
xsinh:	CHECK	0x3df00000, 0x40880000, 5
	move.l	d0,a0
	ENTER	fp2
	bclr	#31,d0
	cmp.l	#0x3fe00000,d0
	bcc.s	1f
	bsr	smallh
	fmove.x	fp2,fp0
	bra.s	2f
1:	bsr	pair
	fsub.x	fp1,fp0
	fmul.s	#0x3f000000,fp0
	move.l	a0,d0
	bpl.s	2f
	fneg.x	fp0
2:	LEAVE	fp2
xcosh:	CHECK	0x3df00000, 0x40880000, 6
	ENTER	fp2
	bsr	pair
	fadd.x	fp1,fp0
	fmul.s	#0x3f000000,fp0
	LEAVE	fp2
xtanh:	CHECK	0x3df00000, 0x40360000, 7
	move.l	d0,a0
	ENTER	fp2
	bclr	#31,d0
	cmp.l	#0x3fe00000,d0
	bcc.s	1f
	bsr	smallh
	fmove.x	fp2,fp0				| s / the root of 1 + s ^ 2
	fmul.x	fp2,fp2
	fadd.w	#1,fp2
	fsqrt.x	fp2
	fdiv.x	fp2,fp0
	bra.s	2f
1:	bsr	pair
	fmove.x	fp0,fp2
	fsub.x	fp1,fp0
	fadd.x	fp1,fp2
	fdiv.x	fp2,fp0
	move.l	a0,d0
	bpl.s	2f
	fneg.x	fp0
2:	LEAVE	fp2

| d0:d1 = 2 ^ d0 * m, m from about 0.7 to 1.42: fp0 = m c - 1, exactly, a1 the logarithm of c. d1 is lost
split:	move.l	d2,-(sp)
	move.l	d0,d2
	lsl.l	#6,d2
	swap	d2
	lsr.w	#2,d2				| the first 6 bits, times 4
	and.w	#0xfc,d2
	move.l	d1,-(sp)
	move.l	d0,d1
	swap	d1
	lsr.w	#4,d1
	and.l	#0xfffff,d0
	cmp.w	#NLOW*4,d2
	bcc.s	1f
	sub.w	#1023,d1
	or.l	#0x3ff00000,d0
	bra.s	2f
1:	sub.w	#1022,d1
	or.l	#0x3fe00000,d0
2:	move.l	d0,-(sp)
	fmove.d	(sp)+,fp0
	move.w	d1,d0
	ext.l	d0
	lsr.w	#1,d2
	lea	f_c(pc),a1
	fmul.w	(a1,d2.w),fp0
	fmul.s	#0x3b800000,fp0
	fsub.w	#1,fp0
	mulu.w	#12,d2
	lea	f_log2(pc),a1
	add.l	d2,a1
	move.l	(sp)+,d2
	rts
	.macro	LOGARITHM n
	POSITIVE \n
	fmove.l	fpcr,-(sp)
	fmovem.x fp2,-(sp)
	fmove.l	#0,fpcr
	bsr	split
	fmove.l	d0,fp2
	fadd.x	(a1)+,fp2
	fadd.x	(a1)+,fp2
	fmul.x	f_ln2(pc),fp2
	HORNER	f_ln, 10, fp1, fp0
	fmul.x	fp0,fp1
	fmul.x	fp0,fp1
	fadd.x	fp1,fp0
	fadd.x	fp2,fp0
	.endm
xlog:	LOGARITHM 9
	LEAVE	fp2
xlog10:	LOGARITHM 16
	fmul.x	f_lg(pc),fp0
	LEAVE	fp2

| x ^ y: log2(x) = fp3 + fp4, about 75 bits
toint:	INTEGER	10
xpow:	cmp.l	#0x00100000,d0
	blt.s	toint
	cmp.l	#0x7ff00000,d0
	bge.s	toint
	move.l	d2,a1
	bclr	#31,d2
	cmp.l	#0x3be00000,d2
	bcs.s	1f
	cmp.l	#0x43e00000,d2
	bcs.s	2f
1:	move.l	a1,d2
	bra.s	toint
2:	move.l	a1,d2
	movem.l	d0-d3,-(sp)			| for the integer version, if need be, and y
	fmove.l	fpcr,-(sp)
	fmovem.x fp2-fp6,-(sp)
	fmove.l	#0,fpcr
	bsr	split
	fmove.l	d0,fp3
	fadd.x	(a1)+,fp3			| e + the first part, exactly
	fmove.x	(a1),fp4
	HORNER	f_ln, 10, fp1, fp0
	fmul.x	fp0,fp1
	fmul.x	fp0,fp1
	lea	f_k(pc),a1
	fmul.x	24(a1),fp1
	fadd.x	fp1,fp4
	fmove.s	fp0,d0				| the rest in two parts, times 1 / ln 2 in two parts
	fmove.s	d0,fp2
	fsub.x	fp2,fp0
	fmul.x	24(a1),fp0
	fadd.x	fp0,fp4
	fmove.x	fp2,fp1
	fmul.x	12(a1),fp1
	fadd.x	fp1,fp4
	fmul.x	(a1),fp2
	fmove.x	fp3,fp1
	fadd.x	fp2,fp3
	fsub.x	fp3,fp1				| what that sum lost
	fadd.x	fp2,fp1
	fadd.x	fp1,fp4
	fmove.x	fp3,fp1				| what has grown in the small part goes to the large one: times y it would be too much for the last series
	fadd.x	fp4,fp3
	fsub.x	fp3,fp1
	fadd.x	fp1,fp4
	fmove.d	72(sp),fp0			| y in two parts, the logarithm in two parts
	fmove.s	fp0,d0
	fmove.s	d0,fp1
	fmul.x	fp0,fp4				| y * the small part
	fmove.s	fp3,d0
	fmove.s	d0,fp5
	fsub.x	fp5,fp3
	fmul.x	fp0,fp3
	fsub.x	fp1,fp0
	fmul.x	fp5,fp0
	fmul.x	fp5,fp1				| the large part of the exponent, exactly
	fmove.x	fp1,fp2
	fabs.x	fp2
	fcmp.w	#1100,fp2
	fbogt	9f
	fmove.x	fp1,fp2
	fmul.w	#32,fp2
	fmove.l	fp2,d0
	fmove.l	d0,fp2
	fmul.s	#0x3d000000,fp2
	fsub.x	fp2,fp1
	fadd.x	fp1,fp0
	fadd.x	fp3,fp0
	fadd.x	fp4,fp0
	fmul.x	f_ln2(pc),fp0
	bsr	scale
	fmove.d	fp0,-(sp)
	movem.l	(sp)+,d0-d1
	fmovem.x (sp)+,fp2-fp6
	fmove.l	(sp)+,fpcr
	movem.l	8(sp),d2-d3
	lea	16(sp),sp
	tst.l	d0
	rts
9:	fmovem.x (sp)+,fp2-fp6
	fmove.l	(sp)+,fpcr
	movem.l	(sp)+,d0-d3
	bra	toint

	.chip	68000
	.even
	FTABLES
