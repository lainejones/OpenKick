| SPDX-License-Identifier: MPL-2.0
| mathtrans.library for OpenKick: roots, angles, powers and logarithms of Motorola's fast floating point numbers, for every 68000. docs/mathtrans.md
| With SINGLE it is mathieeesingtrans.library's integer version (docs/singtrans.md): the same calculation, other numbers; with CPU=20 besides, with the long multiplication of a 68020.
| Inside a number is: d0 the mantissa, 0.5 to 1 with 32 bits; d6.w the exponent; d7 bit 7 the sign, bit 15 "the argument was not allowed" (V flag).
#if CPU == 20
	.chip	68020
	.macro	MULH a, b, r, t
	move.l	\a,\t
	mulu.l	\b,\r:\t
	.endm
#else
	.macro	MULH a, b, r, t			| r = a * b, both 0 to 1; at most 3 units too small. a and t are lost
	move.l	\b,\t
	move.l	\a,\r
	swap	\r
	mulu.w	\r,\t
	swap	\b
	mulu.w	\b,\a
	mulu.w	\b,\r
	swap	\b
	clr.w	\a
	swap	\a
	clr.w	\t
	swap	\t
	add.l	\a,\r
	add.l	\t,\r
	.endm
#endif
	.macro	NORM1				| at most one place to the left
	tst.l	%d0
	bmi.s	.Ln\@
	add.l	%d0,%d0
	subq.w	#1,%d6
.Ln\@:
	.endm
#include "const.S"

	.text
#ifndef SINGLE
	moveq	#-1,%d0				| not a program
	rts

#ifndef TEST
	.word	0x4AFC
romtag:	.long	romtag-2
	.long	_s_end
	.byte	0x80				| RTF_AUTOINIT
	.byte	40				| version
	.byte	9				| NT_LIBRARY
	.byte	0				| priority
	.long	name, id, inittab
name:	.asciz	"mathtrans.library"
id:	.asciz	"mathtrans 40.100 (1.1.2027) OpenKick\r\n"
	.even
inittab: .long	42, vectors, 0, init
vectors:
	.long	open, close, expunge, null
	.long	atan, sin, cos, tan, sincos, sinh, cosh, tanh, exp, log, pow, sqrt, tieee, fieee, asin, acos, log10
	.long	-1
fpuvectors:					| where a 68881 or 68882 is quicker; in the order of the vectors
	.long	fatan, fsin, fcos, ftan, fsincos, fsinh, fcosh, ftanh, fexp, flog, fpow, sqrt, tieee, fieee, fasin, facos, flog10

| a0 the segments, a6 exec
init:	move.l	%a5,-(%sp)
	move.l	%d0,%a5
	move.l	%a0,34(%a5)
	move.l	%a6,38(%a5)
	move.b	#9,8(%a5)			| NT_LIBRARY
	move.b	#6,14(%a5)			| LIBF_SUMUSED | LIBF_CHANGED
	move.l	#(40 << 16) + 100,20(%a5)
	move.l	#name,10(%a5)
	move.l	#id,24(%a5)
	move.w	296(%a6),%d0			| AttnFlags: a 68881, but no 68040 or 68060, they lack these instructions
	and.w	#0x18,%d0
	cmp.w	#0x10,%d0
	bne.s	2f
	lea	fpuvectors(%pc),%a0
	lea	-28(%a5),%a1			| the address in the jump at -30
	moveq	#16,%d0
1:	move.l	(%a0)+,(%a1)
	subq.l	#6,%a1
	dbra	%d0,1b
	cmp.w	#37,20(%a6)
	bcs.s	2f
	jsr	-636(%a6)			| CacheClearU()
2:	move.l	%a5,%d0
	move.l	(%sp)+,%a5
	rts
open:	addq.w	#1,32(%a6)
	bclr	#3,14(%a6)			| LIBB_DELEXP
	move.l	%a6,%d0
	rts
close:	subq.w	#1,32(%a6)
	bne.s	null
	btst	#3,14(%a6)
	beq.s	null
expunge: tst.w	32(%a6)
	beq.s	1f
	bset	#3,14(%a6)
null:	moveq	#0,%d0
	rts
1:	movem.l	%d2/%a5-%a6,-(%sp)
	move.l	%a6,%a5
	move.l	34(%a5),%d2
	move.l	38(%a5),%a6
	move.l	%a5,%a1
	jsr	-252(%a6)			| Remove()
	move.l	%a5,%a1
	moveq	#0,%d0
	move.w	16(%a5),%d0
	sub.l	%d0,%a1
	add.w	18(%a5),%d0
	jsr	-210(%a6)			| FreeMem()
	move.l	%d2,%d0
	movem.l	(%sp)+,%d2/%a5-%a6
	rts
#else
	.globl	_ourcalls, _fpucalls
	.even
_ourcalls: .long atan, sin, cos, tan, sincos, sinh, cosh, tanh, exp, log, pow, sqrt, tieee, fieee, asin, acos, log10
_fpucalls: .long fatan, fsin, fcos, ftan, fsincos, fsinh, fcosh, ftanh, fexp, flog, fpow, sqrt, tieee, fieee, fasin, facos, flog10
#endif
#endif

| ---- parts

#ifdef SINGLE
#if CPU == 20
#define TABLE _str20
#else
#define TABLE _str0
#endif
	.globl	TABLE
	.even
TABLE:	.long	atan, sin, cos, tan, sincos, sinh, cosh, tanh, exp, log, pow, sqrt, same, same, asin, acos, log10
	.set	TOOBIG, 10			| (the number may have an empty bit above)
	.macro	ENTER inf			| Z: it is 0; infinity goes to \inf; what is no number stays that
	movem.l	%d2-%d7/%a2,-(%sp)
	bsr	parts
	bcs	\inf
	.endm
	.macro	PARTS
	.endm
	.macro	SELF				| below 2 ^ -12 the answer is the number itself
	cmp.w	#-12,%d6
	ble	pack
	.endm
	.macro	BELOW0
	bmi	wrong
	.endm

parts:	moveq	#0,%d7
	move.l	%d0,%d6
	swap	%d6
	add.w	%d6,%d6
	bcc.s	1f
	tas	%d7
1:	lsl.l	#8,%d0
	lsr.w	#8,%d6
	beq.s	2f
	cmp.w	#255,%d6
	beq.s	5f
	sub.w	#126,%d6
	or.l	#0x80000000,%d0
	rts
2:	move.w	#-125,%d6			| 0, or below 2 ^ -126
	tst.l	%d0
	beq.s	4f
3:	subq.w	#1,%d6
	add.l	%d0,%d0
	bpl.s	3b
4:	rts
5:	add.l	%d0,%d0
	bne.s	6f
	move	#1,%ccr
	rts
