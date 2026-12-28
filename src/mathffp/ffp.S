| SPDX-License-Identifier: MPL-2.0
| mathffp.library for OpenKick: Motorola's fast floating point, for every 68000. docs/mathffp.md
| A number: bits 31-8 the mantissa, its highest bit always 1 (0.5 to 1); bit 7 the sign; bits 6-0 the exponent, 64 more than it is. An exponent byte of 0 is zero.
| Every call leaves the condition codes of its result. d2 and more are saved in a0 and a1, which is quicker than the stack; exg does not touch the condition codes.
	.text
	moveq	#-1,%d0				| not a program
	rts

	.globl	_romtag, _ourcalls
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_s_end
	.byte	0x81				| RTF_AUTOINIT | RTF_COLDSTART
	.byte	40				| version
	.byte	9				| NT_LIBRARY
	.byte	0				| priority
	.long	name, id, inittab
name:	.asciz	"mathffp.library"
id:	.asciz	"mathffp 40.100 (1.1.2027) OpenKick\r\n"
	.even
inittab: .long	34, vectors, 0, init
vectors:
	.word	-1				| offsets from here
	.word	open-vectors, close-vectors, null-vectors, null-vectors
	.word	fix-vectors, flt-vectors, cmp-vectors, tst-vectors, abs-vectors, neg-vectors
	.word	add-vectors, sub-vectors, mul-vectors, div-vectors, floor-vectors, ceil-vectors
	.word	-1
#ifdef TEST
	.even
_ourcalls: .long fix, flt, cmp, tst, abs, neg, add, sub, mul, div, floor, ceil
#endif

init:	move.l	%d0,%a0
	move.b	#9,8(%a0)			| NT_LIBRARY
	move.b	#6,14(%a0)			| LIBF_SUMUSED | LIBF_CHANGED
	move.l	#(40 << 16) + 100,20(%a0)
	lea	name(%pc),%a1
	move.l	%a1,10(%a0)
	lea	id(%pc),%a1
	move.l	%a1,24(%a0)
	rts
open:	addq.w	#1,32(%a6)
	move.l	%a6,%d0
	rts
close:	subq.w	#1,32(%a6)
null:	moveq	#0,%d0
	rts

abs:	and.b	#0x7f,%d0
	rts
neg:	tst.b	%d0
	beq.s	1f
	eor.b	#0x80,%d0
1:	rts

| a number in d1!
tst:	tst.b	%d1
	beq	zero
	bmi.s	1f
	moveq	#1,%d0
	rts
1:	moveq	#-1,%d0
	rts

| the condition codes compare d0 with d1, the result d1 with d0. That is how it always was
cmp:	tst.b	%d0
	bpl.s	1f
	tst.b	%d1
	bpl.s	1f
	cmp.b	%d0,%d1				| both below zero
	bne.s	2f
	cmp.l	%d0,%d1
	bra.s	2f
1:	cmp.b	%d1,%d0
	bne.s	2f
	cmp.l	%d1,%d0
2:	beq.s	4f
	bgt.s	3f
	move.w	#1,%a0				| to an address register: the condition codes stay
	exg	%a0,%d0
	rts
3:	move.w	#-1,%a0
	exg	%a0,%d0
	rts
4:	moveq	#0,%d0
	rts

| to a whole number, cut off
fix:	move.b	%d0,%d1
	beq.s	zero
	bmi.s	2f
	clr.b	%d0
	sub.b	#96,%d1
	bcc.s	4f
	neg.b	%d1				| 1 and more places to the right
	cmp.b	#16,%d1
	bcs.s	1f
	clr.w	%d0
	swap	%d0
	sub.b	#16,%d1
	cmp.b	#16,%d1
	bcc.s	zero
1:	lsr.l	%d1,%d0
	rts
2:	clr.b	%d0
	sub.b	#0x80+96,%d1
	bhi.s	5f
	neg.b	%d1
	cmp.b	#16,%d1
	bcs.s	3f
	clr.w	%d0
	swap	%d0
	sub.b	#16,%d1
	cmp.b	#16,%d1
	bcc.s	zero
