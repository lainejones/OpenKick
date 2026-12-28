| SPDX-License-Identifier: MPL-2.0
| mathieeedoubbas.library for OpenKick: the basics of IEEE double precision, for a 68000, a 68020 without FPU and any FPU. docs/doubbas.md
| A number is d0 (sign, 11 bits exponent, 20 bits mantissa) and d1 (32 bits mantissa), the second one d2 and d3. While calculating, d0:d1 is the mantissa with its
| top bit as bit 20 of d0, d5 what was shifted out below it (bit 0 also stands for everything lower), d4.w the exponent and bit 31 of a1 the sign.
	.text
	moveq	#-1,%d0				| not a program
	rts
	.even
#ifndef TEST
	.word	0x4AFC
romtag:	.long	romtag-2
	.long	_s_end
	.byte	0x80				| RTF_AUTOINIT
	.byte	40				| version
	.byte	9				| NT_LIBRARY
	.byte	0				| priority
	.long	name, id, inittab
name:	.asciz	"mathieeedoubbas.library"
id:	.asciz	"mathieeedoubbas 40.100 (1.1.2027) OpenKick\r\n"
	.even
inittab: .long	64, vectors, 0, init		| struct MathIEEEBase ends at 60
vectors:
	.long	open, close, expunge, null
	.long	fix, flt, cmp, tst, abs, neg, add, sub, mul, div, floor, ceil
	.long	-1
fpucalls: .long	-34, fflt, -64, fadd, -70, fsub, -76, fmul, -82, fdiv, 0	| where the jump has its address, and the routine
cpucalls: .long	-76, mul20, -82, div20, 0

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
	move.w	296(%a6),%d0			| AttnFlags
	lea	fpucalls(%pc),%a0
	moveq	#0x70,%d1			| 68881, 68882, or the one in a 68040 or 68060
	and.w	%d0,%d1
	move.w	%d1,42(%a5)
	bne.s	1f
	lea	cpucalls(%pc),%a0
	and.w	#0x82,%d0			| a 68020 has the long multiplication, a 68060 not any more
	subq.w	#2,%d0
	bne.s	3f
1:	move.l	(%a0)+,%d0
	beq.s	2f
	move.l	(%a0)+,(%a5,%d0.l)
	bra.s	1b
2:	cmp.w	#37,20(%a6)
	bcs.s	3f
	jsr	-636(%a6)			| CacheClearU()
3:	move.l	%a5,%d0
	move.l	(%sp)+,%a5
	rts
open:	addq.w	#1,32(%a6)
	bclr	#3,14(%a6)			| LIBB_DELEXP
	tst.w	42(%a6)
	beq.s	1f
	.chip	68040
	fmove.l	#0x80,%fpcr			| for this task: double precision, to the nearest
	.chip	68000
1:	move.l	%a6,%d0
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
	.globl	_ourcalls, _fpucalls, _cpucalls
_ourcalls: .long fix, flt, cmp, tst, abs, neg, add, sub, mul, div, floor, ceil
_cpucalls: .long fix, flt, cmp, tst, abs, neg, add, sub, mul20, div20, floor, ceil
_fpucalls: .long fix, fflt, cmp, tst, abs, neg, fadd, fsub, fmul, fdiv, floor, ceil
#endif

| ---- with an FPU

	.chip	68040
	.macro	FOP	op
	movem.l	%d0-%d3,-(%sp)
	fmove.d	(%sp)+,%fp0
	\op\().d	(%sp)+,%fp0
	fmove.d	%fp0,-(%sp)
	movem.l	(%sp)+,%d0-%d1
	tst.l	%d0
	rts
	.endm
fadd:	FOP	fadd
fsub:	FOP	fsub
fmul:	FOP	fmul
fdiv:	FOP	fdiv
fflt:	fmove.l	%d0,%fp0
	fmove.d	%fp0,-(%sp)
	movem.l	(%sp)+,%d0-%d1
	tst.l	%d0
	rts
	.chip	68000

| ---- the simple ones

abs:	add.l	%d0,%d0
	lsr.l	#1,%d0
	rts
neg:	bchg	#31,%d0				| zero too, like the original
	tst.l	%d0
	rts
tst:	add.l	%d0,%d0
	bcs.s	1f
	or.l	%d1,%d0
	beq.s	equal
greater: moveq	#1,%d0
	rts
1:	or.l	%d1,%d0
	beq.s	equal
