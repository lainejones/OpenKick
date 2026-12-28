| SPDX-License-Identifier: MPL-2.0
| utility.library for OpenKick: ROMTag, vectors, and the parts where speed or
| registers matter. The rest is in utility.c.
| Written from the NDK headers, the autodocs and tests against the original.
| Assemble with -m68020 (sets __mc68020__) or -m68000.

	.text

	moveq	#-1,d0			| not a program
	rts

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_u_end
	.byte	0x81			| RTF_AUTOINIT | RTF_COLDSTART
	.byte	40			| version
	.byte	9			| NT_LIBRARY
	.byte	103			| priority
	.long	_u_name
	.long	_u_id
	.long	inittab

	.globl	_u_name
_u_name:
	.asciz	"utility.library"
	.globl	_u_id
_u_id:
	.asciz	"utility 40.100 (1.1.2027) OpenKick\r\n"
	.even

inittab:
	.long	128			| library base, see utility.c
	.long	vectors
	.long	0
	.long	_u_init

vectors:
	.long	_u_open, _u_close, null, null		|  -6 .. -24
	.long	_FindTagItem				| -30
	.long	_GetTagData				| -36
	.long	_u_PackBoolTags				| -42
	.long	_NextTagItem				| -48
	.long	_u_FilterTagChanges			| -54
	.long	_u_MapTags				| -60
	.long	_u_AllocateTagItems			| -66
	.long	_u_CloneTagItems			| -72
	.long	_u_FreeTagItems				| -78
	.long	_u_RefreshTagItemClones			| -84
	.long	_TagInArray				| -90
	.long	_u_FilterTagItems			| -96
	.long	_CallHookPkt				| -102
	.long	null, null				| -108 -114
	.long	Amiga2Date				| -120
	.long	Date2Amiga				| -126
	.long	_u_CheckDate				| -132
	.long	_UMult32				| -138 (the low 32 bits do not depend on the sign)
	.long	_UMult32				| -144
	.long	_SDivMod32				| -150
	.long	_UDivMod32				| -156
	.long	_Stricmp				| -162
	.long	_Strnicmp				| -168
	.long	_ToUpper				| -174
	.long	_ToLower				| -180
	.long	_u_ApplyTagChanges			| -186
	.long	null					| -192
	.long	_SMult64				| -198
	.long	_UMult64				| -204
	.long	_u_PackStructureTags			| -210
	.long	_u_UnpackStructureTags			| -216
	.long	_u_AddNamedObject			| -222
	.long	_u_AllocNamedObjectA			| -228
	.long	AttemptRemNamedObject		| -234
	.long	_u_FindNamedObject			| -240
	.long	FreeNamedObject			| -246
	.long	_u_NamedObjectName			| -252
	.long	_u_ReleaseNamedObject			| -258
	.long	_u_RemNamedObject			| -264
	.long	_u_GetUniqueID				| -270
	.long	null, null, null, null			| -276 .. -294
	.long	-1

null:	moveq	#0,d0
	rts

| ------------------------------------------------------------------ tags

| item d0 = FindTagItem(tag d0, list a0)
	.globl	_FindTagItem
_FindTagItem:
	move.l	a0,d1
	beq.s	3f
1:	move.l	(a0)+,d1
	cmp.l	d0,d1
	beq.s	2f
	subq.l	#3,d1
	bls.s	4f
	addq.l	#4,a0
	bra.s	1b
2:	subq.l	#3,d1			| found - unless a control tag was asked for
	bls.s	4f
	move.l	a0,d0
	subq.l	#4,d0
	rts
3:	moveq	#0,d0
	rts
4:	beq.s	6f			| TAG_SKIP
	addq.l	#1,d1
	beq.s	5f			| TAG_MORE
	addq.l	#1,d1
	bne.s	3b			| TAG_DONE
	addq.l	#4,a0			| TAG_IGNORE
	bra.s	1b
5:	move.l	(a0),a0
	move.l	a0,d1
	bne.s	1b
	bra.s	3b
6:	move.l	(a0)+,d1
	lsl.l	#3,d1
	add.l	d1,a0
	bra.s	1b

| data d0 = GetTagData(tag d0, default d1, list a0)
	.globl	_GetTagData
_GetTagData:
	move.l	d1,-(sp)
	bsr.s	_FindTagItem
	move.l	(sp)+,d1
	tst.l	d0
	beq.s	1f
	move.l	d0,a0
	move.l	4(a0),d0
	rts