3:	lsr.l	%d1,%d0
	neg.l	%d0
	bpl.s	6f				| -2 ^ 31 and some more
	tst.l	%d0				| exactly -2 ^ 31 is no overflow
	rts
6:	beq.s	zero
	bra.s	5f
4:	move.l	#0x7fffffff,%d0			| too large: the largest, and V
	move	#2,%ccr
	rts
5:	move.l	#0x80000000,%d0
	move	#10,%ccr
	rts
zero:	moveq	#0,%d0
	rts

flt:	tst.l	%d0
	beq.s	zero
	bmi.s	1f
	moveq	#0x60,%d1			| 2 ^ 32
	bra.s	2f
1:	moveq	#-0x20,%d1			| 0xe0: with the sign
	neg.l	%d0
	bmi.s	4f				| -2 ^ 31
2:	cmp.l	#0x10000,%d0
	bcc.s	3f
	swap	%d0
	sub.w	#16,%d1
3:	cmp.l	#0x1000000,%d0
	bcc.s	3f
	lsl.l	#8,%d0
	subq.w	#8,%d1
3:	tst.l	%d0
	bmi.s	4f
	subq.w	#1,%d1
5:	add.l	%d0,%d0
	dbmi	%d1,5b
4:	add.l	#0x80,%d0
	bcc.s	1f
	roxr.l	#1,%d0
	addq.b	#1,%d1
1:	move.b	%d1,%d0
	rts

sub:	tst.b	%d1
	beq.s	have0
	eor.b	#0x80,%d1
add:	move.l	%d3,%a1
	move.l	%d2,%a0
	move.b	%d1,%d3
	beq.s	back0
	move.b	%d0,%d2
	beq.s	back1
	eor.b	%d3,%d2
	bmi	differ
	move.b	%d0,%d2				| the same sign: the bytes differ like the exponents
	sub.b	%d3,%d2
	bcc.s	1f
	exg	%d0,%d1
	neg.b	%d2
1:	cmp.b	#24,%d2
	bcc.s	back0				| d1 is too small to count
	move.b	%d0,%d3				| sign and exponent of the sum
	clr.b	%d0
	clr.b	%d1
	cmp.b	#16,%d2
	bcs.s	1f
	clr.w	%d1
	swap	%d1
	sub.b	#16,%d2
1:	lsr.l	%d2,%d1
	add.l	#0x80,%d1			| 3.1 rounds the smaller number, not the sum
	clr.b	%d1
	add.l	%d1,%d0
	bcc.s	1f
	roxr.l	#1,%d0
	addq.b	#1,%d3
	move.b	%d3,%d2
	add.b	%d2,%d2
	beq.s	toolarge
1:	move.b	%d3,%d0
	exg	%a0,%d2
	exg	%a1,%d3
	rts
back1:	move.l	%d1,%d0
back0:	exg	%a0,%d2
	exg	%a1,%d3
have0:	tst.b	%d0
	beq	zero
	rts
toolarge:
	subq.b	#1,%d3				| the largest number with this sign
	exg	%a0,%d2
largest: move.l	#0xffffff7f,%d0
	tst.b	%d3
	bpl.s	1f
	moveq	#-1,%d0
	exg	%a1,%d3
	move	#10,%ccr			| N V
	rts
1:	exg	%a1,%d3
	move	#2,%ccr
	rts

differ:	eor.b	#0x80,%d3
	move.b	%d0,%d2
	sub.b	%d3,%d2
	beq.s	3f
	bcc.s	1f
	exg	%d0,%d1
	neg.b	%d2
1:	cmp.b	#24,%d2
	bcc.s	back0
	move.b	%d0,%d3
	clr.b	%d0
	clr.b	%d1
	cmp.b	#16,%d2
	bcs.s	1f
	clr.w	%d1
	swap	%d1
	sub.b	#16,%d2