less:	moveq	#-1,%d0
	rts
cmp:	tst.l	%d0
	bmi.s	1f
	tst.l	%d2
	bmi.s	2f
	cmp.l	%d2,%d0
	bgt.s	greater
	blt.s	less
	cmp.l	%d3,%d1
	bhi.s	greater
	bcs.s	less
equal:	moveq	#0,%d0
	rts
1:	tst.l	%d2
	bpl.s	3f
	cmp.l	%d2,%d0				| both below 0: the larger one is the smaller one
	bhi.s	less
	bcs.s	greater
	cmp.l	%d3,%d1
	bhi.s	less
	bcs.s	greater
	bra.s	equal
2:	or.l	%d2,%d0				| 0 and -0 are equal
	add.l	%d0,%d0
	or.l	%d1,%d0
	or.l	%d3,%d0
	bne.s	greater
	rts
3:	or.l	%d2,%d0
	add.l	%d0,%d0
	or.l	%d1,%d0
	or.l	%d3,%d0
	bne.s	less
	rts

	.macro	EXPO	s, d			| d.w = the exponent of s; Z if it is 0
	move.l	\s,\d
	swap	\d
	lsr.w	#4,\d
	and.w	#0x7ff,\d
	.endm

| cuts off; too large: the largest number
fix:	move.l	%d2,%a1
	move.l	%d0,%a0
	EXPO	%d0,%d2
	sub.w	#1023+20,%d2
	bgt.s	2f
	neg.w	%d2
	cmp.w	#20,%d2
	bhi.s	3f
	and.l	#0xfffff,%d0
	bset	#20,%d0
	lsr.l	%d2,%d0
1:	move.l	%a1,%d2
	move.l	%a0,%d1
	bmi.s	4f
	tst.l	%d0
	rts
4:	neg.l	%d0
	tst.l	%d0
	rts
2:	cmp.w	#11,%d2
	bcc.s	5f
	and.l	#0xfffff,%d0
	bset	#20,%d0
	lsl.l	%d2,%d0
	sub.w	#32,%d2
	neg.w	%d2
	lsr.l	%d2,%d1
	or.l	%d1,%d0
	bra.s	1b
3:	move.l	%a1,%d2
	moveq	#0,%d0
	rts
5:	move.l	%a1,%d2
	move.l	%a0,%d1
	move.l	#0x7fffffff,%d0
	tst.l	%d1
	bpl.s	6f
	addq.l	#1,%d0
6:	tst.l	%d0
	rts

flt:	moveq	#0,%d1
	tst.l	%d0
	beq.s	9f
	move.l	%d2,%a0
	move.l	%d0,%a1
	bpl.s	1f
	neg.l	%d0
1:	move.w	#1022+31,%d2
	cmp.l	#0xffff,%d0
	bhi.s	2f
	swap	%d0
	sub.w	#16,%d2
2:	cmp.l	#0xffffff,%d0
	bhi.s	3f
	lsl.l	#8,%d0
	subq.w	#8,%d2
3:	tst.l	%d0
	bmi.s	5f
4:	subq.w	#1,%d2
	add.l	%d0,%d0
	bpl.s	4b
5:	rol.l	#5,%d0				| 11 to the right
	swap	%d0
	move.l	%d0,%d1
	and.l	#0x1fffff,%d0
	eor.l	%d0,%d1
	lsl.w	#4,%d2
	swap	%d2
	clr.w	%d2
	add.l	%d2,%d0
	move.l	%a1,%d2
	bpl.s	6f
	bset	#31,%d0
6:	move.l	%a0,%d2
	tst.l	%d0
9:	rts

| a0 bit 31: away from 0 if there is anything behind the point
ceil:	move.l	%d0,%a0
	not.l	%d0
	exg	%d0,%a0
	bra.s	1f
floor:	move.l	%d0,%a0
1:	movem.l	%d2-%d3,-(%sp)
	EXPO	%d0,%d2
	sub.w	#1023,%d2
	bmi.s	5f
	cmp.w	#20,%d2
	bhi.s	3f
	move.l	#0xfffff,%d3
	lsr.l	%d2,%d3
	move.l	%d0,%d2
	and.l	%d3,%d2
	eor.l	%d2,%d0
	or.l	%d2,%d1
	beq.s	9f
	moveq	#0,%d1
	move.l	%a0,%d2
	bpl.s	9f
	addq.l	#1,%d3
	add.l	%d3,%d0
