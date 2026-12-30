| SPDX-License-Identifier: MPL-2.0
| intuition.library: where the module starts, and what is called with registers of its own
	.text
	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_p_end
	.byte	0x81			| RTF_AUTOINIT | RTF_COLDSTART
	.byte	40			| version
	.byte	9			| NT_LIBRARY
	.byte	10			| after graphics, layers, keymap and input.device
	.long	name
	.long	id
	.long	_i_inittab
name:	.asciz	"intuition.library"
	.ascii	"$VER: "
id:	.asciz	"intuition 40.100 (1.1.2027) OpenKick\r\n"
	.even

| a call that programs should not know; and the ones of every library
	.globl	_i_none, _i_libopen, _i_libclose, _i_handler
_i_libopen:
	addq.w	#1,32(a6)
	move.l	a6,d0
	rts
_i_libclose:
	subq.w	#1,32(a6)
_i_none:
	moveq	#0,d0
	rts

| Old programs go on using a register after a call, though nobody promises that it is kept: these get theirs back
	.macro	KEEP n
	.globl	_i_k_\n
_i_k_\n:
	bsr.w	keep
	.long	_i_\n
	.endm
	KEEP	MoveWindow
	KEEP	SizeWindow
	KEEP	WindowToFront
	KEEP	WindowToBack
	KEEP	ActivateWindow
	KEEP	WindowLimits
	KEEP	ReportMouse
	KEEP	ModifyIDCMP
	KEEP	MoveScreen
	KEEP	ScreenToFront
	KEEP	ScreenToBack
	KEEP	ShowTitle
	KEEP	LockPubScreen
	KEEP	UnlockPubScreen

keep:	movem.l	d1/a0-a2,-(sp)
	move.l	16(sp),a2
	move.l	(a2),a2
	jsr	(a2)
	movem.l	(sp)+,d1/a0-a2
	addq.l	#4,sp
	tst.l	d0				| the flags, too
	rts

| exec: d0 base; 0 back if it does not work
	.globl	_i_init
_i_init:
	move.l	a6,-(sp)
	move.l	d0,a6
	jbsr	_i_start
	move.l	(sp)+,a6
	rts

| the handler of input.device: a0 events, a1 our base
_i_handler:
	move.l	a6,-(sp)
	move.l	a1,a6
	jbsr	_i_input
	move.l	(sp)+,a6
	rts