6:	or.l	#0x80000000,%d0
	addq.l	#4,%sp
	bra	join1

| the number put together: rounded to 24 bits
pack:	add.w	#126,%d6
	ble.s	2f
	add.l	#0x80,%d0
	bcc.s	1f
	addq.w	#1,%d6
1:	cmp.w	#255,%d6
	bcc.s	toolarge
join:	add.l	%d0,%d0				| (its highest bit goes, the exponent comes from below, then the sign)
	move.b	%d6,%d0
	ror.l	#8,%d0
	add.b	%d7,%d7
	roxr.l	#1,%d0
leave:	movem.l	(%sp)+,%d2-%d7/%a2
	tst.l	%d0
	rts
2:	neg.w	%d6				| below 2 ^ -126
	addq.w	#1,%d6
	cmp.w	#25,%d6
	bcc.s	zero
	lsr.l	%d6,%d0
	add.l	#0x80,%d0
	lsr.l	#8,%d0
	tst.b	%d7
	bpl.s	leave
	bset	#31,%d0
	bra.s	leave
plusinf: clr.b	%d7
toolarge:
	moveq	#0,%d0
	moveq	#-1,%d6
	bra.s	join1
zero:	moveq	#0,%d0
	moveq	#0,%d6
join1:	move.b	%d6,%d0
	ror.l	#8,%d0
	add.b	%d7,%d7
	roxr.l	#1,%d0
	bra.s	leave
wrong:	move.l	#0x7fffffff,%d0
	bra.s	leave
above0:	tst.b	%d7				| infinity stays, minus infinity is not allowed
	bmi.s	wrong
	bra.s	toolarge
one:	clr.b	%d7
sone:	move.l	#0x80000000,%d0
	moveq	#1,%d6
	bra	pack
same:	tst.l	%d0
	rts
#else
	.set	TOOBIG, 8
	.macro	SELF
	.endm
	.macro	BELOW0
	bpl.s	.Lb\@
	move.w	#0x8000,%d7
.Lb\@:
	.endm
	.macro	ENTER inf				| the number in d0 taken apart; Z: it is 0
	movem.l	%d2-%d7/%a2,-(%sp)
	moveq	#0,%d7
	move.b	%d0,%d7
	moveq	#0x7f,%d6
	and.b	%d0,%d6
	.endm
	.macro	PARTS
	sub.w	#64,%d6
	clr.b	%d0
	.endm

| the number put together: rounded to 24 bits, halves up; too large: the largest and V; too small: 0
pack:	add.l	#0x80,%d0
	bcc.s	1f
	move.l	#0x80000000,%d0
	addq.w	#1,%d6
1:	add.w	#64,%d6
	ble.s	zero
	cmp.w	#127,%d6
	bgt.s	toolarge
	tst.w	%d7
	bmi.s	4f
	and.b	#0x80,%d7
	or.b	%d7,%d6
	move.b	%d6,%d0
	movem.l	(%sp)+,%d2-%d7/%a2
	rts
4:	and.b	#0x80,%d7
	or.b	%d7,%d6
	move.b	%d6,%d0
5:	movem.l	(%sp)+,%d2-%d7/%a2
	tst.b	%d0
	bmi.s	6f
	move	#2,%ccr
	rts
6:	move	#10,%ccr
	rts
toolarge:
	move.l	#0xffffff7f,%d0
	and.b	#0x80,%d7
	or.b	%d7,%d0
	bra.s	5b
wrong:	moveq	#-1,%d0
	bra.s	5b
zero:	tst.w	%d7
	bmi.s	1f
	movem.l	(%sp)+,%d2-%d7/%a2
	moveq	#0,%d0
	rts
1:	movem.l	(%sp)+,%d2-%d7/%a2
	moveq	#0,%d0
	move	#6,%ccr
	rts
one:	move.l	#0x80000000,%d0
	moveq	#1,%d6
	bra.s	pack

#endif

| d0:d1 = d0 * d1, exactly. d2 to d4 are lost
mul64:
#if CPU == 20
	mulu.l	%d0,%d0:%d1
	rts
#else
	move.l	%d0,%d2
	swap	%d2
	move.l	%d1,%d3
	swap	%d3
	move.w	%d0,%d4
	mulu.w	%d1,%d4
	mulu.w	%d2,%d1
	mulu.w	%d3,%d0
	mulu.w	%d3,%d2
	add.l	%d1,%d0
	bcc.s	1f
	add.l	#0x10000,%d2
1:	swap	%d4
	moveq	#0,%d3
	move.w	%d4,%d3
	add.l	%d3,%d0
	bcc.s	1f
	add.l	#0x10000,%d2
1:	move.w	%d0,%d4
	swap	%d4
	move.l	%d4,%d1
	clr.w	%d0
	swap	%d0
	add.l	%d2,%d0
	rts
#endif
#ifdef SINGLE
| d0:d1 = d0:d1 * d4, the upper 64 bits. d2 to d5 are lost
mul96:	move.l	%d4,-(%sp)
	MULH	%d1,%d4,%d5,%d3
	move.l	(%sp)+,%d1
	bsr.s	mul64
	moveq	#0,%d2
	add.l	%d5,%d1
	addx.l	%d2,%d0
	rts
#endif

| d0:d1 with its highest bit up; Z: it is 0
norm64:	tst.l	%d0
	bmi.s	5f
	bne.s	1f
	move.l	%d1,%d0
	beq.s	5f
	moveq	#0,%d1
	sub.w	#32,%d6
1:	cmp.l	#0x10000,%d0
	bcc.s	2f
	swap	%d0
	swap	%d1
	move.w	%d1,%d0
	clr.w	%d1
	sub.w	#16,%d6
2:	tst.l	%d0
	bmi.s	5f
3:	subq.w	#1,%d6
	add.l	%d1,%d1
	addx.l	%d0,%d0
	bpl.s	3b
5:	rts

| d0 = d0 / d1, both 0.5 to 1; d6 is the difference of the exponents. d2 to d4 are lost
div32:	lsr.l	#1,%d0
#if CPU == 20
	roxr.l	#1,%d2
	and.l	#0x80000000,%d2
	addq.w	#1,%d6
	divu.l	%d1,%d0:%d2
	move.l	%d2,%d0
#else
	addq.w	#1,%d6
	move.l	%d1,%d2
	swap	%d2
	divu.w	%d2,%d0
	move.w	%d0,%d4
	move.w	%d0,%d3
	mulu.w	%d1,%d3
	clr.w	%d0
	sub.l	%d3,%d0
	bcc.s	2f
1:	subq.w	#1,%d4
	add.l	%d1,%d0
	bcc.s	1b
2:	divu.w	%d2,%d0
	bvc.s	3f
	moveq	#-1,%d0
3:	swap	%d4
	move.w	%d0,%d4
	move.l	%d4,%d0