9:	movem.l	(%sp)+,%d2-%d3
	tst.l	%d0
	rts
3:	sub.w	#20,%d2
	cmp.w	#32,%d2
	bcc.s	9b
	moveq	#-1,%d3
	lsr.l	%d2,%d3
	move.l	%d1,%d2
	and.l	%d3,%d2
	beq.s	9b
	eor.l	%d2,%d1
	move.l	%a0,%d2
	bpl.s	9b
	addq.l	#1,%d3
	add.l	%d3,%d1
	bcc.s	9b
	addq.l	#1,%d0
	bra.s	9b
5:	move.l	%d0,%d2				| less than 1
	add.l	%d2,%d2
	or.l	%d1,%d2
	beq.s	7f
	move.l	%a0,%d2
	bpl.s	6f
	moveq	#0,%d1
	and.l	#0x80000000,%d0
	or.l	#0x3ff00000,%d0
	bra.s	9b
6:	moveq	#0,%d0
	moveq	#0,%d1
	bra.s	9b
7:	cmp.l	%a0,%d0				| floor keeps -0, ceil makes it 0, like the original
	beq.s	9b
	bra.s	6b

| ---- plus and minus

| a is not a number or infinite, and nothing is larger than a
addrare: move.l	%d0,%d6
	and.l	#0xfffff,%d6
	or.l	%d1,%d6
	bne.s	1f
	cmp.w	#0x7ff,%d5
	bne.s	2f
	eor.l	%d0,%d2
	bmi.s	nan
2:	movem.l	(%sp)+,%d2-%d7
	tst.l	%d0
	rts
1:	bset	#19,%d0				| not a number: the same one, the quiet kind
	bra.s	2b
nan:	move.l	#0x7fffffff,%d0
	moveq	#-1,%d1
	bra.s	2b

bothlow: moveq	#1,%d4				| both have the exponent 0
	bra	aligned
blow:	move.l	%d2,%d6
	or.l	%d3,%d6
	beq	pack				| + 0
	moveq	#1,%d5
	bra.s	addgo

sub:	movem.l	%d2-%d7,-(%sp)
	bchg	#31,%d2
	bra.s	1f
add:	movem.l	%d2-%d7,-(%sp)
1:	move.l	%d0,%d4
	eor.l	%d2,%d4
	move.l	%d4,%a0				| bit 31: the signs differ
	move.l	%d0,%d4
	add.l	%d4,%d4
	move.l	%d2,%d5
	add.l	%d5,%d5
	cmp.l	%d4,%d5
	bcs.s	2f
	bne.s	1f
	cmp.l	%d1,%d3
	bls.s	2f
1:	exg	%d0,%d2				| a is the larger one
	exg	%d1,%d3
	exg	%d4,%d5
2:	move.l	%d0,%a1
	swap	%d4
	lsr.w	#5,%d4
	swap	%d5
	lsr.w	#5,%d5
	cmp.w	#0x7ff,%d4
	beq.s	addrare
	move.l	#0xfffff,%d7
	and.l	%d7,%d0
	and.l	%d7,%d2
	moveq	#0,%d6
	tst.w	%d4
	beq	3f
	bset	#20,%d0
	tst.w	%d5
	beq	4f
	bset	#20,%d2
addgo:	move.w	%d4,%d7
	sub.w	%d5,%d7
	moveq	#0,%d5
	tst.w	%d7
	beq.s	aligned
	cmp.w	#16,%d7
	bcs.s	5f
	cmp.w	#32,%d7
	bcc	far
	swap	%d3				| 16 to 31: a word further
	move.l	%d3,%d5
	clr.w	%d5
	move.w	%d3,%d6
	swap	%d2
	move.l	%d2,%d3
	move.w	%d6,%d3
	swap	%d2
	clr.w	%d2
	swap	%d2
	sub.w	#16,%d7
	beq.s	aligned
5:	moveq	#-1,%d6
	lsr.l	%d7,%d6
	lsr.l	%d7,%d5
	ror.l	%d7,%d2
	ror.l	%d7,%d3
	move.l	%d3,%d7
	and.l	%d6,%d3
	eor.l	%d3,%d7
	or.l	%d7,%d5
	move.l	%d2,%d7
	and.l	%d6,%d2
	eor.l	%d2,%d7
	or.l	%d7,%d3
