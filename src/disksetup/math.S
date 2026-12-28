| SPDX-License-Identifier: MPL-2.0
| gcc's 32 bit helpers for a 68000; the division takes two divu when the divisor fits in a word, else bit after bit
	.text
	.globl	___mulsi3
___mulsi3:
	move.w	4(sp),d0
	mulu.w	10(sp),d0
	move.w	6(sp),d1
	mulu.w	8(sp),d1
	add.w	d1,d0
	swap	d0
	clr.w	d0
	move.w	6(sp),d1
	mulu.w	10(sp),d1
	add.l	d1,d0
	rts

	.globl	___udivsi3
	.globl	___umodsi3
___udivsi3:
	move.l	4(sp),d0
	move.l	8(sp),d1
	bra.s	divide
___umodsi3:
	move.l	4(sp),d0
	move.l	8(sp),d1
	bsr.s	divide
	move.l	d1,d0
	rts

| d0 / d1: d0 the result, d1 what is left
divide:
	cmp.l	#0x10000,d1
	bcc.s	1f
	move.l	d2,-(sp)
	move.l	d0,d2
	clr.w	d2
	swap	d2			| the upper half
	divu.w	d1,d2
	swap	d0
	move.w	d2,d0			| upper half of the result
	swap	d0			| d0 = result high : lower half of what
	move.w	d0,d2			| d2 = rest : lower half
	divu.w	d1,d2
	move.w	d2,d0
	clr.w	d2
	swap	d2
	move.l	d2,d1
	move.l	(sp)+,d2
	rts
1:	movem.l	d2-d3,-(sp)
	moveq	#0,d2
	swap	d0
	move.w	d0,d2			| 16 steps are enough: the result is less than 65536
	clr.w	d0
	moveq	#15,d3
2:	add.l	d0,d0
	addx.l	d2,d2
	bcs.s	3f
	cmp.l	d1,d2
	bcs.s	4f
3:	sub.l	d1,d2
	addq.w	#1,d0
4:	dbra	d3,2b
	move.l	d2,d1
	movem.l	(sp)+,d2-d3
	rts
