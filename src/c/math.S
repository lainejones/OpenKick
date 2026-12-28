| SPDX-License-Identifier: MPL-2.0
| gcc's 32 bit helpers for a 68000, only linked into the commands that need them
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
___udivsi3:				| (what, by): bit after bit
	movem.l	d2-d3,-(sp)
	move.l	12(sp),d0
	move.l	16(sp),d1
	moveq	#0,d2
	moveq	#31,d3
1:	add.l	d0,d0
	addx.l	d2,d2
	cmp.l	d1,d2
	bcs.s	2f
	sub.l	d1,d2
	addq.b	#1,d0
2:	dbra	d3,1b
	movem.l	(sp)+,d2-d3
	rts