aligned: move.l	%a0,%d7
	bmi	minus
	add.l	%d3,%d1
	addx.l	%d2,%d0
	btst	#21,%d0
	beq.s	round
	lsr.l	#1,%d0
	roxr.l	#1,%d1
	roxr.l	#1,%d5
	bcc.s	1f
	bset	#0,%d5
1:	addq.w	#1,%d4
	cmp.w	#0x7ff,%d4
	beq	infinite
round:	add.l	%d5,%d5				| C: half a unit, Z: exactly
	bcc.s	pack
	bne.s	1f
	btst	#0,%d1
	beq.s	pack
1:	addq.l	#1,%d1
	bcc.s	pack
	addq.l	#1,%d0
pack:	subq.w	#1,%d4				| the top bit of the mantissa is the 1 that is missing, and a carry is right, too
	lsl.w	#4,%d4
	swap	%d4
	clr.w	%d4
	add.l	%d4,%d0
	move.l	%a1,%d4
	bpl.s	1f
	bset	#31,%d0
1:	movem.l	(%sp)+,%d2-%d7
	tst.l	%d0
	rts
3:	moveq	#0,%d5
	bra	bothlow
4:	bra	blow

far:	cmp.w	#55,%d7
	bcc.s	pack				| too small to change anything
	move.l	%d3,%d5
	move.l	%d2,%d3
	moveq	#0,%d2
	sub.w	#32,%d7
	cmp.w	#16,%d7
	bcs.s	1f
	move.l	%d5,%d6
	move.w	%d3,%d5
	swap	%d5
	clr.w	%d3
	swap	%d3
	sub.w	#16,%d7
	tst.w	%d6
	beq.s	1f
	bset	#0,%d5
1:	moveq	#-1,%d6
	lsr.l	%d7,%d6
	ror.l	%d7,%d3
	ror.l	%d7,%d5
	move.l	%d5,%d7
	and.l	%d6,%d5
	eor.l	%d5,%d7
	beq.s	2f
	bset	#0,%d5
2:	move.l	%d3,%d7
	and.l	%d6,%d3
	eor.l	%d3,%d7
	or.l	%d7,%d5
	bra	aligned

minus:	neg.l	%d5
	subx.l	%d3,%d1
	subx.l	%d2,%d0
	btst	#20,%d0
	bne	round
	move.l	%d0,%d7
	or.l	%d1,%d7
	or.l	%d5,%d7
	beq.s	nothing
	cmp.w	#1,%d4
	beq	round
	add.l	%d5,%d5
	addx.l	%d1,%d1
	addx.l	%d0,%d0
	subq.w	#1,%d4
	btst	#20,%d0
	bne	round
| the exponents were next to each other or the same: d5 is 0 now and nothing needs rounding
1:	cmp.l	#0x10,%d0
	bcc.s	2f
	cmp.w	#17,%d4
	bcs.s	3f
	swap	%d0
	swap	%d1
	move.w	%d1,%d0
	clr.w	%d1
	sub.w	#16,%d4
	bra.s	1b
2:	cmp.l	#0x1000,%d0
	bcc.s	3f
	cmp.w	#9,%d4
	bcs.s	3f
	lsl.l	#8,%d0
	rol.l	#8,%d1
	move.b	%d1,%d0
	clr.b	%d1
	subq.w	#8,%d4
3:	btst	#20,%d0
	bne	pack
	cmp.w	#1,%d4
	beq	pack
	add.l	%d1,%d1
	addx.l	%d0,%d0
	subq.w	#1,%d4
	bra.s	3b
nothing: movem.l (%sp)+,%d2-%d7			| d0 and d1 are 0
	tst.l	%d0
	rts

| ---- times and divided by: what they share

| a finite number other than 0 in d0:d1, exponent d4 -> mantissa with its top bit, exponent; d6 = 0 zero, 1 a number, 2 infinite, 3 no number
look:	and.l	#0xfffff,%d0
	cmp.w	#0x7ff,%d4
	bne.s	1f
	moveq	#2,%d6
	or.l	%d1,%d0
	beq.s	9f
	moveq	#3,%d6
	rts
1:	moveq	#1,%d6
	tst.w	%d4
	beq.s	2f
	bset	#20,%d0
	rts
2:	move.l	%d0,%d6
	or.l	%d1,%d6
	beq.s	9f
	moveq	#1,%d4
3:	btst	#20,%d0
	bne.s	4f
	add.l	%d1,%d1
	addx.l	%d0,%d0
	subq.w	#1,%d4
	bra.s	3b