1:	move.l	d1,d0
	rts

| item d0 = NextTagItem(&state a0)
	.globl	_NextTagItem
_NextTagItem:
	move.l	(a0),d0
	beq.s	3f
	move.l	d0,a1
1:	move.l	(a1)+,d0
	subq.l	#3,d0
	bls.s	4f
	addq.l	#4,a1
	move.l	a1,(a0)
	move.l	a1,d0
	subq.l	#8,d0
	rts
2:	moveq	#0,d0
	move.l	d0,(a0)
3:	rts
4:	beq.s	6f
	addq.l	#1,d0
	beq.s	5f
	addq.l	#1,d0
	bne.s	2b
	addq.l	#4,a1
	bra.s	1b
5:	move.l	(a1),a1
	move.l	a1,d0
	bne.s	1b
	bra.s	2b
6:	move.l	(a1)+,d0
	lsl.l	#3,d0
	add.l	d0,a1
	bra.s	1b

| bool d0 = TagInArray(tag d0, array a0)
	.globl	_TagInArray
_TagInArray:
	move.l	(a0)+,d1
	beq.s	1f
	cmp.l	d0,d1
	bne.s	_TagInArray
	moveq	#1,d0
	rts
1:	moveq	#0,d0
	rts

| CallHookPkt(hook a0, object a2, message a1)
	.globl	_CallHookPkt
_CallHookPkt:
	move.l	8(a0),-(sp)		| h_Entry
	rts

| ------------------------------------------------------------------ integer maths
| All of these keep every register except d0/d1.

#ifdef __mc68020__

	.globl	_UMult32
_UMult32:
	muls.l	d1,d0
	rts

	.globl	_SDivMod32
_SDivMod32:
	divsl.l	d1,d1:d0
	rts

	.globl	_UDivMod32
_UDivMod32:
	divul.l	d1,d1:d0
	rts

#else

	.globl	_UMult32
_UMult32:
	movem.l	d2-d3,-(sp)
	move.l	d0,d2
	move.l	d1,d3
	swap	d2
	swap	d3
	mulu.w	d1,d2
	mulu.w	d0,d3
	add.w	d3,d2
	swap	d2
	clr.w	d2
	mulu.w	d1,d0
	add.l	d2,d0
	movem.l	(sp)+,d2-d3
	rts

	.globl	_SDivMod32
_SDivMod32:
	tst.l	d0
	bmi.s	2f
	tst.l	d1
	bpl.s	_UDivMod32
	neg.l	d1			| + / -
	bsr	_UDivMod32
	neg.l	d0
	rts
2:	neg.l	d0
	tst.l	d1
	bpl.s	3f
	neg.l	d1			| - / -
	bsr	_UDivMod32
	neg.l	d1
	rts
3:	bsr.s	_UDivMod32		| - / +
	neg.l	d0
	neg.l	d1
	rts

	.globl	_UDivMod32
_UDivMod32:
	movem.l	d2-d3,-(sp)
	move.l	d1,d2
	swap	d2
	tst.w	d2
	bne.s	2f
	move.w	d1,d3			| divisor below 65536: two hardware divisions
	move.w	d0,d2
	clr.w	d0
	swap	d0
	divu.w	d3,d0			| (a zero divisor traps here, as DIVUL would)
	move.l	d0,d1
	swap	d0
	move.w	d2,d1
	divu.w	d3,d1
	move.w	d1,d0
	clr.w	d1
	swap	d1
	movem.l	(sp)+,d2-d3
	rts
2:	move.l	d1,d2			| the quotient has at most 16 bits
	move.l	d0,d1
	clr.w	d1
	swap	d1
	swap	d0
	clr.w	d0
	moveq	#15,d3
3:	add.l	d0,d0
	addx.l	d1,d1
	cmp.l	d2,d1
	bcs.s	4f
	sub.l	d2,d1
	addq.w	#1,d0
4:	dbra	d3,3b
	movem.l	(sp)+,d2-d3
	rts

| what gcc calls for * / % on a 68000: arguments on the stack
	.globl	___mulsi3
___mulsi3:
	move.l	4(sp),d0
	move.l	8(sp),d1
	bra	_UMult32
	.globl	___udivsi3
___udivsi3:
	move.l	4(sp),d0
	move.l	8(sp),d1
	bra	_UDivMod32
	.globl	___umodsi3
___umodsi3:
	move.l	4(sp),d0
	move.l	8(sp),d1
	bsr	_UDivMod32
	move.l	d1,d0
	rts

