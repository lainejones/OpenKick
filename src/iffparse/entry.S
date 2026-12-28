| SPDX-License-Identifier: MPL-2.0
| iffparse.library for LIBS:. The functions take their registers as they come, see iffparse.c.

	.text

	moveq	#-1,d0			| not a program
	rts

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_p_end
	.byte	0x80			| RTF_AUTOINIT
	.byte	40			| version
	.byte	9			| NT_LIBRARY
	.byte	0
	.long	name
	.long	id
	.long	inittab

name:	.asciz	"iffparse.library"
	.ascii	"$VER: "
id:	.asciz	"iffparse 40.100 (1.1.2027) OpenKick\r\n"
	.globl	_p_dosname, _p_clipname
_p_dosname:	.asciz	"dos.library"
_p_clipname:	.asciz	"clipboard.device"
	.even

inittab:
	.long	46			| struct Base, see iffparse.c
	.long	vectors
	.long	0
	.long	_p_init

vectors:
	.long	_p_open, _p_close, _p_expunge, null
	.long	_p_AllocIFF, _p_OpenIFF, _p_ParseIFF, _p_CloseIFF, _p_FreeIFF			| -30
	.long	_p_ReadChunkBytes, _p_WriteChunkBytes, _p_ReadChunkRecords, _p_WriteChunkRecords	| -60
	.long	_p_PushChunk, _p_PopChunk, null, _p_EntryHandler, _p_ExitHandler			| -84
	.long	_p_PropChunk, _p_PropChunks, _p_StopChunk, _p_StopChunks				| -114
	.long	_p_CollectionChunk, _p_CollectionChunks, _p_StopOnExit				| -138
	.long	_p_FindProp, _p_FindCollection, _p_FindPropContext, _p_CurrentChunk, _p_ParentChunk	| -156
	.long	_p_AllocLocalItem, _p_LocalItemData, _p_SetLocalItemPurge, _p_FreeLocalItem		| -186
	.long	_p_FindLocalItem, _p_StoreLocalItem, _p_StoreItemInContext				| -210
	.long	_p_InitIFF, _p_InitIFFasDOS, _p_InitIFFasClip, _p_OpenClipboard, _p_CloseClipboard	| -228
	.long	_p_GoodID, _p_GoodType, _p_IDtoStr						| -258
	.long	-1

null:	moveq	#0,d0
	rts

| ULONG p_hook(struct Hook *h, APTR object, APTR message): a0, a2, a1. A hook may use d0, d1, a0, a1 only.
	.globl	_p_hook
_p_hook:
	move.l	a2,-(sp)
	move.l	8(sp),a0
	move.l	12(sp),a2
	move.l	16(sp),a1
	pea	1f(pc)
	move.l	8(a0),-(sp)
	rts
1:	move.l	(sp)+,a2
	rts

| gcc's 32 bit product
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