4:	moveq	#1,%d6
9:	rts
| both; d6 = 4 * a's kind + b's
lookboth: bsr.s	look
	move.w	%d6,%d7
	exg	%d0,%d2
	exg	%d1,%d3
	exg	%d4,%d5
	bsr.s	look
	exg	%d0,%d2
	exg	%d1,%d3
	exg	%d4,%d5
	add.w	%d7,%d7
	add.w	%d7,%d7
	add.w	%d7,%d6
	cmp.w	#5,%d6
	rts
| what to answer: 0 zero, 1 infinite, 2 no number. Rows: a zero, a number, infinite, no number; columns: b
mulkind: .byte	0, 0, 2, 2,  0, 0, 1, 2,  2, 1, 1, 2,  2, 2, 2, 2
divkind: .byte	2, 0, 0, 2,  1, 0, 0, 2,  1, 1, 2, 2,  2, 2, 2, 2
kind:	move.b	(%a0,%d6.w),%d6
	beq.s	zero
	subq.b	#1,%d6
	bne	nan
infinite: move.l #0x7ff00000,%d0
	bra.s	1f
zero:	moveq	#0,%d0
1:	moveq	#0,%d1
	move.l	%a1,%d4
	bpl.s	1f
	bset	#31,%d0
1:	movem.l	(%sp)+,%d2-%d7
	tst.l	%d0
	rts

| d4:d5 the mantissa from the top bit on; on the stack the exponent
	.macro	FINISH
	rol.l	#5,%d4				| 11 to the right
	swap	%d4
	rol.l	#5,%d5
	swap	%d5
	move.l	#0x1fffff,%d6
	move.l	%d4,%d0
	and.l	%d6,%d0
	eor.l	%d0,%d4
	move.l	%d5,%d1
	and.l	%d6,%d1
	eor.l	%d1,%d5
	or.l	%d4,%d1
	move.w	(%sp)+,%d4
	subq.w	#1,%d4
	cmp.w	#0x7fe,%d4
	bcc	limits
	lsl.w	#4,%d4				| as in round and pack
	swap	%d4
	clr.w	%d4
	add.l	%d4,%d0
	add.l	%d5,%d5
	bcc.s	2f
	bne.s	1f
	btst	#0,%d1
	beq.s	2f
1:	addq.l	#1,%d1
	bcc.s	2f
	addq.l	#1,%d0
2:	move.l	%a1,%d4
	bpl.s	3f
	bset	#31,%d0
3:	movem.l	(%sp)+,%d2-%d7
	tst.l	%d0
	rts
	.endm
finish:	FINISH
limits:	addq.w	#1,%d4				| too large or too small for a normal number
	bgt	infinite
	bsr.s	tiny
	bra	round
| the exponent is too small: shift, until it is 1
tiny:	moveq	#1,%d6
	sub.w	%d4,%d6
	cmp.w	#56,%d6
	bls.s	1f
	moveq	#56,%d6
	bra.s	1f
2:	lsr.l	#1,%d0
	roxr.l	#1,%d1
	roxr.l	#1,%d5
	bcc.s	1f
	bset	#0,%d5
1:	dbra	%d6,2b
	moveq	#1,%d4
	rts

	.macro	HEAD	kinds, op, shift		| mantissas of both, d4 = the exponents added or subtracted, the sign to a1
	movem.l	%d2-%d7,-(%sp)
	move.l	%d0,%d4
	move.l	%d2,%d5
	move.l	%d0,%d6
	eor.l	%d2,%d6
	move.l	%d6,%a1
	swap	%d4
	swap	%d5
	move.w	#0x7ff0,%d6
	and.w	%d6,%d5
	beq.s	1f
	and.w	%d6,%d4
	beq.s	1f
	cmp.w	%d6,%d4
	beq.s	1f
	cmp.w	%d6,%d5
	bne.s	2f
1:	and.w	%d6,%d4
	lsr.w	#4,%d4
	lsr.w	#4,%d5
	bsr	lookboth
	lea	\kinds(%pc),%a0
	bne	kind
	\op\().w %d5,%d4
	bra.s	3f
2:	\op\().w %d5,%d4
	\shift\().w #4,%d4
	move.l	#0xfffff,%d6
	and.l	%d6,%d0
	and.l	%d6,%d2
	addq.l	#1,%d6
	or.l	%d6,%d0
	or.l	%d6,%d2
