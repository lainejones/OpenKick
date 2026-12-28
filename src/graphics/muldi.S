| SPDX-License-Identifier: MPL-2.0
| gcc's 64 bit product for a 68000: (4,sp) and (12,sp), the result in d0:d1
	.text
	.globl	___muldi3
___muldi3:
	movem.l	d2-d5,-(sp)			| the arguments now at 20 and 28
	move.l	24(sp),d2			| low halves: a
	move.l	32(sp),d3			| b
	move.l	d2,d1
	mulu.w	d3,d1				| al * bl
	move.l	d2,d4
	swap	d4				| ah
	move.l	d3,d5
	swap	d5				| bh
	move.w	d4,d0
	mulu.w	d5,d0				| ah * bh
	mulu.w	d3,d4				| ah * bl
	mulu.w	d2,d5				| bh * al
	moveq	#0,d2
	add.l	d5,d4				| the two in the middle, and their carry
	addx.w	d2,d2
	swap	d2
	add.l	d2,d0
	move.l	d4,d2
	clr.w	d2
	swap	d2
	swap	d4
	clr.w	d4
	add.l	d4,d1
	addx.l	d2,d0
	move.l	32(sp),-(sp)			| the high halves go into the upper long only
	move.l	24(sp),-(sp)
	move.l	d0,d4
	move.l	d1,d5
	jsr	___mulsi3
	addq.l	#8,sp
	add.l	d0,d4
	move.l	28(sp),-(sp)
	move.l	28(sp),-(sp)
	jsr	___mulsi3
	addq.l	#8,sp
	add.l	d4,d0
	move.l	d5,d1
	movem.l	(sp)+,d2-d5
	rts