1:	lsr.l	%d2,%d1
	sub.l	%d1,%d0
	add.l	#0x80,%d0
	bmi.s	9f
	clr.b	%d0
	bra.s	4f
3:	move.b	%d0,%d3				| the same exponent: nothing to round
	clr.b	%d0
	move.b	%d1,%d2
	clr.b	%d1
	sub.l	%d1,%d0
	beq.s	8f
	bcc.s	4f
	neg.l	%d0
	move.b	%d2,%d3
4:	tst.l	%d0
	bmi.s	9f
	moveq	#1,%d2				| how far to the left
	add.l	%d0,%d0
	bmi.s	7f
	cmp.l	#0x10000,%d0
	bcc.s	5f
	swap	%d0
	moveq	#17,%d2
	tst.l	%d0
	bmi.s	7f
5:	addq.w	#1,%d2
	add.l	%d0,%d0
	bpl.s	5b
7:	move.b	%d3,%d1
	and.b	#0x7f,%d1
	cmp.b	%d2,%d1
	bls.s	8f				| too small a number
	sub.b	%d2,%d3
9:	move.b	%d3,%d0
	exg	%a0,%d2
	exg	%a1,%d3
	rts
8:	move.l	%a0,%d2
	move.l	%a1,%d3
	moveq	#0,%d0
	rts

| the sum of the two low bytes less 64 is the product's low byte, sign and all, if the exponent fits; if not: mulslow
mul:	move.l	%d2,%a0
	move.b	%d0,%d2
	beq	none
	tst.b	%d1
	beq	none
	move.l	%d3,%a1
	eor.b	%d1,%d2
	add.b	%d1,%d0
	eor.b	%d0,%d2				| bit 7: the exponents' sum is 128 or more
	move.b	%d0,%d3
	add.b	%d3,%d3
	eor.b	%d3,%d2				| and that and bit 6 must differ
	bpl	mulslow
	cmp.b	#-126,%d3
	ble	mulslow				| the result's exponent is 0 or 1 before the rounding
	sub.b	#64,%d0
	move.b	%d0,-(%sp)
	clr.b	%d0
	clr.b	%d1
	move.w	%d0,%d2
	beq.s	3f
	move.w	%d1,%d3
	beq.s	2f
	swap	%d0
	swap	%d1
	mulu.w	%d3,%d2				| the lowest part, 16 bits of it count
	clr.w	%d2
	swap	%d2
	mulu.w	%d0,%d3
	add.l	%d2,%d3
	move.l	%d0,%d2
	swap	%d2
	mulu.w	%d1,%d2
	mulu.w	%d1,%d0
	add.l	%d2,%d3
	bcc.s	1f
	add.l	#0x10000,%d0
1:	clr.w	%d3
	swap	%d3
	add.l	%d3,%d0
	bra.s	round
2:	swap	%d0
	swap	%d1
	mulu.w	%d1,%d2
	mulu.w	%d1,%d0
	clr.w	%d2
	swap	%d2
	add.l	%d2,%d0
	bra.s	round
3:	move.w	%d1,%d3
	swap	%d0
	swap	%d1
	mulu.w	%d0,%d3
	mulu.w	%d1,%d0
	clr.w	%d3
	swap	%d3
	add.l	%d3,%d0
| d0 mantissa, 0.25 to 1; on the stack sign and exponent; d2 and d3 in a0 and a1
round:	move.b	(%sp)+,%d1
	tst.l	%d0
	bmi.s	1f
	add.l	%d0,%d0
	subq.b	#1,%d1
	move.b	%d1,%d2
	add.b	%d2,%d2
	beq.s	none1				| too small
1:	tst.b	%d0
	bpl.s	1f
	add.l	#0x80,%d0
	bcc.s	1f
	move.l	#0x80000000,%d0
	addq.b	#1,%d1
	move.b	%d1,%d2
	add.b	%d2,%d2
	beq.s	3f
1:	move.b	%d1,%d0
	exg	%a0,%d2
	exg	%a1,%d3
	rts