#endif
	bmi.s	4f
	add.l	%d0,%d0
	subq.w	#1,%d6
4:	rts

| d0 = the root of d0, 0.25 to 1; within a few units of 2 ^ -32. d1 to d3 and a0 are lost
root32:	move.l	%d0,%d2
	swap	%d2
	lsr.w	#8,%d2
	lea	t_root-64(%pc),%a0
	moveq	#0,%d3
	move.b	(%a0,%d2.w),%d3
	lsl.w	#8,%d3
	move.l	%d0,%d2
	divu.w	%d3,%d2
	bvc.s	1f
	swap	%d3				| near 1 the quotient is above 1: its fraction only
	sub.l	%d3,%d2
	swap	%d3
	divu.w	%d3,%d2
	add.w	%d3,%d2
	bcs.s	4f
	move	#0x10,%ccr
	bra.s	3f
4:	moveq	#-1,%d2
	bra.s	5f
1:	add.w	%d3,%d2
3:	roxr.w	#1,%d2				| 16 good bits
5:	move.w	%d2,%d3
	mulu.w	%d3,%d3
	sub.l	%d3,%d0
	bcs.s	2f
	lsl.l	#7,%d0
	lsl.l	#7,%d0
	divu.w	%d2,%d0
	swap	%d2
	clr.w	%d2
	moveq	#0,%d1
	move.w	%d0,%d1
	add.l	%d1,%d1
	add.l	%d2,%d1
	bcc.s	1f
	moveq	#-1,%d1
1:	move.l	%d1,%d0
	rts
2:	neg.l	%d0
	lsl.l	#7,%d0
	lsl.l	#7,%d0
	divu.w	%d2,%d0
	swap	%d2
	clr.w	%d2
	moveq	#0,%d1
	move.w	%d0,%d1
	add.l	%d1,%d1
	sub.l	%d1,%d2
	move.l	%d2,%d0
	rts

| 2 to the power of d0:d1 * 2 ^ d6, a power below 0 if d7 says so. Out: d0, d6; the sign is gone. d6 is 1000 or more off zero if it cannot fit
power2:	tst.w	%d6
	ble.s	2f
	cmp.w	#TOOBIG,%d6
	bcc	8f
	move.l	%d0,%d2
	moveq	#32,%d3
	sub.w	%d6,%d3
	lsr.l	%d3,%d2				| the whole number
	lsl.l	%d6,%d0
	lsr.l	%d3,%d1
	or.l	%d1,%d0				| and the fraction
	bra.s	3f
2:	moveq	#0,%d2
	neg.w	%d6
	cmp.w	#32,%d6
	bcc	7f
	lsr.l	%d6,%d0
3:	tst.b	%d7
	bpl.s	4f
	neg.l	%d0
	negx.w	%d2
4:	clr.b	%d7
	addq.w	#1,%d2
	move.w	%d2,%d6
	rol.l	#5,%d0
	moveq	#31,%d2
	and.w	%d0,%d2				| the first 5 bits of the fraction: from the table
	add.w	%d2,%d2
	add.w	%d2,%d2
	and.b	#0xe0,%d0
	lea	t_exp(%pc),%a1
	move.l	(%a1,%d2.w),%a1
	move.l	%d0,%d4
	move.l	%d0,%d5
	swap	%d5
	P_EXP
	MULH	%d0,%d4,%d2,%d3
	move.l	%a1,%d4
	MULH	%d2,%d4,%d0,%d3
	lsr.l	#5,%d0
	add.l	%d4,%d0
	bcc.s	5f
	moveq	#-1,%d0
5:	rts
7:	clr.b	%d7				| 1
	move.l	#0x80000000,%d0
	moveq	#1,%d6
	rts
8:	move.w	#1000,%d6
	tst.b	%d7
	bpl.s	9f
	neg.w	%d6
9:	clr.b	%d7
	move.l	#0x80000000,%d0
	rts

| the logarithm to the base 2 of d0, d6, which is above 0. Out: d0, d6, the sign in d7; Z: it is 0
log2:	move.l	%d0,%d2
	swap	%d2
	lsr.w	#8,%d2
	lsr.w	#2,%d2
	lsl.w	#3,%d2
	lea	t_log-256(%pc),%a0
	add.w	%d2,%a0
	cmp.w	#(32 + 28) * 8,%d2
	bcc.s	1f
	subq.w	#1,%d6
1:	move.w	6(%a0),%d2			| c / 128 is about 1 / mantissa
	move.w	%d0,%d3
	mulu.w	%d2,%d3
	lsr.l	#8,%d3
	swap	%d0
	mulu.w	%d2,%d0
	lsl.l	#8,%d0
	add.l	%d3,%d0				| exactly
	clr.b	%d7
	add.l	#0x80000000,%d0			| r: how much more than 1, 2 ^ 31 times
	bpl.s	2f
	neg.l	%d0
	tas	%d7
2:	lsl.l	#4,%d0
	move.l	%d0,%d4
	move.l	%d0,%d5
	swap	%d5
	tst.b	%d7
	bmi	3f
	P_LOGP
	bra.s	4f
3:	P_LOGM
4:	tst.w	%d6
	bne.s	5f
	tst.l	(%a0)
	beq	8f
5:	MULH	%d0,%d4,%d2,%d3
	move.l	%d2,%d3
	lsr.l	#2,%d2
	ror.l	#2,%d3
	and.l	#0xc0000000,%d3
withtable:
	moveq	#0,%d4				| the table's logarithm and this one: d6:d0:d1
	move.l	(%a0)+,%d0
	move.w	(%a0),%d1
	swap	%d1
	clr.w	%d1
	tst.b	%d7
	bmi.s	6f
	add.l	%d3,%d1
	addx.l	%d2,%d0
	addx.w	%d4,%d6
	bra.s	7f
6:	sub.l	%d3,%d1
	subx.l	%d2,%d0
	subx.w	%d4,%d6
7:	clr.b	%d7
	move.w	%d6,%d2
	bpl.s	1f
	tas	%d7
	neg.l	%d1
	negx.l	%d0
	negx.w	%d2
1:	moveq	#0,%d6
	tst.w	%d2
	beq	norm64
2:	addq.w	#1,%d6
	lsr.w	#1,%d2
	roxr.l	#1,%d0
#ifdef SINGLE
	roxr.l	#1,%d1
#endif
	tst.w	%d2
	bne.s	2b
	tst.l	%d0
	rts
8:	move.l	%d0,%d5				| near 1: exact in relation to the small result
	move.l	%d4,%d0
	beq.s	9f
	moveq	#0,%d1
	moveq	#-2,%d6
	bsr	norm64
	MULH	%d0,%d5,%d2,%d3
	move.l	%d2,%d0
	bmi.s	9f
	subq.w	#1,%d6
	add.l	%d0,%d0
