| SPDX-License-Identifier: MPL-2.0
| mathieeesingtrans.library with an FPU: a 68881 or 68882 has the functions itself; for a 68040 or 68060, which only add, multiply, divide and take roots, there are short series.
| Special numbers, and those out of the range named at CHECK, go to the integer version (mathtrans/ftr.S with SINGLE). FPCR is 0 (64 bits, to the nearest) while calculating.
#include "const.S"
	.text
	.globl	_strfpu, _strfpx
	.even
_strfpu: .long	satan, ssin, scos, stan, ssincos, ssinh, scosh, stanh, sexp, slog, spow, ssqrt, same, same, sasin, sacos, slog10
_strfpx: .long	xatan, xsin, xcos, xtan, xsincos, xsinh, xcosh, xtanh, xexp, xlog, xpow, ssqrt, same, same, xasin, xacos, xlog10

	.macro	INTEGER	n
	move.l	_str0+4*\n,a1
	jmp	(a1)
	.endm
same:	tst.l	d0
	rts

	.macro	CHECK	lo, hi, n		| the rest is for |x| from lo to below hi
	move.l	d0,d1
	bclr	#31,d1
	.if	\lo
	cmp.l	#\lo,d1
	bcs.s	1f
	.endif
	cmp.l	#\hi,d1
	bcs.s	2f
1:	INTEGER	\n
2:
	.endm
	.macro	SELF	hi, n			| the same, but below 2 ^ -12 the answer is the number itself
	move.l	d0,d1
	bclr	#31,d1
	cmp.l	#\hi,d1
	bcs.s	1f
	INTEGER	\n
1:	cmp.l	#0x39800000,d1
	bcc.s	2f
	tst.l	d0
	rts
2:
	.endm
	.macro	POSITIVE n			| 2 ^ -126 and up
	cmp.l	#0x00800000,d0
	blt.s	1f
	cmp.l	#0x7f800000,d0
	blt.s	2f
1:	INTEGER	\n
2:
	.endm
	.macro	ANSWER
	fmove.s	fp0,d0
	tst.l	d0
	rts
	.endm

| ---- 68881 and 68882

	.chip	68020/68881
	.macro	OWN	op, hi, n
	CHECK	0, \hi, \n
	\op\().s d0,fp0
	ANSWER
	.endm
satan:	OWN	fatan, 0x7f800000, 0
ssin:	SELF	0x45800000, 1			| (the chip has too few digits of pi for large angles)
	fsin.s	d0,fp0
	ANSWER
scos:	OWN	fcos, 0x45800000, 2
stan:	OWN	ftan, 0x45800000, 3
ssinh:	OWN	fsinh, 0x43000000, 5
scosh:	OWN	fcosh, 0x43000000, 6
stanh:	OWN	ftanh, 0x43000000, 7
sexp:	OWN	fetox, 0x43000000, 8
sasin:	OWN	fasin, 0x3f800000, 14
sacos:	OWN	facos, 0x3f800000, 15
ssincos: CHECK	0x33000000, 0x45800000, 4
	fsincos.s d0,fp1:fp0
	fmove.s	fp1,(a0)
	ANSWER
slog:	POSITIVE 9
	flogn.s	d0,fp0
	ANSWER
slog10:	POSITIVE 16
	flog10.s d0,fp0
	ANSWER
ssqrt:	POSITIVE 11
	fsqrt.s	d0,fp0
	ANSWER
	.macro	POWER				| ordinary numbers only, and x above 0
	cmp.l	#0x00800000,d0
	blt.s	1f
	cmp.l	#0x7f800000,d0
	bge.s	1f
	move.l	d1,a1
	bclr	#31,d1
	cmp.l	#0x00800000,d1
	bcs.s	2f
	cmp.l	#0x7f800000,d1
	bcs.s	3f
2:	move.l	a1,d1
1:	INTEGER	10
3:
	.endm
spow:	POWER
	fmove.l	fpcr,-(sp)
	moveq	#0,d1
	fmove.l	d1,fpcr
	flogn.s	d0,fp0
	move.l	a1,d1
	fmul.s	d1,fp0
	fabs.x	fp0,fp1
	fcmp.s	#0x43000000,fp1
	fbogt	4f
	fetox.x	fp0
	fmove.l	(sp)+,fpcr
	ANSWER
4:	fmove.l	(sp)+,fpcr
	move.l	a1,d1
	INTEGER	10

