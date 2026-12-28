| SPDX-License-Identifier: MPL-2.0
| gcc's 32 bit helpers for a 68000
	.text
	.globl	___mulsi3, ___udivsi3, ___umodsi3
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
___umodsi3:
	move.l	8(sp),d1
	move.l	4(sp),d0
	jsr	divide
	move.l	d1,d0
	rts
___udivsi3:
	move.l	8(sp),d1
	move.l	4(sp),d0
divide:	move.l	d2,-(sp)			| d0 / d1: d0, rest d1
	move.l	d1,d2
	swap	d2
	tst.w	d2
	jne	1f
	moveq	#0,d2
	swap	d0			| d0 = low:high
	move.w	d0,d2			| d2 = 0:high
	divu.w	d1,d2			| d2 = rest:quotient's upper half
	move.w	d2,d0			| d0 = low:upper
	swap	d0			| d0 = upper:low
	move.w	d0,d2			| d2 = rest:low
	divu.w	d1,d2			| d2 = rest:lower
	move.w	d2,d0			| d0 = upper:lower
	clr.w	d2
	swap	d2
	move.l	d2,d1
	move.l	(sp)+,d2
	rts
1:	move.l	d3,-(sp)			| never in practice
	moveq	#0,d2
	moveq	#31,d3
2:	add.l	d0,d0
	addx.l	d2,d2
	cmp.l	d1,d2
	jcs	3f
	sub.l	d1,d2
	addq.b	#1,d0
3:	dbra	d3,2b
	move.l	d2,d1
	move.l	(sp)+,d3
	move.l	(sp)+,d2
	rts

	.globl	___divsi3, ___modsi3
___divsi3:
	move.l	8(sp),d1
	move.l	4(sp),d0
	jra	signed
___modsi3:				| the rest has the sign of what is divided
	move.l	8(sp),d1
	move.l	4(sp),d0
	jbsr	signed
	move.l	d1,d0
	rts
signed:	move.l	d4,-(sp)
	moveq	#0,d4			| bit 0: the quotient is negative, bit 1: the rest
	tst.l	d1
	jpl	1f
	neg.l	d1
	addq.b	#1,d4
1:	tst.l	d0
	jpl	2f
	neg.l	d0
	eor.b	#3,d4
2:	jbsr	divide
	lsr.b	#1,d4
	jcc	3f
	neg.l	d0
3:	tst.b	d4
	jeq	4f
	neg.l	d1
4:	move.l	(sp)+,d4
	rts