#endif

| 64 bit products from 16 bit pieces on every CPU: the 68060 has no MULx.L with
| a 64 bit result, and nothing can emulate it this early in the boot.
| Low half in d0, high half in d1.
	.globl	_SMult64
_SMult64:
	movem.l	d2-d3,-(sp)
	move.l	d0,d2
	move.l	d1,d3
	bsr.s	_UMult64
	tst.l	d2
	bpl.s	1f
	sub.l	d3,d1
1:	tst.l	d3
	bpl.s	2f
	sub.l	d2,d1
2:	movem.l	(sp)+,d2-d3
	rts

	.globl	_UMult64
_UMult64:
	movem.l	d2-d5,-(sp)
	move.l	d0,d2
	swap	d2			| a high
	move.l	d1,d3
	swap	d3			| b high
	move.w	d0,d4			| a low
	mulu.w	d1,d0			| al * bl
	move.w	d2,d5
	mulu.w	d1,d5			| ah * bl
	mulu.w	d3,d4			| al * bh
	mulu.w	d3,d2			| ah * bh
	move.l	d0,d1
	clr.w	d1
	swap	d1
	add.l	d1,d5			| cannot carry
	add.l	d4,d5
	bcc.s	1f
	add.l	#0x10000,d2
1:	swap	d5
	moveq	#0,d1
	move.w	d5,d1
	add.l	d2,d1
	move.w	d0,d5
	move.l	d5,d0
	movem.l	(sp)+,d2-d5
	rts

| The original leaves a0/a1 alone in these four, so somebody may count on it.
	.macro	KEEP name
\name:	movem.l	a0-a1,-(sp)
	bsr	_u_\name
	movem.l	(sp)+,a0-a1
	rts
	.endm
	KEEP	Amiga2Date
	KEEP	Date2Amiga
	KEEP	AttemptRemNamedObject
	KEEP	FreeNamedObject

| ------------------------------------------------------------------ strings
| ISO 8859-1. locale.library puts its own versions in place of these four.
| As in the original, 0xE0-0xFE are all taken for the small letters of
| 0xC0-0xDE, so that D7 and F7 (times and divide) are a pair as well.

	.globl	_ToUpper
_ToUpper:
	and.l	#0xFF,d0
fold:	cmp.b	#'a',d0
	bcs.s	2f
	cmp.b	#'z',d0
	bls.s	1f
	cmp.b	#0xE0,d0
	bcs.s	2f
	cmp.b	#0xFE,d0
	bhi.s	2f
1:	sub.b	#0x20,d0
2:	rts

	.globl	_ToLower
_ToLower:
	and.l	#0xFF,d0
	cmp.b	#'A',d0
	bcs.s	2f
	cmp.b	#'Z',d0
	bls.s	1f
	cmp.b	#0xC0,d0
	bcs.s	2f
	cmp.b	#0xDE,d0
	bhi.s	2f
1:	add.b	#0x20,d0
2:	rts

| <0, 0, >0 d0 = Stricmp(a0, a1)
	.globl	_Stricmp
_Stricmp:
	moveq	#0,d0
1:	move.b	(a0)+,d0
	move.b	(a1)+,d1
	cmp.b	d0,d1
	bne.s	3f
2:	tst.b	d0
	bne.s	1b
	rts				| d0 = 0
3:	bsr.s	differ
	beq.s	2b
	rts

| the same, d0 = most characters to look at
	.globl	_Strnicmp
_Strnicmp:
	move.l	d2,-(sp)
	move.l	d0,d2
	moveq	#0,d0
1:	subq.l	#1,d2
	bmi.s	4f
	move.b	(a0)+,d0
	move.b	(a1)+,d1
	cmp.b	d0,d1
	bne.s	3f
2:	tst.b	d0
	bne.s	1b
	move.l	(sp)+,d2
	rts
3:	bsr.s	differ
	beq.s	2b
	move.l	(sp)+,d2
	rts
4:	moveq	#0,d0
	move.l	(sp)+,d2
	rts

| Two characters that are not the same byte. Z set and d0 not 0 if they differ
| only in case, else d0 = -1 or 1. Compared as capitals: Z comes before ].
differ:
	bsr	fold
	exg	d0,d1
	bsr	fold			| d1 first, d0 second string
	cmp.b	d0,d1
	beq.s	1f
	bcs.s	2f
	moveq	#1,d0
1:	rts
2:	moveq	#-1,d0
	rts