| ---- 68040 and 68060

	.chip	68040
	.macro	ENTER	regs
	fmove.l	fpcr,-(sp)
	.ifnb	\regs
	fmovem.x \regs,-(sp)
	.endif
	moveq	#0,d1
	fmove.l	d1,fpcr
	fmove.s	d0,fp0
	.endm
	.macro	LEAVE	regs
	fmove.s	fp0,d0
	.ifnb	\regs
	fmovem.x (sp)+,\regs
	.endif
	fmove.l	(sp)+,fpcr
	tst.l	d0
	rts
	.endm
| \a = the polynomial at \p, \n numbers, of \z; a1 is lost
	.macro	HORNER	p, n, a, z
	lea	\p(pc),a1
	fmove.d	(a1)+,\a
	.rept	\n-1
	fmul.x	\z,\a
	fadd.d	(a1)+,\a
	.endr
	.endm

| fp0 less d0 times pi / 2; fp1 its square; fp2 is lost
turn:	lea	f_2pi(pc),a1
	fmove.d	(a1)+,fp1
	fmul.x	fp0,fp1
	fmove.l	fp1,d0
	tst.l	d0
	beq.s	1f
	fmove.l	d0,fp1
	fmove.d	(a1)+,fp2
	fmul.x	fp1,fp2
	fsub.x	fp2,fp0
	fmul.d	(a1),fp1
	fsub.x	fp1,fp0
1:	fmove.x	fp0,fp1
	fmul.x	fp1,fp1
	rts
| fp2 = the sine or cosine of fp0
sine:	HORNER	f_sin, 4, fp2, fp1
	fmul.x	fp1,fp2
	fmul.x	fp0,fp2
	fadd.x	fp0,fp2
	rts
cosine:	HORNER	f_cos, 5, fp2, fp1
	fmul.x	fp1,fp2
	fadd.w	#1,fp2
	rts
| and of d0 quarters more
quarter: btst	#0,d0
	bne.s	1f
	bsr.s	sine
	bra.s	2f
1:	bsr.s	cosine
2:	btst	#1,d0
	beq.s	3f
	fneg.x	fp2
3:	rts

xsin:	SELF	0x47800000, 1
	ENTER	fp2
	bsr	turn
	bsr.s	quarter
	fmove.x	fp2,fp0
	LEAVE	fp2
xcos:	CHECK	0x33000000, 0x47800000, 2
	ENTER	fp2
	bsr	turn
	addq.w	#1,d0
	bsr	quarter
	fmove.x	fp2,fp0
	LEAVE	fp2
xsincos: CHECK	0x33000000, 0x47800000, 4
	ENTER	fp2
	bsr	turn
	addq.w	#1,d0
	bsr	quarter
	fmove.s	fp2,(a0)
	subq.w	#1,d0
	bsr	quarter
	fmove.x	fp2,fp0
	LEAVE	fp2
xtan:	SELF	0x47800000, 3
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
	fneg.x	fp2,fp0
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
	HORNER	f_atan, 3, fp0, fp1
	fmul.x	fp1,fp0
	fmul.x	fp2,fp0
	fadd.x	fp2,fp0
	lea	f_atn(pc),a1
	fadd.d	(a1,d0.l*8),fp0
	subq.w	#1,d1
	bcs.s	5f
	beq.s	4f
	subq.w	#1,d1
	bne.s	3f
	fneg.x	fp0
3:	fadd.d	f_pi2(pc),fp0
	rts
4:	fneg.x	fp0
	fadd.d	f_pi(pc),fp0
5:	rts
	.macro	SIGNED				| and the sign of a0
	move.l	a0,d0
	bpl.s	.Lp\@
	fneg.x	fp0
.Lp\@:
	.endm

xatan:	SELF	0x5f000000, 0
	move.l	d0,a0
	ENTER	fp2-fp3
	fabs.x	fp0
	fmove.w	#1,fp1
	bsr	angle
	SIGNED
	LEAVE	fp2-fp3
| fp1 = the root of 1 - fp0 ^ 2; fp2 is lost
other:	fmove.w	#1,fp1
	fsub.x	fp0,fp1
	fmove.w	#1,fp2
	fadd.x	fp0,fp2
	fmul.x	fp2,fp1
	fsqrt.x	fp1
	rts
xasin:	SELF	0x3f800000, 14
	move.l	d0,a0
	ENTER	fp2-fp3
	fabs.x	fp0
	bsr.s	other
	bsr	angle
	SIGNED
	LEAVE	fp2-fp3
xacos:	CHECK	0x33000000, 0x3f800000, 15
	move.l	d0,a0
	ENTER	fp2-fp3
	fabs.x	fp0
	bsr	other
	fmove.x	fp0,fp2
	fmove.x	fp1,fp0
	fmove.x	fp2,fp1
	move.l	a0,d0
	bpl.s	1f
	moveq	#1,d1
