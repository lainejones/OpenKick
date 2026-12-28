| SPDX-License-Identifier: MPL-2.0
| gadtools.library: where the module starts
	.text
	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_p_end
	.byte	FLAGS			| see the Makefile
	.byte	40			| version
	.byte	9			| NT_LIBRARY
	.byte	PRI
	.long	name
	.long	id
	.long	inittab
name:	.asciz	NAME			| the test build has another one, to run beside 3.1's
	.ascii	"$VER: "
id:	.asciz	"gadtools 40.100 (1.1.2027) OpenKick\r\n"
	.globl	_t_names
_t_names:	.asciz	"intuition.library"
	.asciz	"graphics.library"
	.asciz	"utility.library"
	.even

inittab:
	.long	68			| struct GB
	.long	vectors
	.long	0
	.long	_t_init

vectors:
	.long	_t_open, close, null, null
	.long	_t_CreateGadgetA, _t_FreeGadgets, _t_SetGadgetAttrsA					| -30
	.long	_t_CreateMenusA, _t_FreeMenus, _t_LayoutMenuItemsA, _t_LayoutMenusA			| -48
	.long	_t_GetIMsg, _t_ReplyIMsg, _t_RefreshWindow, _t_BeginRefresh, _t_EndRefresh		| -72
	.long	_t_FilterIMsg, _t_PostFilterIMsg, _t_CreateContext, _t_DrawBevelBoxA			| -102
	.long	_t_GetVisualInfoA, _t_FreeVisualInfo							| -126
	.long	null, null, null, null, null, null							| -138, later versions'
	.long	_t_GetGadgetAttrsA									| -174
	.long	-1

close:	subq.w	#1,32(a6)
null:	moveq	#0,d0
	rts

| void t_format(char **p, const char *fmt, const LONG *arg): RawDoFmt; p[0] where to write, p[1] the last place, which gets the 0
	.globl	_t_format
_t_format:
	movem.l	a2-a3/a6,-(sp)
	move.l	16(sp),a3
	move.l	20(sp),a0
	move.l	24(sp),a1
	lea	put(pc),a2
	move.l	4.w,a6
	jsr	-522(a6)
	movem.l	(sp)+,a2-a3/a6
	rts
put:	move.l	(a3),a0
	cmp.l	4(a3),a0
	bcs.s	1f
	moveq	#0,d0
	move.b	d0,(a0)
	rts
1:	move.b	d0,(a0)+
	move.l	a0,(a3)
	rts

| ULONG t_hook(struct Hook *h, APTR object, APTR message): a0, a2, a1. As careful as with a program's function: it may leave a3 to a5 and d2 to d7 changed
	.globl	_t_hook
_t_hook:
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
