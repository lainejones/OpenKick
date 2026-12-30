| SPDX-License-Identifier: MPL-2.0
| workbench.library: where the module starts
	.text
	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_p_end
	.byte	0x80			| RTF_AUTOINIT: made when it is opened for the first time
	.byte	40			| version
	.byte	9			| NT_LIBRARY
	.byte	-120
	.long	_w_wblib
	.long	id
	.long	inittab
	.globl	_w_wblib, _w_wbname, _w_names
_w_wblib:	.asciz	"workbench.library"
_w_wbname:	.asciz	"Workbench"
	.ascii	"$VER: "
id:	.asciz	"workbench 40.100 (1.1.2027) OpenKick\r\n"
_w_names:	.asciz	"dos.library"		| in the order of struct WB
	.asciz	"icon.library"
	.asciz	"utility.library"
	.asciz	"layers.library"
	.asciz	"intuition.library"
	.asciz	"graphics.library"
	.asciz	"gadtools.library"
	.byte	0
	.even

inittab:
	.long	640			| struct WB: WBSIZE
	.long	vectors
	.long	0
	.long	_w_init

vectors:
	.long	open, close, null, null
	.long	_w_UpdateWorkbench, _w_Quote, _w_StartWorkbench					| -30
	.long	_w_AddAppWindowA, _w_RemoveAppWindow, _w_AddAppIconA, _w_RemoveAppIcon		| -48
	.long	_w_AddAppMenuItemA, _w_RemoveAppMenuItem, _w_SetBack, _w_WBInfo			| -72
	.long	null, null, null, null, null							| -96, later versions'
	.long	-1

open:	addq.w	#1,32(a6)
	bclr	#3,14(a6)
	move.l	a6,d0
	rts
close:	subq.w	#1,32(a6)
null:	moveq	#0,d0
	rts

| ULONG w_callinfo(BPTR lock, const char *name, struct Screen *s, struct WB *wb)
	.globl	_w_callinfo
_w_callinfo:
	movem.l	a2/a6,-(sp)
	move.l	12(sp),a0
	move.l	16(sp),a1
	move.l	20(sp),a2
	move.l	24(sp),a6
	jsr	-90(a6)
	movem.l	(sp)+,a2/a6
	rts

| ULONG w_hook(struct Hook *h, APTR object, APTR message): a0, a2, a1. As careful as with a program's function: it may leave a3 to a5 and d2 to d7 changed
	.globl	_w_hook
_w_hook:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a0
	move.l	52(sp),a2
	move.l	56(sp),a1
	pea	1f(pc)
	move.l	8(a0),-(sp)
	rts
1:	movem.l	(sp)+,d2-d7/a2-a6
	rts

| gcc's 32 bit arithmetic
	.globl	___mulsi3, ___divsi3, ___udivsi3, ___modsi3
___modsi3:
	move.l	4(sp),-(sp)		| the rest: a - a / b * b
	move.l	12(sp),-(sp)
	move.l	4(sp),-(sp)
	bsr.s	___divsi3
	addq.l	#4,sp
	move.l	d0,4(sp)
	bsr.s	___mulsi3
	addq.l	#8,sp
	move.l	4(sp),d1
	sub.l	d0,d1
	move.l	d1,d0
	rts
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
___udivsi3:
	move.l	4(sp),d0
	move.l	8(sp),d1
	bra.s	udiv
___divsi3:
	move.l	4(sp),d0
	bpl.s	1f
	neg.l	d0
	move.l	8(sp),d1
	bpl.s	2f
	neg.l	d1
	bra.s	udiv
1:	move.l	8(sp),d1
	bpl.s	udiv
	neg.l	d1
2:	bsr.s	udiv
	neg.l	d0
	rts
udiv:	cmp.l	#0x10000,d1			| d0 / d1
	bcc.s	3f
	movem.l	d2,-(sp)
	move.l	d0,d2
	clr.w	d2
	swap	d2
	divu.w	d1,d2
	move.w	d2,-(sp)
	move.w	d0,d2
	divu.w	d1,d2
	moveq	#0,d0
	move.w	(sp)+,d0
	swap	d0
	move.w	d2,d0
	movem.l	(sp)+,d2
	rts
3:	movem.l	d2-d3,-(sp)
	moveq	#0,d2
	moveq	#31,d3
4:	add.l	d0,d0
	addx.l	d2,d2
	cmp.l	d1,d2
	bcs.s	5f
	sub.l	d1,d2
	addq.l	#1,d0
5:	dbra	d3,4b
	movem.l	(sp)+,d2-d3
	rts