9:	rts

| the angle d0, d6 (above 0) in quarter turns. Out: d0, d6, sign: from -0.5 to 0.5; a1 the number of quarter turns that went away
quarters:
	tst.w	%d6
	bmi.s	1f
	bne.s	2f
	cmp.l	#0xc90fdaa2,%d0
	bcc.s	2f
1:	move.l	#0xa2f9836e,%d1			| up to pi / 4
	MULH	%d0,%d1,%d2,%d3
	move.l	%d2,%d0
	NORM1
	clr.b	%d7
	sub.l	%a1,%a1
	rts
2:	move.l	%d5,-(%sp)
	cmp.w	#8,%d6
	bgt.s	5f
	move.l	%d0,%d5				| up to 255: 64 bits of 2 / pi do
	move.l	#0xa2f9836e,%d1
	bsr	mul64
	move.l	#0x4e441529,%d4
	MULH	%d5,%d4,%d2,%d3
	moveq	#0,%d3
	add.l	%d2,%d1
	addx.l	%d3,%d0
	subq.w	#2,%d6				| in whole turns now, only the fraction counts
	beq	7f
	bmi.s	4f
3:	add.l	%d1,%d1
	addx.l	%d0,%d0
	subq.w	#1,%d6
	bne.s	3b
	bra	7f
4:	lsr.l	#1,%d0
	roxr.l	#1,%d1
	addq.w	#1,%d6
	bmi.s	4b
	bra	7f
5:	move.l	%d0,-(%sp)			| any angle: the 96 bits of 2 / pi that make its fraction
	add.w	#30,%d6
	move.w	%d6,%d2
	lsr.w	#5,%d2
	add.w	%d2,%d2
	add.w	%d2,%d2
	lea	t_2pi(%pc),%a0
	add.w	%d2,%a0
	and.w	#31,%d6
	moveq	#32,%d5
	sub.w	%d6,%d5
	movem.l	(%a0),%d0-%d3
	lsr.l	%d5,%d3
	move.l	%d2,%d4
	lsl.l	%d6,%d4
	or.l	%d4,%d3				| the third long
	lsr.l	%d5,%d2
	lsl.l	%d6,%d0
	move.l	%d1,%d4
	lsl.l	%d6,%d4
	or.l	%d4,%d2				| the second
	lsr.l	%d5,%d1
	or.l	%d1,%d0				| the first: only the low long of its product counts
	move.l	(%sp),%d1
	move.l	%d0,%d4
	mulu.w	%d1,%d4
	move.l	%d1,%d5
	swap	%d5
	mulu.w	%d0,%d5
	swap	%d0
	mulu.w	%d1,%d0
	add.w	%d5,%d0
	swap	%d0
	clr.w	%d0
	add.l	%d4,%d0
	move.l	%d0,%a0
	move.l	%d3,%a1
	move.l	%d2,%d0
	bsr	mul64
	add.l	%a0,%d0
	move.l	(%sp)+,%d5
	move.l	%a1,%d4
	MULH	%d5,%d4,%d2,%d3
	moveq	#0,%d3
	add.l	%d2,%d1
	addx.l	%d3,%d0
7:	move.l	(%sp)+,%d5
	add.l	#0x20000000,%d0			| to the nearest quarter
	move.l	%d0,%d2
	rol.l	#2,%d2
	and.w	#3,%d2
	move.w	%d2,%a1
	and.l	#0x3fffffff,%d0
	clr.b	%d7
	sub.l	#0x20000000,%d0
	bpl.s	8f
	tas	%d7
	neg.l	%d1
	negx.l	%d0
8:	moveq	#2,%d6
	bra	norm64

| d4 = (2 * d0, d6) squared, for numbers up to 0.5; d5 the same with the halves exchanged
square:	moveq	#-1,%d3
	sub.w	%d6,%d3
	bmi.s	1f				| 0.5
	cmp.w	#16,%d3
	bcc.s	2f
	move.l	%d0,%d2
	lsr.l	%d3,%d2
square1: move.l	%d2,%d4
	swap	%d4
	mulu.w	%d4,%d2
	mulu.w	%d4,%d4
	lsr.l	#8,%d2
	lsr.l	#7,%d2
	add.l	%d2,%d4
	move.l	%d4,%d5
	swap	%d5
	rts
1:	moveq	#-1,%d4
	moveq	#-1,%d5
	rts
2:	moveq	#0,%d4
	moveq	#0,%d5
	rts

| sine and cosine of d0, d6 quarter turns up to 0.5; d4 and d5 from square. The sine's sign is the angle's
sincore: move.l	%d0,%a0
	P_SIN
	move.l	%a0,%d4
	MULH	%d0,%d4,%d2,%d3
	move.l	%d2,%d0
	addq.w	#1,%d6
	NORM1
	rts
coscore: P_COS
	moveq	#0,%d6
	tst.l	%d0
	bne.s	1f
	move.l	#0x80000000,%d0
	moveq	#1,%d6
1:	rts

| the angle whose tangent is (d0, d6) / (d1, d5), at most 1. Out: d0, d6
angle:	move.w	%d5,%d2
	sub.w	%d6,%d2
	cmp.w	#5,%d2
	bcc.s	1f				| below 1 / 16
	move.l	%d0,%d3
	lsr.l	%d2,%d3				| now it is d3 / d1
	move.l	%d1,%d4
	clr.w	%d4
	swap	%d4
	move.l	%d3,%d2
	clr.w	%d2
	swap	%d2
	lsl.l	#3,%d2
	divu.w	%d4,%d2				| i, the next lower eighth, or half of an eighth more
	move.l	%d2,%a0
	swap	%d2
	add.w	%d2,%d2
	bcs.s	0f
	cmp.w	%d4,%d2
	bcs.s	2f
0:	addq.l	#1,%a0
2:	move.w	%a0,%d2
	bne.s	3f
1:	sub.w	%d5,%d6
	bsr	div32
	bsr	small
	rts
3:	move.w	%d2,%a0				| (x - i / 8) / (1 + x * i / 8) = (8 d3 - i d1) / (8 d1 + i d3)
	move.l	%d3,%d0
	lsl.l	#3,%d0
	move.l	%d1,%d4
	mulu.w	%d2,%d4
	sub.l	%d4,%d0
	move.l	%d1,%d4
	swap	%d4
	mulu.w	%d2,%d4
	swap	%d4
	clr.w	%d4
	sub.l	%d4,%d0
	lsr.l	#4,%d3
	move.w	%d3,%d4
	mulu.w	%d2,%d4
	swap	%d3
	mulu.w	%d2,%d3
	swap	%d3
	clr.w	%d3
	add.l	%d4,%d3
	lsr.l	#1,%d1
	add.l	%d3,%d1				| half of 1 + x * i / 8
	move.l	%d0,-(%sp)			| its sign
	bpl.s	4f
	neg.l	%d0
