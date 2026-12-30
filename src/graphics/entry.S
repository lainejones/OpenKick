| SPDX-License-Identifier: MPL-2.0
| graphics.library: where the module starts
	.text
	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_p_end
	.byte	0x81			| RTF_AUTOINIT | RTF_COLDSTART
	.byte	40			| version
	.byte	9			| NT_LIBRARY
	.byte	65			| after cia.resource and utility.library, before everything that shows something
	.long	name
	.long	id
	.long	_g_inittab
name:	.asciz	"graphics.library"
	.ascii	"$VER: "
id:	.asciz	"graphics 40.100 (1.1.2027) OpenKick\r\n"
	.even

| a call that programs should not know; and the ones of every library
	.globl	_g_none, _g_libopen, _g_libclose, _g_handler
_g_libopen:
	addq.w	#1,32(a6)
	move.l	a6,d0
	rts
_g_libclose:
	subq.w	#1,32(a6)
_g_none:
#ifdef SPY					| which of them are called: the last ones at $7f0, the number at $7ec
	move.l	(sp),d0
	addq.l	#1,0x7ec.w
	move.l	d0,0x7f0.w
	move.l	a6,0x7f4.w
#endif
	moveq	#0,d0
	rts

| Old programs go on using a register after a call, though nobody promises that it is kept: these get theirs back
	.macro	KEEP n
	.globl	_g_k_\n
_g_k_\n:
	bsr.w	keep
	.long	_g_\n
	.endm
	.macro	KEEPA1 n
	.globl	_g_k_\n
_g_k_\n:
	move.l	a1,-(sp)
	jbsr	_g_\n
	move.l	(sp)+,a1
	rts
	.endm
	KEEPA1	Draw
	KEEPA1	WritePixel
	KEEPA1	RectFill
	KEEP	ClearEOL
	KEEP	BltClear
	KEEP	WaitBOVP
	KEEP	GetRGB4
	KEEP	VBeamPos
	KEEP	InitBitMap
	KEEP	ScrollVPort
	KEEP	SetRast
	KEEP	MrgCop
	KEEP	GetSprite
	KEEP	NewRegion
	KEEP	OrRectRegion
	KEEP	AndRectRegion
	KEEP	ClearRectRegion
	KEEP	XorRectRegion
	KEEP	ClearRegion

keep:	movem.l	d1/a0-a2,-(sp)
	move.l	16(sp),a2
	move.l	(a2),a2
	jsr	(a2)
	movem.l	(sp)+,d1/a0-a2
	addq.l	#4,sp
	tst.l	d0				| the flags, too
	rts

| exec: d0 base; 0 back if it does not work
	.globl	_g_init
_g_init:
	move.l	a6,-(sp)
	move.l	d0,a6
	jbsr	_g_init2
	move.l	(sp)+,a6
	rts

