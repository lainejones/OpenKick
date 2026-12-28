| SPDX-License-Identifier: MPL-2.0
| layers.library. The C functions find the library's base in a4 (see layers.c); the stubs put it there.

	.text
	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_p_end
	.byte	0x81			| RTF_AUTOINIT | RTF_COLDSTART
	.byte	40			| version
	.byte	9			| NT_LIBRARY
	.byte	64			| after graphics.library
	.long	name
	.long	id
	.long	inittab

name:	.asciz	"layers.library"
	.ascii	"$VER: "
id:	.asciz	"layers 40.100 (1.1.2027) OpenKick\r\n"
	.globl	_l_gfxname
_l_gfxname:	.asciz	"graphics.library"
	.even

inittab:
	.long	42			| struct Base, see layers.c
	.long	vectors
	.long	0
	.long	_l_init

vectors:
	.long	open, close, null, null
	.long	InitLayers, CreateUpfrontLayer, CreateBehindLayer, UpfrontLayer, BehindLayer		| -30
	.long	MoveLayer, SizeLayer, ScrollLayer, BeginUpdate, EndUpdate				| -60
	.long	DeleteLayer, LockLayer, UnlockLayer, LockLayers, UnlockLayers, LockLayerInfo		| -90
	.long	SwapBits, WhichLayer, UnlockLayerInfo, NewLayerInfo, DisposeLayerInfo			| -126
	.long	FattenLayerInfo, ThinLayerInfo, MoveLayerInFrontOf, InstallClipRegion, MoveSizeLayer	| -156
	.long	CreateUpfrontHookLayer, CreateBehindHookLayer, InstallLayerHook, InstallLayerInfoHook	| -186
	.long	SortLayerCR, DoHookClipRects								| -210
	.long	-1

open:	addq.w	#1,32(a6)
	move.l	a6,d0
	rts
close:	subq.w	#1,32(a6)
null:	moveq	#0,d0
	rts

| these two make the plain calls out of the hook ones
CreateUpfrontLayer:
	move.l	a3,-(sp)
	sub.l	a3,a3
	bsr.s	CreateUpfrontHookLayer
	move.l	(sp)+,a3
	rts
CreateBehindLayer:
	move.l	a3,-(sp)
	sub.l	a3,a3
	bsr.s	CreateBehindHookLayer
	move.l	(sp)+,a3
	rts

	.macro	stub n
\n:	move.l	a4,-(sp)
	move.l	a6,a4
	bsr.w	_l_\n
	move.l	(sp)+,a4
	rts
	.endm

	stub	CreateUpfrontHookLayer
	stub	CreateBehindHookLayer
	stub	InitLayers
	stub	UpfrontLayer
	stub	BehindLayer
	stub	MoveLayer
	stub	SizeLayer
	stub	ScrollLayer
	stub	BeginUpdate
	stub	EndUpdate
	stub	DeleteLayer
	stub	LockLayers
	stub	UnlockLayers
	stub	SwapBits
	stub	WhichLayer
	stub	NewLayerInfo
	stub	DisposeLayerInfo
	stub	FattenLayerInfo
	stub	ThinLayerInfo
	stub	MoveLayerInFrontOf
	stub	InstallClipRegion
	stub	MoveSizeLayer
	stub	InstallLayerHook
	stub	InstallLayerInfoHook
	stub	SortLayerCR
	stub	DoHookClipRects

| the four locks keep every register
LockLayer:				| a1 layer
	movem.l	d0-d1/a0-a1/a6,-(sp)
	lea	72(a1),a0
	bra.s	1f
LockLayerInfo:				| a0 info
	movem.l	d0-d1/a0-a1/a6,-(sp)
	lea	24(a0),a0
1:	move.l	4.w,a6
	jsr	-564(a6)		| ObtainSemaphore
	movem.l	(sp)+,d0-d1/a0-a1/a6
	rts
UnlockLayer:				| a0 layer
	movem.l	d0-d1/a0-a1/a6,-(sp)
	lea	72(a0),a0
	bra.s	2f
UnlockLayerInfo:			| a0 info
	movem.l	d0-d1/a0-a1/a6,-(sp)
	lea	24(a0),a0
2:	move.l	4.w,a6
	jsr	-570(a6)		| ReleaseSemaphore
	movem.l	(sp)+,d0-d1/a0-a1/a6
	rts

| void l_hook(struct Hook *h, APTR object, APTR message): a0, a2, a1
	.globl	_l_hook
_l_hook:
	movem.l	a2/a4,-(sp)
	move.l	12(sp),a0
	move.l	16(sp),a2
	move.l	20(sp),a1
	pea	1f(pc)
	move.l	8(a0),-(sp)
	rts
1:	movem.l	(sp)+,a2/a4
	rts