none1:	move.l	%a1,%d3
none:	move.l	%a0,%d2
	moveq	#0,%d0
	rts
3:	move.b	%d1,%d3
	subq.b	#1,%d3
	exg	%a0,%d2
	bra	largest

| near the ends of the range: the exponent with more than 7 bits
mulslow: sub.b	%d1,%d0				| as it was
	move.l	%a0,%d2
	move.l	%a1,%d3
	movem.l	%d2-%d5,-(%sp)
	moveq	#0x7f,%d2
	move.w	%d2,%d3
	and.b	%d0,%d2
	and.b	%d1,%d3
	add.w	%d3,%d2
	sub.w	#64,%d2
	move.w	%d2,%a1				| the exponent
	move.b	%d0,%d4
	eor.b	%d1,%d4
	move.w	%d4,%a0				| the sign, bit 7
	moveq	#0x40,%d2			| the mantissas by the way above, with exponents that fit
	move.b	%d2,%d0
	move.b	%d2,%d1
	move.l	%a0,-(%sp)
	move.l	%a1,-(%sp)
	bsr	mul
	move.l	(%sp)+,%d2
	move.l	(%sp)+,%d3
	moveq	#0x7f,%d1			| 0x40, 0x3f or 0x41
	and.b	%d0,%d1
	sub.w	#0x40,%d1
	add.w	%d1,%d2
	clr.b	%d0
finish:	tst.l	%d0				| d0 mantissa, 0.25 to 1; d2 exponent; d3 the sign in bit 7; d2 to d5 on the stack
	bmi.s	1f
	add.l	%d0,%d0
	subq.w	#1,%d2
1:	add.l	#0x80,%d0
	bcc.s	1f
	roxr.l	#1,%d0
	addq.w	#1,%d2
1:	tst.w	%d2
	ble.s	2f
	cmp.w	#127,%d2
	bgt.s	3f
	and.b	#0x80,%d3
	or.b	%d3,%d2
	move.b	%d2,%d0
	movem.l	(%sp)+,%d2-%d5
	rts
2:	movem.l	(%sp)+,%d2-%d5
	moveq	#0,%d0
	rts
3:	move.b	%d3,%d1
	movem.l	(%sp)+,%d2-%d5
huge:	move.l	%d3,%a1
	move.b	%d1,%d3
	bra	largest

| d0 / d1. By zero (3.1 crashed): the largest number, also for 0 / 0
div:	tst.b	%d1
	beq	9f
	move.l	%d2,%a0
	move.b	%d0,%d2
	beq	none
	move.l	%d3,%a1
	eor.b	%d1,%d2
	sub.b	%d1,%d0
	eor.b	%d0,%d2				| bit 7: the difference of the exponents is negative
	move.b	%d0,%d3
	add.b	%d3,%d3
	eor.b	%d3,%d2				| and that and bit 6 must be the same
	bmi	divslow
	add.b	#65,%d0
	move.b	%d0,%d2
	add.b	%d2,%d2
	beq	divslow1			| 128
	move.l	%d1,%d2
	bpl	8f				| no number, and perhaps a zero for divu
	move.b	%d0,-(%sp)
	clr.b	%d0
	clr.b	%d1
	lsr.l	#1,%d0				| smaller than the divisor now
	swap	%d2
	divu.w	%d2,%d0				| 16 bits of the result, too many by 2 at most
	tst.w	%d1
	beq.s	5f				| a short divisor: all is exact
	move.w	%d0,%d3
	mulu.w	%d1,%d3
	swap	%d0				| d0: 16 bits, the rest
	move.l	%d4,-(%sp)
	move.l	%d0,%d4
	swap	%d0
	clr.w	%d0				| the rest with 16 zeros behind
	swap	%d4				| d4.w: the 16 bits
	sub.l	%d3,%d0
	bcc.s	2f
1:	subq.w	#1,%d4
	add.l	%d1,%d0
	bcc.s	1b