4:	moveq	#-4,%d6
	move.l	%d1,%d5
	bmi.s	5f
	add.l	%d5,%d5
	addq.w	#1,%d6
5:	moveq	#0,%d1
	bsr	norm64
	beq.s	6f
	move.l	%d5,%d1
	bsr	div32
	bsr.s	small
	neg.w	%d6
	cmp.w	#32,%d6
	bcs.s	6f
	moveq	#0,%d0
6:	lsr.l	%d6,%d0
	add.w	%a0,%a0
	add.w	%a0,%a0
	add.l	#t_atan,%a0
	move.l	(%a0),%d1
	tst.l	(%sp)+
	bpl.s	8f
	neg.l	%d0
8:	add.l	%d1,%d0
	moveq	#0,%d6
	moveq	#0,%d1
	bra	norm64
| the angle itself for a tangent d0, d6 up to 1 / 16 and a little more
small:	move.w	%d6,%d3
	addq.w	#3,%d3
	neg.w	%d3
	cmp.w	#16,%d3
	bcc.s	1f
	move.l	%d0,%d2
	lsr.l	%d3,%d2
	bsr	square1
	move.l	%d0,-(%sp)
	P_ATAN
	move.l	(%sp)+,%d4
	tst.l	%d0
	beq.s	2f
	MULH	%d0,%d4,%d2,%d3
	move.l	%d2,%d0
	NORM1
1:	rts
2:	move.l	%d4,%d0
	rts

| pi / 2 less d0, d6
rest:	moveq	#1,%d2
	sub.w	%d6,%d2
	cmp.w	#32,%d2
	bcs.s	1f
	moveq	#0,%d0
1:	lsr.l	%d2,%d0
	neg.l	%d0
	add.l	#0xc90fdaa2,%d0
	moveq	#1,%d6
	NORM1
	rts

#ifdef SINGLE
	.macro	TIMESK				| times 1 / ln 2
	move.l	%d0,%d4
	move.l	#0xb8aa3b29,%d0
	move.l	#0x5c17f0bc,%d1
	addq.w	#1,%d6
	bsr	mul96
	.endm
#else
	.macro	TIMESK
	move.l	#0xb8aa3b29,%d1			| 1 / ln 2 is twice this
	addq.w	#1,%d6
	bsr	mul64
	.endm
#endif

| ---- the calls

#ifdef SINGLE
sqrt:	cmp.l	#0x00800000,%d0			| the short way for ordinary numbers
	blt	8f
	cmp.l	#0x7f800000,%d0
	bge	8f
	movem.l	%d2-%d4,-(%sp)
	move.l	%d0,%d4
	add.l	#0x3f800000,%d4
	lsr.l	#1,%d4				| the root's exponent; bit 22: one is left over
	lsl.l	#8,%d0
	bset	#31,%d0
	btst	#22,%d4
	bne.s	1f
	lsr.l	#1,%d0
1:	move.l	%d0,%a1
	bsr	root32
	moveq	#0x70,%d1
	sub.b	%d0,%d1
	neg.b	%d1
	cmp.b	#0x20,%d1
	bcs.s	3f
2:	add.l	#0x80,%d0
	lsr.l	#8,%d0
	and.l	#0xff800000,%d4
	add.l	%d4,%d0
	sub.l	#0x00800000,%d0
	movem.l	(%sp)+,%d2-%d4
	tst.l	%d0
	rts
3:	move.b	#0x80,%d0			| near the middle of two numbers: is the square of the middle too large?
	movem.l	%d0/%d4,-(%sp)
	move.l	%d0,%d1
	bsr	mul64
	move.l	%d0,%d1
	movem.l	(%sp)+,%d0/%d4
	cmp.l	%a1,%d1
	bcs.s	2b
	clr.b	%d0
	bra.s	2b
8:
#else
sqrt:
#endif
	ENTER above0
	beq	zero
	PARTS
	tst.b	%d7
	BELOW0
	asr.w	#1,%d6
	bcc.s	2f
	lsr.l	#1,%d0
	addq.w	#1,%d6
2:	move.l	%d0,%d5
	bsr	root32
	moveq	#0x70,%d1
	sub.b	%d0,%d1
	neg.b	%d1
	cmp.b	#0x20,%d1
	bcc	pack
	clr.b	%d0				| near the middle of two numbers: is the square of the middle too large?
	move.b	#0x80,%d0
	move.l	%d0,-(%sp)
	move.l	%d0,%d1
	bsr	mul64
	move.l	(%sp)+,%d1
	cmp.l	%d5,%d0
	bcs.s	3f
	clr.b	%d1
3:	move.l	%d1,%d0
	bra	pack

exp:	ENTER 8f
	beq	one
	PARTS
	TIMESK
	bsr	power2
	bra	pack
#ifdef SINGLE
8:	tst.b	%d7
	bpl	toolarge
	clr.b	%d7
	bra	zero
#endif

log:	move.l	#0xb17217f8,%a1			| ln 2
	bra.s	1f
log10:	move.l	#0x9a209a85,%a1			| lg 2, twice
1:	ENTER above0
	beq.s	8f
	PARTS
	tst.b	%d7
	BELOW0
	move.l	%a1,%a2
	bsr	log2
	beq	zero
	move.l	%a2,%d1
	MULH	%d0,%d1,%d2,%d3
	move.l	%d2,%d0
	NORM1
	move.w	%a2,%d1				| (the lower halves: 0x17f8 and 0x9a85)
	bpl	pack
	subq.w	#1,%d6
	bra	pack
8:	moveq	#-1,%d7				| the logarithm of 0: the largest number below 0
	bra	toolarge

#ifdef SINGLE
| the logarithm to the base 2 like log2, with some 42 bits that count: d0:d1, d6, d7
log2x:	move.l	%d0,%d2
	swap	%d2
	lsr.w	#8,%d2
	lsr.w	#2,%d2
	lsl.w	#3,%d2
	lea	t_log-256(%pc),%a0
	add.w	%d2,%a0
	cmp.w	#(32 + 28) * 8,%d2
	bcc.s	1f
	subq.w	#1,%d6
1:	move.w	6(%a0),%d2
	move.w	%d0,%d3
	mulu.w	%d2,%d3
	lsr.l	#8,%d3
	swap	%d0
	mulu.w	%d2,%d0
	lsl.l	#8,%d0
	add.l	%d3,%d0
	clr.b	%d7
	add.l	#0x80000000,%d0
	bpl.s	2f
	neg.l	%d0
	tas	%d7
