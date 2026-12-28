| SPDX-License-Identifier: MPL-2.0
| okicon.library: the colour part of OpenKick's icon.library, in the ROM (or from LIBS:). Only that one calls it (src/icon/extra.h).

	.text

	moveq	#-1,d0			| not a program
	rts

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_o_end
	.byte	0x80			| RTF_AUTOINIT
	.byte	1			| version
	.byte	9			| NT_LIBRARY
	.byte	0
	.long	name
	.long	id
	.long	inittab

name:	.asciz	"okicon.library"
	.ascii	"$VER: "
id:	.asciz	"okicon 1.1 (1.1.2027) OpenKick\r\n"
	.even

inittab:
	.long	50			| struct Base, see okicon.c
	.long	vectors
	.long	0
	.long	_o_init

vectors:
	.long	_o_open, _o_close, _o_expunge, null
	.long	_o_Load				| -30
	.long	_o_Save				| -36
	.long	-1

null:	moveq	#0,d0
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