3:
	.endm

	.macro	SPREAD	h, l, t			| h:l << 11, in words: h = (word 0, word 3), l = (word 2, word 1); word 3 is the top one
	ror.l	#5,\h
	ror.l	#5,\l
	move.l	\l,\t
	eor.l	\h,\t
	and.l	#0xf8000000,\t
	eor.l	\t,\l
	eor.l	\t,\h
	.endm

| ---- times, 68000

| d4:d5:d6 = (d0, d1 as SPREAD leaves them) * (d2.w, d3.w); d7 lost
part:	move.w	%d0,%d4
	mulu.w	%d2,%d4				| a3 b3
	move.w	%d1,%d5
	mulu.w	%d2,%d5				| a1 b3
	swap	%d1
	move.w	%d1,%d7
	mulu.w	%d3,%d7				| a2 b2
	moveq	#0,%d6
	add.l	%d7,%d5
	addx.l	%d6,%d4
	move.w	%d1,%d6
	mulu.w	%d2,%d6				| a2 b3
	move.w	%d0,%d7
	mulu.w	%d3,%d7				| a3 b2
	add.l	%d6,%d7
	moveq	#0,%d6
	addx.w	%d6,%d6
	swap	%d6
	swap	%d7
	move.w	%d7,%d6
	clr.w	%d7
	add.l	%d7,%d5
	addx.l	%d6,%d4
	swap	%d1
	swap	%d0
	move.w	%d0,%d6
	mulu.w	%d3,%d6				| a0 b2
	move.w	%d1,%d7
	mulu.w	%d3,%d7				| a1 b2
	mulu.w	%d2,%d0				| a0 b3
	add.l	%d0,%d7
	moveq	#0,%d0
	addx.w	%d0,%d0
	swap	%d0
	swap	%d7
	move.w	%d7,%d0
	clr.w	%d7
	add.l	%d7,%d6
	addx.l	%d0,%d5
	moveq	#0,%d7
	addx.l	%d7,%d4
	rts

mul:	HEAD	mulkind, add, lsr
	sub.w	#1022,%d4
	move.w	%d4,-(%sp)
	tst.l	%d3
	beq.s	short
	tst.l	%d1
	bne.s	long
	exg	%d0,%d2
	exg	%d1,%d3
short:	SPREAD	%d0,%d1,%d7			| 21 bits or less: fewer products, and all of them
	SPREAD	%d2,%d3,%d7
	swap	%d3
	bsr	part
	tst.l	%d6
	beq.s	1f
	bset	#0,%d5
1:	tst.l	%d4
	bmi	finish
	add.l	%d5,%d5
	addx.l	%d4,%d4
	subq.w	#1,(%sp)
	bra	finish

long:	SPREAD	%d0,%d1,%d7
	SPREAD	%d2,%d3,%d7
	move.w	%d0,%d4
	mulu.w	%d2,%d4				| a3 b3
	move.w	%d0,%d5
	mulu.w	%d3,%d5				| a3 b1
	move.w	%d1,%d7
	mulu.w	%d2,%d7				| a1 b3
	moveq	#0,%d6
	add.l	%d7,%d5
	addx.l	%d6,%d4
	swap	%d3
	move.w	%d1,%d7
	mulu.w	%d3,%d7				| a1 b2, only its upper half
	clr.w	%d7
	swap	%d7
	move.l	%d7,%a0
	swap	%d1
	move.w	%d1,%d7
	mulu.w	%d3,%d7				| a2 b2
	add.l	%d7,%d5
	addx.l	%d6,%d4
	move.w	%d1,%d6
	mulu.w	%d2,%d6				| a2 b3
	move.w	%d0,%d7
	mulu.w	%d3,%d7				| a3 b2
	add.l	%d6,%d7
	moveq	#0,%d6
	addx.w	%d6,%d6
	swap	%d6
	swap	%d7
	move.w	%d7,%d6
	clr.w	%d7
	add.l	%d7,%d5
	addx.l	%d6,%d4
	swap	%d3
	move.w	%d1,%d7
	mulu.w	%d3,%d7				| a2 b1
	clr.w	%d7
	swap	%d7
	add.l	%d7,%a0
	swap	%d2
	move.w	%d0,%d7
	mulu.w	%d2,%d7				| a3 b0
	clr.w	%d7
	swap	%d7
	add.l	%d7,%a0
	swap	%d2
	swap	%d0
	move.w	%d2,%d7
	mulu.w	%d0,%d7				| a0 b3
	clr.w	%d7
	swap	%d7
	add.l	%a0,%d7
	add.l	%d7,%d5
	moveq	#0,%d7
	addx.l	%d7,%d4
