| SPDX-License-Identifier: MPL-2.0
| mathieeesingbas.library for OpenKick: ROMTag, vectors and the FPU versions. The integer versions
| are in singbas.c. One build for 68020 and up, with or without an FPU.
| Every call returns with the condition codes of its result, as the originals do.

	.text
	moveq	#-1,d0				| not a program
	rts

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_s_end
	.byte	0x81				| RTF_AUTOINIT | RTF_COLDSTART
	.byte	40				| version
	.byte	9				| NT_LIBRARY
	.byte	0				| priority
	.long	name, id, inittab
name:	.asciz	"mathieeesingbas.library"
id:	.asciz	"mathieeesingbas 40.100 (1.1.2027) OpenKick\r\n"
	.even
inittab: .long	34, vectors, 0, init
vectors:
	.word	-1				| offsets from here
	.word	open-vectors, close-vectors, null-vectors, null-vectors
	.word	fix-vectors, flt-vectors, cmp-vectors, tst-vectors, abs-vectors, neg-vectors
vadd:	.word	add-vectors, sub-vectors, mul-vectors, div-vectors, floor-vectors, ceil-vectors
	.word	-1
fast:	.word	fadd-vectors, fsub-vectors, fmul-vectors, fdiv-vectors		| instead of add ... div

init:	move.l	d0,a0
	move.b	#9,8(a0)			| NT_LIBRARY
	move.b	#6,14(a0)			| LIBF_SUMUSED | LIBF_CHANGED
	move.w	#40,20(a0)
	move.w	#100,22(a0)
	lea	name(pc),a1
	move.l	a1,10(a0)
	lea	id(pc),a1
	move.l	a1,24(a0)
	moveq	#0x70,d1			| 68881, 68882, or the one in a 68040
	and.w	296(a6),d1			| AttnFlags. A 68060's FPU is still off now and has no flag
	beq.s	2f
	movem.l	d0/d2/a2-a3,-(sp)
	lea	vectors(pc),a2
	lea	fast(pc),a3
	lea	-66(a0),a0
	moveq	#3,d2
1:	move.w	(a3)+,d1
	lea	(a2,d1.w),a1
	move.l	a1,2(a0)			| the address of its JMP
	subq.l	#6,a0
	dbf	d2,1b
	lea	ffix(pc),a1
	move.l	a1,-30+66+24+2(a0)		| a0 is at -90 now
	jsr	-636(a6)			| CacheClearU
	movem.l	(sp)+,d0/d2/a2-a3
2:	rts

open:	addq.w	#1,32(a6)
	move.l	a6,d0
	rts
close:	subq.w	#1,32(a6)
null:	moveq	#0,d0
	rts

| the simple ones. Single precision: sign, 8 bits exponent, 23 bits
abs:	bclr	#31,d0
	tst.l	d0
	rts
neg:	bchg	#31,d0				| zero too, like the original
	tst.l	d0
	rts
tst:	move.l	d0,d1
	add.l	d1,d1
	beq.s	zero
	tst.l	d0
	bmi.s	minus
plus:	moveq	#1,d0
	rts
minus:	moveq	#-1,d0
	rts
zero:	moveq	#0,d0
	rts
cmp:	move.l	d0,a0				| both zero, of whatever sign?
	or.l	d1,d0
	add.l	d0,d0
	beq.s	zero
	move.l	a0,d0
	bpl.s	1f
	tst.l	d1
	bpl.s	1f
	exg	d0,d1				| both below zero: the larger number is the smaller one
1:	cmp.l	d1,d0
	beq.s	zero
	bgt.s	plus
	bra.s	minus

	.macro	CALL2 f
	move.l	d1,-(sp)
	move.l	d0,-(sp)
	bsr	\f
	addq.l	#8,sp
	tst.l	d0
	rts
	.endm
fix:	CALL2	_s_fix
flt:	CALL2	_s_flt
floor:	CALL2	_s_floor
ceil:	CALL2	_s_ceil
add:	CALL2	_s_add
sub:	bchg	#31,d1
	bra.s	add
mul:	CALL2	_s_mul
div:	CALL2	_s_div

	.macro	FOP op
	.word	0xF23C - 0x3C, 0x4400		| fmove.s d0,fp0
	.word	0xF201, 0x4400 + \op		| f<op>.s d1,fp0
	.word	0xF200, 0x6400			| fmove.s fp0,d0
	tst.l	d0
	rts
	.endm
| the originals too round to the nearest here with an FPU, and cut off without one
ffix:	.word	0xF200, 0x4400			| fmove.s d0,fp0
	.word	0xF200, 0x6000			| fmove.l fp0,d0
	tst.l	d0
	rts
fadd:	FOP	0x22
fsub:	FOP	0x28
fmul:	FOP	0x23
fdiv:	FOP	0x20