2:	lsl.l	#4,%d0				| 2 ^ 35 |r|
	move.l	%d0,%a1
	move.l	%d0,%d4
	move.l	%d0,%d5
	swap	%d5
	tst.b	%d7
	bmi	3f
	P_POWP
	bra	4f
3:	P_POWM
4:	move.l	%d0,-(%sp)
	move.l	%a1,%d0
	move.l	%d0,%d1
	bsr	mul64
	move.l	(%sp)+,%d4
	bsr	mul96				| r ^ 2 times the series, 2 ^ 70 times
	move.l	%d0,%d2
	lsr.l	#4,%d0
	lsr.l	#4,%d1
	ror.l	#4,%d2
	and.l	#0xf0000000,%d2
	or.l	%d2,%d1
	movem.l	%d0-%d1,-(%sp)
	move.l	#0xb8aa3b29,%d0
	move.l	#0x5c17f0bc,%d1
	move.l	%a1,%d4
	bsr	mul96				| r / ln 2, 2 ^ 66 times
	movem.l	(%sp)+,%d2-%d3
	tst.b	%d7
	bmi.s	5f
	sub.l	%d3,%d1
	subx.l	%d2,%d0
	bra.s	6f
5:	add.l	%d3,%d1
	addx.l	%d2,%d0
6:	tst.w	%d6
	bne.s	7f
	tst.l	(%a0)
	bne.s	7f
	moveq	#-2,%d6				| near 1: exact in relation to the small result
	bra	norm64
7:	move.l	%d0,%d2
	move.l	%d1,%d3
	lsr.l	#2,%d3
	ror.l	#2,%d0
	and.l	#0xc0000000,%d0
	or.l	%d0,%d3
	lsr.l	#2,%d2
	bra	withtable

| d0 to the power of d1
pow:	movem.l	%d2-%d7/%a2,-(%sp)
	move.l	%d1,%d2
	add.l	%d2,%d2
	beq	one				| x ^ 0
	cmp.l	#0x3f800000,%d0
	beq	one				| 1 ^ y
	moveq	#0,%d7
	move.l	#0xff000000,%d5
	move.l	%d0,%d3
	add.l	%d3,%d3
	cmp.l	%d5,%d3
	bhi	nanx
	cmp.l	%d5,%d2
	bhi	nany
	beq	yinf
	tst.l	%d0
	bpl.s	3f
	move.l	%d2,%d4				| a number below 0: is y whole, and odd?
	rol.l	#8,%d4
	and.w	#0xff,%d4
	sub.w	#127,%d4
	bmi.s	2f				| below 1
	cmp.w	#23,%d4
	bgt.s	3f				| large: even
	move.l	%d1,%d6
	lsl.l	#8,%d6
	bset	#31,%d6
	lsl.l	%d4,%d6				| the last whole digit is the highest bit now
	add.l	%d6,%d6
	bcc.s	1f
	tas	%d7
1:	tst.l	%d6
	beq.s	3f
2:	tst.l	%d3				| not whole: only for 0 and infinity
	beq.s	1f
	cmp.l	%d5,%d3
	bne	wrong
1:	clr.b	%d7
3:	tst.l	%d3
	beq	xzero
	cmp.l	%d5,%d3
	beq	xinf
	move.w	%d7,%a2
	and.l	#0x7fffffff,%d0
	bsr	parts
	move.l	%d1,-(%sp)
	bsr	log2x
	beq.s	8f
	move.l	(%sp)+,%d4
	bpl.s	4f
	eor.b	#0x80,%d7
4:	move.l	%d4,%d2
	lsl.l	#8,%d4
	bset	#31,%d4
	add.l	%d2,%d2
	rol.l	#8,%d2
	and.w	#0xff,%d2			| (below 2 ^ -126 y counts as 0 here)
	beq.s	9f
	sub.w	#126,%d2
	add.w	%d2,%d6
	bsr	mul96
	bsr	power2
	move.w	%a2,%d7
	bra	pack
8:	addq.l	#4,%sp
9:	move.w	%a2,%d7
	bra	sone
xzero:	not.l	%d1
xinf:	tst.l	%d1
	bmi	zero
	bra	toolarge
yinf:	cmp.l	#0x7f000000,%d3			| 1 or -1
	beq	one
	bcc.s	xinf
	bra.s	xzero
nanx:	bset	#22,%d0
	bra	leave
nany:	move.l	%d1,%d0
	bset	#22,%d0
	bra	leave
#endif
#ifndef SINGLE
| d0 to the power of d1
pow:	ENTER
	beq.s	8f
	PARTS
	tst.b	%d7
	bpl.s	1f
	move.w	#0x8000,%d7
1:	move.l	%d1,%a2
	tst.b	%d1
	beq	9f
	bsr	log2
	beq	9f
	move.l	%a2,%d1
	move.b	%d1,%d2
	eor.b	%d1,%d7
	and.w	#0x7f,%d2
	sub.w	#64,%d2
	add.w	%d2,%d6
	clr.b	%d1
	bsr	mul64
	bsr	power2
	bra	pack
8:	tst.b	%d1				| 0 to some power
	beq.s	9f
	bpl	zero
	moveq	#0,%d7
	bra	toolarge
9:	clr.b	%d7
	bra	one
#endif

sin:	ENTER wrong
	beq	zero
	PARTS
	SELF
	move.l	%d7,%a2
	bsr	quarters
	move.w	%a1,%d1
	bsr.s	turned
	move.l	%a2,%d1
	eor.b	%d1,%d7
	bra	pack
cos:	ENTER wrong
	beq	one
	PARTS
	bsr	quarters
	move.w	%a1,%d1
	addq.w	#1,%d1
	bsr.s	turned
	bra	pack
| the sine of d0, d6 and d1 quarter turns
turned:	btst	#0,%d1
	bne.s	2f
	move.w	%d1,-(%sp)
	bsr	square
	bsr	sincore
1:	btst	#1,1(%sp)
	beq.s	3f
	eor.b	#0x80,%d7
3:	addq.l	#2,%sp
	rts
2:	clr.b	%d7
	move.w	%d1,-(%sp)
	bsr	square
	bsr	coscore
	bra.s	1b

| the cosine to where d1 points
sincos:
#ifdef SINGLE
	move.l	%a0,%d1
	move.l	%d0,%a1
	add.l	%d0,%d0
	cmp.l	#0xff000000,%d0
	bcs.s	2f
	beq.s	1f
	move.l	%a1,%d0
	bset	#22,%d0
	bra.s	3f
1:	move.l	#0x7fffffff,%d0
3:	move.l	%d0,(%a0)
	rts
