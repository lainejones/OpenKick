| SPDX-License-Identifier: MPL-2.0
| A boot block that tells on exec's debug port what strap hands over: registers, the request, the stack, the task, expansion's list and flags. ANSWER: what it gives back in d0
#ifndef ANSWER
#define ANSWER 1
#endif
	.text
	.byte	'D','O','S',0
	.long	0				| checksum, put in by tests/straptest.py
	.long	880
	movem.l	d0-d7/a0-a7,-(sp)
	move.l	4.w,a6
	lea	hello(pc),a2
	bsr	puts
	move.l	sp,a3
	moveq	#15,d3
1:	move.l	(a3)+,d0
	bsr	hex
	dbf	d3,1b
	lea	req(pc),a2
	bsr	puts
	move.l	36(sp),a3			| a1: the request
	moveq	#13,d3
2:	move.l	(a3)+,d0
	bsr	hex
	dbf	d3,2b
	lea	tsk(pc),a2
	bsr	puts
	move.l	276(a6),a3
	move.l	10(a3),a2
	bsr	puts
	move.l	8(a3),d0
	bsr	hex
	move.l	58(a3),d0
	bsr	hex
	move.l	62(a3),d0
	bsr	hex
	move.l	294(a6),d0			| IDNest, TDNest
	bsr	hex
	lea	exp(pc),a1
	moveq	#0,d0
	jsr	-552(a6)
	tst.l	d0
	beq	out
	move.l	d0,a4
	lea	flg(pc),a2
	bsr	puts
	move.l	34(a4),d0
	bsr	hex
	bsr	list
out:	lea	gfx(pc),a1			| DisplayFlags, ChipRevBits0, VBlankFrequency, BEAMCON0 as graphics keeps it, the CACR
	moveq	#0,d0
	jsr	-552(a6)
	tst.l	d0
	beq	12f
	move.l	d0,a3
	lea	g1(pc),a2
	bsr	puts
	move.l	206(a3),d0
	bsr	hex
	move.b	236(a3),d0
	bsr	hex
	move.b	530(a6),d0
	bsr	hex
	moveq	#0,d0
	moveq	#0,d1
	jsr	-648(a6)			| CacheControl
	bsr	hex
#ifdef DUMP
	lea	dmp(pc),a2
	bsr	puts
	lea	20(a3),a4
	move.w	#130,d3
11:	move.l	(a4)+,d0
	bsr	hex
	dbf	d3,11b
#endif
12:	lea	bye(pc),a2
	bsr	puts
	movem.l	(sp)+,d0-d7/a0-a7
	moveq	#ANSWER,d0
	lea	stay(pc),a0
	rts
stay:	move.l	4.w,a6
	lea	exp(pc),a1
	moveq	#0,d0
	jsr	-552(a6)
	move.l	d0,a4
	bsr	list
	lea	gone(pc),a2
	bsr	puts
	move.l	sp,d0
	bsr	hex
	moveq	#10,d0
	bsr	put
9:	bra	9b
list:	lea	lst(pc),a2
	bsr	puts
	move.l	74(a4),a3
3:	tst.l	(a3)
	beq	33f
	move.l	8(a3),d0
	bsr	hex
	move.l	16(a3),d0
	beq	4f
	move.l	d0,a0
	move.l	40(a0),d0
	lsl.l	#2,d0
	move.l	d0,a2
	moveq	#0,d3
	move.b	(a2)+,d3
	bra	6f
5:	move.b	(a2)+,d0
	bsr	put
6:	dbf	d3,5b
4:	move.l	(a3),a3
	bra	3b
33:	rts
puts:	move.b	(a2)+,d0
	beq	8f
	bsr	put
	bra	puts
hex:	moveq	#7,d2
	move.l	d0,d4
	moveq	#' ',d0
	bsr	put
7:	rol.l	#4,d4
	moveq	#15,d0
	and.w	d4,d0
	cmp.w	#10,d0
	blt	71f
	add.w	#39,d0
71:	add.w	#48,d0
	bsr	put
	dbf	d2,7b
8:	rts
put:	movem.l	d0-d1/a0-a1,-(sp)
	jsr	-516(a6)			| RawPutChar
	movem.l	(sp)+,d0-d1/a0-a1
	rts
hello:	.asciz	"\n{block d0-a7"
req:	.asciz	"\n request"
tsk:	.asciz	"\n task "
flg:	.asciz	"\n flags"
lst:	.asciz	"\n nodes"
bye:	.asciz	"\n}\n"
gone:	.asciz	"\n{started sp"
dmp:	.asciz	"\n base"
gfx:	.asciz	"graphics.library"
g1:	.asciz	"\n gfx"
exp:	.asciz	"expansion.library"
	.even
	.org	1024