2:	swap	%d4				| room for 16 more
	divu.w	%d2,%d0
	bvs.s	4f
	move.w	%d0,%d4
	moveq	#0x3e,%d3			| too many by 2 at most: of no consequence unless the bits below the rounding are 0 or 1
	and.b	%d0,%d3
	beq.s	3f
6:	move.l	%d4,%d0
	move.l	(%sp)+,%d4
	bra	round
3:	move.w	%d4,%d3
	mulu.w	%d1,%d3
	clr.w	%d0
	sub.l	%d3,%d0
	bcc.s	6b
3:	subq.w	#1,%d4
	add.l	%d1,%d0
	bcc.s	3b
	bra.s	6b
4:	move.w	#0xffff,%d4			| the rest begins like the divisor: 65535 or a little less
	move.w	%d1,%d3
	mulu.w	%d4,%d3
	move.l	%d1,%d2				| the rest less 65535 times the upper half
	clr.w	%d2
	sub.l	%d2,%d0
	swap	%d2
	add.l	%d2,%d0
	cmp.l	#0x10000,%d0
	bcc.s	6b
	swap	%d0
	sub.l	%d3,%d0
	bcc.s	6b
	bra.s	3b
5:	moveq	#0,%d3
	move.w	%d0,%d3
	swap	%d3
	clr.w	%d0
	divu.w	%d2,%d0
	move.w	%d0,%d3
	move.l	%d3,%d0
	bra	round

divslow1: sub.b	#65,%d0
divslow: add.b	%d1,%d0				| as it was
	move.l	%a0,%d2
	move.l	%a1,%d3
	movem.l	%d2-%d5,-(%sp)
	moveq	#0x7f,%d2
	move.w	%d2,%d3
	and.b	%d0,%d2
	and.b	%d1,%d3
	sub.w	%d3,%d2
	move.b	%d0,%d4
	eor.b	%d1,%d4
	move.w	%d4,-(%sp)
	move.w	%d2,-(%sp)
	moveq	#0x40,%d2
	move.b	%d2,%d0
	move.b	%d2,%d1
	bsr	div
	move.w	(%sp)+,%d2
	move.w	(%sp)+,%d3
	moveq	#0x7f,%d1
	and.b	%d0,%d1
	add.w	%d1,%d2
	clr.b	%d0
	bra	finish
8:	move.b	%d0,%d3
	exg	%a0,%d2
	bra	largest
9:	move.b	%d0,%d1
	bra	huge

| the next whole number below and above. same: which sign goes away from zero; one: what comes of numbers of that sign below 1
	.macro	WHOLE same, one
	move.b	%d0,%d1
	beq	zero
	and.b	#0x7f,%d1
	sub.b	#65,%d1
	bcs.s	3f				| smaller than 1
	cmp.b	#23,%d1
	bcc.s	8f				| has no fraction
	move.l	%d2,%a0
	neg.b	%d1
	add.b	#31,%d1				| the number of bits that must go, with the 8 of the lowest byte
	moveq	#-1,%d2
	lsl.l	%d1,%d2
	move.b	%d0,%d1
	tst.b	%d0
	\same	1f
	and.l	%d2,%d0				| towards zero
	move.b	%d1,%d0
	exg	%a0,%d2
	rts
1:	clr.b	%d0
	move.l	%d3,%a1
	move.l	%d0,%d3
	and.l	%d2,%d0
	cmp.l	%d3,%d0
	beq.s	2f
	sub.l	%d2,%d0				| one more: -mask is its lowest bit
	bcs.s	2f				| no borrow: it went over the top
	move.l	#0x80000000,%d0
	addq.b	#1,%d1
2:	move.b	%d1,%d0
	exg	%a0,%d2
	exg	%a1,%d3
	rts
3:	tst.b	%d0
	\same	4f
	moveq	#0,%d0
	rts
4:	move.l	#\one,%d0
	tst.b	%d0
	rts
8:	tst.b	%d0
	rts
	.endm
floor:	WHOLE	bmi.s, 0x800000c1
ceil:	WHOLE	bpl.s, 0x80000041