2:	move.l	%a1,%d0
#endif
	ENTER wrong
	beq.s	9f
	PARTS
	move.l	%d1,-(%sp)
	move.l	%d7,-(%sp)
	bsr	quarters
	move.w	%a1,%a2
	bsr	square
	movem.l	%d0/%d4-%d7,-(%sp)
	bsr	coscore
	move.l	%d0,%a1
	move.w	%d6,%d1
	movem.l	(%sp)+,%d0/%d4-%d7
	movem.l	%d1/%a1,-(%sp)
	bsr	sincore
	movem.l	(%sp)+,%d1/%a1
	move.l	%a1,%d2				| d0, d6, d7 the sine, d2, d1 the cosine
	moveq	#0,%d3
	move.w	%a2,%d4
	btst	#0,%d4
	beq.s	1f
	exg	%d0,%d2
	exg	%d6,%d1
	exg	%d7,%d3
	eor.b	#0x80,%d3
1:	btst	#1,%d4
	beq.s	2f
	eor.b	#0x80,%d7
	eor.b	#0x80,%d3
2:	move.l	(%sp)+,%d4
	eor.b	%d4,%d7
	add.l	#0x80,%d2			| the cosine always fits
	bcc.s	3f
	move.l	#0x80000000,%d2
	addq.w	#1,%d1
3:
#ifdef SINGLE
	add.w	#126,%d1			| (and it is never below 2 ^ -126)
	add.l	%d2,%d2
	move.b	%d1,%d2
	ror.l	#8,%d2
	add.b	%d3,%d3
	roxr.l	#1,%d2
#else
	add.w	#64,%d1
	and.b	#0x80,%d3
	or.b	%d3,%d1
	move.b	%d1,%d2
#endif
	move.l	(%sp)+,%a0
	move.l	%d2,(%a0)
	bra	pack
9:	move.l	%d1,%a0
#ifdef SINGLE
	move.l	#0x3f800000,(%a0)
#else
	move.l	#0x80000041,(%a0)
#endif
	bra	zero

tan:	ENTER wrong
	beq	zero
	PARTS
	SELF
	move.l	%d7,%a2
	bsr	quarters
	bsr	square
	movem.l	%d0/%d4-%d6,-(%sp)
	bsr	coscore
	move.l	%d0,%d1
	move.w	%d6,%d2
	movem.l	(%sp)+,%d0/%d4-%d6
	movem.l	%d1-%d2,-(%sp)
	bsr	sincore
	movem.l	(%sp)+,%d1-%d2
	move.w	%a1,%d3
	btst	#0,%d3
	beq.s	1f
	exg	%d0,%d1
	exg	%d6,%d2
	eor.b	#0x80,%d7
1:	sub.w	%d2,%d6
	move.l	%a2,%d3
	eor.b	%d3,%d7
	bsr	div32
	bra	pack

atan:	ENTER halfpi
	beq	zero
	PARTS
	SELF
	move.l	#0x80000000,%d1
	moveq	#1,%d5
	tst.w	%d6
	ble.s	1f
	exg	%d0,%d1
	exg	%d5,%d6
	bsr	angle
	bsr	rest
	bra	pack
1:	bsr	angle
	bra	pack

| d0, d6: x, not above 1 -> d1, d5: the root of 1 - x * x; x stays. Z: that is 0
other:	movem.l	%d0/%d6,-(%sp)
	cmp.w	#-16,%d6
	ble.s	2f
	move.l	%d0,%d1
	bsr	mul64
	neg.w	%d6
	add.w	%d6,%d6
	moveq	#32,%d3
	sub.w	%d6,%d3
	bmi.s	3f				| x is 1
	move.l	%d0,%d2
	lsl.l	%d3,%d2
	lsr.l	%d6,%d1
	or.l	%d2,%d1
	lsr.l	%d6,%d0
	neg.l	%d1
	negx.l	%d0
	moveq	#0,%d6
	bsr	norm64
	asr.w	#1,%d6
	bcc.s	1f
	lsr.l	#1,%d0
	addq.w	#1,%d6
1:	bsr	root32
	move.l	%d0,%d1
	move.w	%d6,%d5
	movem.l	(%sp)+,%d0/%d6
	rts
2:	move.l	#0x80000000,%d1
	moveq	#1,%d5
3:	movem.l	(%sp)+,%d0/%d6
	rts

| for asin and acos: what 1 and more give. d0, d6
	.macro	UPTO1 isone
	tst.w	%d6
	ble.s	.Lok\@
	subq.w	#1,%d6
	bne	wrong
	cmp.l	#0x80000000,%d0
	bne	wrong
	bra	\isone
.Lok\@:
	.endm
asin:	ENTER wrong
	beq	zero
	PARTS
	SELF
	UPTO1	halfpi
	bsr	other
	cmp.w	%d5,%d6
	bgt.s	2f
	blt.s	1f
	cmp.l	%d1,%d0
	bhi.s	2f
1:	bsr	angle
	bra	pack
2:	exg	%d0,%d1
	exg	%d5,%d6
	bsr	angle
	bsr	rest
	bra	pack
halfpi:	move.l	#0xc90fdaa2,%d0
	moveq	#1,%d6
	bra	pack

acos:	ENTER wrong
#ifdef SINGLE
	bne.s	1f
	clr.b	%d7
	bra.s	halfpi
1:
#else
	beq.s	halfpi
#endif
	PARTS
	UPTO1	5f
	bsr	other
	cmp.w	%d5,%d6
	bgt.s	2f
	blt.s	1f
	cmp.l	%d1,%d0
	bhi.s	2f
1:	bsr	angle
	bsr	rest
	bra.s	3f
2:	exg	%d0,%d1
	exg	%d5,%d6
	bsr	angle
3:	tst.b	%d7
	bpl	pack
	moveq	#2,%d2				| pi less that
	sub.w	%d6,%d2
	cmp.w	#32,%d2
	bcs.s	4f
	moveq	#0,%d0
4:	lsr.l	%d2,%d0
	neg.l	%d0
	add.l	#0xc90fdaa2,%d0
	moveq	#2,%d6
	NORM1
	clr.b	%d7
	bra	pack
5:	tst.b	%d7
	bpl	zero
	clr.b	%d7
	move.l	#0xc90fdaa2,%d0
	moveq	#2,%d6
	bra	pack

| e to the power of (d0, d6) -> d0, d6, and its reciprocal d1, d5 (0 if too small to matter)
both:
#ifndef SINGLE
	move.l	#0xb8aa3b29,%d1
	addq.w	#1,%d6
#endif
	move.b	%d7,-(%sp)
	clr.b	%d7
#ifdef SINGLE
	TIMESK
#else
	bsr	mul64
#endif
	bsr	power2
	move.b	(%sp)+,%d7
	moveq	#0,%d1
	cmp.w	#20,%d6
	bcc.s	1f
	movem.l	%d0/%d6,-(%sp)
	move.l	%d0,%d1
	move.l	#0x80000000,%d0
	neg.w	%d6
	addq.w	#1,%d6
	bsr	div32
	move.l	%d0,%d1
	move.w	%d6,%d5
	movem.l	(%sp)+,%d0/%d6
	move.w	%d6,%d2				| at the same scale
	sub.w	%d5,%d2
	cmp.w	#32,%d2
	bcs.s	2f
	moveq	#0,%d1