| What is missing is less than 8 units of d5. The bits to be rounded away are its last 10 or 11: only next to a multiple of 512 it could matter
	move.w	%d5,%d7
	addq.w	#7,%d7
	and.w	#0x1ff,%d7
	subq.w	#8,%d7
	bcs.s	exact
	tst.l	%d4
	bmi.s	1f
	add.l	%d5,%d5
	addx.l	%d4,%d4
	subq.w	#1,(%sp)
1:	FINISH

exact:	swap	%d0				| all 16 products
	swap	%d1
	movem.l	%d0-%d3,-(%sp)
	move.l	%d2,%d7
	swap	%d7
	move.w	%d3,%d2
	move.w	%d7,%d3
	bsr	part				| b1 b0
	movem.l	(%sp)+,%d0-%d3
	movem.l	%d4-%d6,-(%sp)
	swap	%d3
	bsr	part				| b3 b2
	movem.l	(%sp)+,%d0-%d2
	add.l	%d1,%d6
	addx.l	%d0,%d5
	addx.l	%d7,%d4				| d7 is 0
	or.l	%d2,%d6
	beq.s	1f
	bset	#0,%d5
1:	tst.l	%d4
	bmi	finish
	add.l	%d5,%d5
	addx.l	%d4,%d4
	subq.w	#1,(%sp)
	bra	finish

| ---- divided by, 68000

	.macro	DIVHEAD				| d0:d1 = a << 10 or << 11, less than b << 11; the exponent on the stack
	add.w	#1023,%d4
	cmp.l	%d2,%d0
	bhi.s	2f
	bcs.s	1f
	cmp.l	%d3,%d1
	bcc.s	2f
1:	add.l	%d1,%d1
	addx.l	%d0,%d0
	subq.w	#1,%d4
2:	move.w	%d4,-(%sp)
	.endm

| n bits of the quotient one by one, for the rare case that a division would overflow: d4 = the bits; d0:d1 the rest, d7:d5 what to divide by
bits:	moveq	#0,%d4
	bra.s	4f
1:	add.l	%d4,%d4
	add.l	%d1,%d1
	addx.l	%d0,%d0
	bcs.s	2f
	cmp.l	%d7,%d0
	bcs.s	4f
	bne.s	2f
	cmp.l	%d5,%d1
	bcs.s	4f
2:	sub.l	%d5,%d1
	subx.l	%d7,%d0
	addq.l	#1,%d4
4:	dbra	%d6,1b
	rts

| the next 16 bits to n(sp). (sp) b, d2.w its top word, d3.w the next; d0:d1 the rest
	.macro	DIGIT	n, last=0
	move.l	%d0,%d4
	divu.w	%d2,%d4
	bvs.s	7f
	swap	%d1
	move.l	%d4,%d0
	move.w	%d1,%d0
	clr.w	%d1
	move.w	%d4,\n(%sp)
	.if	\last
	move.w	%d4,%d5				| it can be 2 too large: does that matter?
	and.w	#0x3ff,%d5
	subq.w	#3,%d5
	bcc.s	9f
	.endif
	move.w	%d4,%d7
	mulu.w	%d3,%d7
	move.w	%d4,%d5
	mulu.w	6(%sp),%d5
	mulu.w	4(%sp),%d4
	moveq	#0,%d6
	swap	%d4
	move.w	%d4,%d6
	clr.w	%d4
	add.l	%d4,%d5
	addx.l	%d6,%d7
	sub.l	%d5,%d1
	subx.l	%d7,%d0
	bcc.s	8f
	movem.l	(%sp),%d4-%d5
6:	subq.w	#1,\n(%sp)
	add.l	%d5,%d1
	addx.l	%d4,%d0
	bcc.s	6b
	bra.s	8f
7:	move.l	(%sp),%d7
	move.l	4(%sp),%d5
	moveq	#16,%d6
	bsr	bits
	move.w	%d4,\n(%sp)
8:
	.endm