1:	bsr	angle
	LEAVE	fp2-fp3

| fp0 = e ^ fp0; or, at scale, 2 ^ (d0 / 32) * e ^ fp0 with that being at most 1 / 90. fp1, d0, d1 and a1 are lost
power:	lea	f_32ln(pc),a1
	fmove.d	(a1)+,fp1
	fmul.x	fp0,fp1
	fmove.l	fp1,d0
	fmove.l	d0,fp1
	fmul.d	(a1),fp1
	fsub.x	fp1,fp0
scale:	HORNER	f_exp, 4, fp1, fp0
	fmul.x	fp0,fp1
	moveq	#31,d1
	and.w	d0,d1
	lea	f_exp2(pc),a1
	fmove.d	(a1,d1.l*8),fp0
	fmul.x	fp0,fp1
	fadd.x	fp1,fp0
	asr.l	#5,d0
	beq.s	1f
	add.w	#127,d0				| (-126 to 126)
	swap	d0
	clr.w	d0
	lsl.l	#7,d0
	fmul.s	d0,fp0
1:	rts

xexp:	CHECK	0x33000000, 0x42ae0000, 8	| 87
	ENTER
	bsr	power
	LEAVE
| fp2 = the hyperbolic sine for |x| up to 1/2; fp1 is lost
smallh:	fmove.x	fp0,fp1
	fmul.x	fp1,fp1
	HORNER	f_sinh, 4, fp2, fp1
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
xsinh:	SELF	0x42ae0000, 5
	move.l	d0,a0
	ENTER	fp2
	bclr	#31,d0
	cmp.l	#0x3f000000,d0
	bcc.s	1f
	bsr	smallh
	fmove.x	fp2,fp0
	bra.s	2f
1:	bsr.s	pair
	fsub.x	fp1,fp0
	fmul.s	#0x3f000000,fp0
	SIGNED
2:	LEAVE	fp2
xcosh:	CHECK	0x33000000, 0x42ae0000, 6
	ENTER
	bsr	pair
	fadd.x	fp1,fp0
	fmul.s	#0x3f000000,fp0
	LEAVE
xtanh:	SELF	0x41200000, 7
	move.l	d0,a0
	ENTER	fp2
	bclr	#31,d0
	cmp.l	#0x3f000000,d0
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
	SIGNED
2:	LEAVE	fp2

| fp0 = log2(d0), above 0; fp1, fp2, d0, d1 and a1 are lost
lg2:	move.l	d0,d1
	swap	d1
	lsr.w	#7,d1
	sub.w	#127,d1
	ext.l	d1
	fmove.l	d1,fp2
	and.l	#0x7fffff,d0
	move.l	d0,d1
	or.l	#0x3f800000,d0
	fmove.s	d0,fp0
	lsr.l	#8,d1
	lsr.l	#6,d1
	and.l	#0x1f0,d1			| the first 5 bits, times 16
	lea	f_log2(pc),a1
	add.l	d1,a1
	fadd.d	(a1)+,fp2
	fmul.d	(a1),fp0
	fsub.w	#1,fp0				| exactly
	HORNER	f_log, 6, fp1, fp0
	fmul.x	fp1,fp0
	fadd.x	fp2,fp0
	rts
xlog:	POSITIVE 9
	ENTER	fp2
	bsr	lg2
	fmul.d	f_ln2(pc),fp0
	LEAVE	fp2
xlog10:	POSITIVE 16
	ENTER	fp2
	bsr	lg2
	fmul.d	f_lg(pc),fp0
	LEAVE	fp2
xpow:	POWER
	move.l	a1,a0
	move.l	d0,-(sp)
	ENTER	fp2
	bsr	lg2
	move.l	a0,d1
	fmul.s	d1,fp0
	fabs.x	fp0,fp1
	fcmp.w	#125,fp1
	fbogt	1f
	fmove.x	fp0,fp1
	fmul.w	#32,fp1
	fmove.l	fp1,d0
	fmove.l	d0,fp1
	fmul.s	#0x3d000000,fp1
	fsub.x	fp1,fp0
	fmul.d	f_ln2(pc),fp0
	bsr	scale
	fmovem.x (sp)+,fp2
	fmove.l	(sp)+,fpcr
	addq.l	#4,sp
	ANSWER
1:	fmovem.x (sp)+,fp2
	fmove.l	(sp)+,fpcr
	move.l	(sp)+,d0
	move.l	a0,d1
	INTEGER	10

	.chip	68000
	.even
	FTABLES
