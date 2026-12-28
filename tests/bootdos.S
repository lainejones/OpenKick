| SPDX-License-Identifier: MPL-2.0
| A boot block for tests/doslib.py: starts dos.library itself, and leaves a port "dosinit" whose priority says whether the library's rt_Init came back (1), and what d0 was then
	.text
start:	.ascii	"DOS\1"
	.long	0, 880
	move.l	4.w,a6
	move.l	#64,d0
	move.l	#0x10001,d1
	jsr	-198(a6)
	move.l	d0,a5
	move.l	#0x4000000,8(a5)		| NT_MSGPORT
	lea	name(pc),a0
	lea	40(a5),a1
	move.l	a1,10(a5)
1:	move.b	(a0)+,(a1)+
	bne.s	1b
	move.b	#2,14(a5)			| PA_IGNORE
	lea	24(a5),a0
	move.l	a0,20(a5)
	move.l	a0,28(a5)
	subq.l	#4,20(a5)
	addq.l	#4,20(a5)
	clr.l	24(a5)
	lea	20(a5),a0
	move.l	a0,28(a5)
	move.l	a5,a1
	jsr	-354(a6)			| AddPort
	move.l	sp,36(a5)
	lea	dos(pc),a1
	jsr	-96(a6)				| FindResident
	move.l	d0,a0
	move.l	22(a0),a0
	moveq	#0,d0
	move.l	a5,-(sp)
	jsr	(a0)
	move.l	(sp)+,a5
	move.l	4.w,a6
	move.b	#1,9(a5)
	move.l	d0,56(a5)
2:	moveq	#0,d0
	jsr	-318(a6)			| Wait
	bra.s	2b
dos:	.asciz	"dos.library"
name:	.asciz	"dosinit"
	.even