div:	HEAD	divkind, sub, asr
	DIVHEAD
	ror.l	#6,%d0				| 10 to the left
	swap	%d0
	ror.l	#6,%d1
	swap	%d1
	move.l	%d1,%d7
	and.l	#0x3ff,%d7
	eor.l	%d7,%d1
	or.l	%d7,%d0
	SPREAD	%d2,%d3,%d7
	clr.l	-(%sp)
	clr.l	-(%sp)				| the quotient
	move.l	%d2,-(%sp)			| (b0, b3)
	move.w	(%sp),2(%sp)			| b0
	move.w	%d3,(%sp)			| b1
	swap	%d3
	move.w	%d3,-(%sp)			| b2
	move.w	%d2,-(%sp)			| b3
	DIGIT	8
	move.l	%d0,%d5
	or.l	%d1,%d5
	beq	1f
	DIGIT	10
	DIGIT	12
	DIGIT	14, 1
	or.l	%d1,%d0
	beq.s	1f
9:	movem.l	8(%sp),%d4-%d5
	bset	#0,%d5
	lea	16(%sp),%sp
	bra	finish
1:	movem.l	8(%sp),%d4-%d5
	lea	16(%sp),%sp
	bra	finish

| ---- a 68020 without FPU

	.chip	68020
mul20:	HEAD	mulkind, add, lsr
	sub.w	#1022,%d4
	move.w	%d4,-(%sp)
	moveq	#11,%d7
	lsl.l	%d7,%d0				| a << 11
	move.l	%d1,%d6
	lsl.l	%d7,%d1
	moveq	#21,%d7
	lsr.l	%d7,%d6
	or.l	%d6,%d0
	move.l	%d1,%d7
	mulu.l	%d3,%d6:%d7
	mulu.l	%d0,%d4:%d3
	mulu.l	%d2,%d5:%d1
	mulu.l	%d2,%d2:%d0
	add.l	%d3,%d6
	addx.l	%d4,%d0
	moveq	#0,%d3
	addx.l	%d3,%d2
	add.l	%d1,%d6
	addx.l	%d5,%d0
	addx.l	%d3,%d2
	move.w	(%sp)+,%d4
	btst	#20,%d2
	bne.s	1f
	add.l	%d6,%d6
	addx.l	%d0,%d0
	addx.l	%d2,%d2
	subq.w	#1,%d4
1:	tst.l	%d7
	beq.s	2f
	bset	#0,%d6
2:	move.l	%d0,%d1
	move.l	%d2,%d0
	move.l	%d6,%d5
	tst.w	%d4
	bgt.s	3f
	bsr	tiny
3:	cmp.w	#0x7ff,%d4
	bge	infinite
	bra	round

div20:	HEAD	divkind, sub, asr
	DIVHEAD
	moveq	#10,%d7
	lsl.l	%d7,%d0
	move.l	%d1,%d6
	lsl.l	%d7,%d1
	moveq	#22,%d5
	lsr.l	%d5,%d6
	or.l	%d6,%d0
	addq.l	#1,%d7
	subq.l	#1,%d5
	lsl.l	%d7,%d2
	move.l	%d3,%d6
	lsl.l	%d7,%d3
	lsr.l	%d5,%d6
	or.l	%d6,%d2
	cmp.l	%d2,%d0
	bcc.s	5f
	divu.l	%d2,%d0:%d1
	move.l	%d1,%d4
	mulu.l	%d3,%d6:%d1
	neg.l	%d1
	subx.l	%d6,%d0
	bcc.s	2f
1:	subq.l	#1,%d4
	add.l	%d3,%d1
	addx.l	%d2,%d0
	bcc.s	1b
2:	cmp.l	%d2,%d0
	bcc.s	6f
	divu.l	%d2,%d0:%d1
	move.l	%d1,%d5
	move.w	%d1,%d7
	and.w	#0x3ff,%d7
	subq.w	#3,%d7
	bcc.s	4f
	mulu.l	%d3,%d6:%d1
	neg.l	%d1
	subx.l	%d6,%d0
	bcc.s	3f
1:	subq.l	#1,%d5
	add.l	%d3,%d1
	addx.l	%d2,%d0
	bcc.s	1b
3:	or.l	%d1,%d0
	beq	finish
4:	bset	#0,%d5
	bra	finish
5:	move.l	%d2,%d7
	move.l	%d3,%d5
	moveq	#32,%d6
	bsr	bits
	bra.s	2b
6:	move.l	%d2,%d7
	move.l	%d4,%d2
	move.l	%d3,%d5
	moveq	#32,%d6
	bsr	bits
	move.l	%d4,%d5
	move.l	%d2,%d4
	bra.s	3b
	.chip	68000