1:	rts
2:	lsr.l	%d2,%d1
	rts
| d0, d6 = the sum of both
sum:	add.l	%d1,%d0
	bcc.s	1f
	roxr.l	#1,%d0
	addq.w	#1,%d6
1:	rts
| d0, d6 -> d0, d6: sinh of a number below 0.5
sinhcore: bsr	square
	move.l	%d0,%a0
	P_SINH
	move.l	%a0,%d4
	MULH	%d0,%d4,%d2,%d3
	move.l	%d2,%d0
	addq.w	#1,%d6
	NORM1
	rts

cosh:	ENTER plusinf
	beq	one
	PARTS
	clr.b	%d7
	cmp.w	#7,%d6
	bgt	toolarge
	bsr	both
	bsr	sum
	subq.w	#1,%d6
	bra	pack
sinh:	ENTER toolarge
	beq	zero
	PARTS
	SELF
	tst.w	%d6
	bmi.s	1f
	cmp.w	#7,%d6
	bgt	toolarge
	bsr	both
	sub.l	%d1,%d0
	moveq	#0,%d1
	subq.w	#1,%d6
	bsr	norm64
	bra	pack
1:	bsr	sinhcore
	bra	pack
tanh:	ENTER 3f
	beq	zero
	PARTS
	SELF
	cmp.w	#5,%d6
	bge.s	3f
	tst.w	%d6
	bmi.s	1f
	bsr	both
	move.l	%d0,%d2				| (e ^ x - e ^ -x) / (e ^ x + e ^ -x)
	sub.l	%d1,%d2
	move.l	%d2,-(%sp)
	move.w	%d6,-(%sp)
	bsr	sum
	move.l	%d0,%d5
	move.w	%d6,%d2
	move.w	(%sp)+,%d6
	sub.w	%d2,%d6
	move.l	(%sp)+,%d0
	moveq	#0,%d1
	bsr	norm64
	move.l	%d5,%d1
	bra.s	2f
1:	movem.l	%d0/%d6,-(%sp)
	bsr	both
	bsr	sum
	subq.w	#1,%d6
	move.w	%d6,%d2
	move.l	%d0,%d1
	movem.l	(%sp)+,%d0/%d6
	movem.l	%d1-%d2,-(%sp)
	bsr	sinhcore
	movem.l	(%sp)+,%d1-%d2
	sub.w	%d2,%d6
2:	bsr	div32
	bra	pack
3:	move.l	#0x80000000,%d0
	moveq	#1,%d6
	bra	pack

#ifndef SINGLE
| to and from the IEEE's single precision
tieee:	moveq	#0x7f,%d1
	and.b	%d0,%d1
	beq.s	1f
	add.w	#61,%d1				| the mantissa's highest bit is one more
	tst.b	%d0
	bpl.s	2f
	add.w	#0x100,%d1
2:	swap	%d1
	lsl.l	#7,%d1
	lsr.l	#8,%d0
	add.l	%d1,%d0
	rts
1:	moveq	#0,%d0
	rts
fieee:	move.l	%d0,%d1
	swap	%d1
	add.w	%d1,%d1
	bcs.s	3f
	lsr.w	#8,%d1
	sub.w	#62,%d1
	ble.s	1b
	cmp.w	#127,%d1
	bgt.s	4f
	lsl.l	#8,%d0
	or.l	#0x80000000,%d0
	move.b	%d1,%d0
	rts
3:	lsr.w	#8,%d1
	sub.w	#62,%d1
	ble.s	1b
	cmp.w	#127,%d1
	bgt.s	4f
	lsl.l	#8,%d0
	or.l	#0x80000000,%d0
	add.b	#0x80,%d1
	move.b	%d1,%d0
	rts
4:	cmp.w	#255-62,%d1
	bne.s	5f
	move.l	%d0,%d1
	lsl.l	#8,%d1
	add.l	%d1,%d1
	bne.s	1b				| not a number
5:	tst.l	%d0
	bmi.s	6f
	move.l	#0xffffff7f,%d0
	move	#2,%ccr
	rts
6:	moveq	#-1,%d0
	move	#10,%ccr
	rts

| ---- the same with a 68881 or 68882: by way of the IEEE's format. What it is not made for goes the other way
	.chip	68020/68881
	.macro	FPU name, op, other
\name:	move.b	%d0,%d1
	and.b	#0x7f,%d1
	cmp.b	#\other,%d1
	bcc	\op
	bsr	tieee
	.ifc	\op,exp
	fetox.s	%d0,%fp0
	.else
	f\op\().s %d0,%fp0
	.endif
	fmove.s	%fp0,%d0
	bra	fieee
	.endm
	FPU	fsin, sin, 0x50
	FPU	fcos, cos, 0x50
	FPU	ftan, tan, 0x50
	FPU	fasin, asin, 0x41
	FPU	facos, acos, 0x41
	FPU	fatan, atan, 0x7f
	FPU	fsinh, sinh, 0x48
	FPU	fcosh, cosh, 0x48
	FPU	ftanh, tanh, 0x48
	FPU	fexp, exp, 0x48
flog:	tst.b	%d0
	ble	log
	bsr	tieee
	flogn.s	%d0,%fp0
	fmove.s	%fp0,%d0
	bra	fieee
flog10:	tst.b	%d0
	ble	log10
	bsr	tieee
	flog10.s %d0,%fp0
	fmove.s	%fp0,%d0
	bra	fieee
fpow:	tst.b	%d0
	ble	pow
	move.l	%d1,%a0
	bsr	tieee
	flogn.s	%d0,%fp0
	move.l	%a0,%d0
	bsr	tieee
	fmul.s	%d0,%fp0
	fcmp.s	#0x42800000,%fp0		| 64
	fbgt	2f
	fetox.x	%fp0
	fmove.s	%fp0,%d0
	bra	fieee
2:	move.l	#0xffffff7f,%d0
	move	#2,%ccr
	rts
fsincos: move.l	%d1,%a0
	move.b	%d0,%d1
	and.b	#0x7f,%d1
	cmp.b	#0x50,%d1
	bcc.s	1f
	bsr	tieee
	fsincos.s %d0,%fp1:%fp0
	fmove.s	%fp1,%d0
	bsr	fieee
	move.l	%d0,(%a0)
	fmove.s	%fp0,%d0
	bra	fieee
1:	move.l	%a0,%d1
	bra	sincos
	.chip	68000
#endif

	TABLES
#ifdef SINGLE
	MOREPI
#endif
	.even
