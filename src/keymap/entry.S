| SPDX-License-Identifier: MPL-2.0
| keymap.library for OpenKick: ROMTag, vectors, register glue. The rest is in keymap.c, the US keymap in usa.S.
| Written from the NDK headers, the public description of the keymap format and tests against the original.
	.text

	moveq	#-1,d0			| not a program
	rts

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_k_end
	.byte	0x81			| RTF_AUTOINIT | RTF_COLDSTART
	.byte	40			| version
	.byte	9			| NT_LIBRARY
	.byte	40			| priority
	.long	_k_name
	.long	_k_id
	.long	inittab

	.globl	_k_name, _k_id, _k_resname, _k_usa, _k_usa1
_k_name:	.asciz	"keymap.library"
_k_id:		.asciz	"keymap 40.100 (1.1.2027) OpenKick\r\n"
_k_resname:	.asciz	"keymap.resource"
_k_usa:		.asciz	"usa"
_k_usa1:	.asciz	"usa1"
	.even

inittab:
	.long	160			| library base, see struct Base in keymap.c
	.long	vectors
	.long	0
	.long	init

vectors:
	.long	open, close, null, null	|  -6 .. -24
	.long	setdef			| -30 SetKeyMapDefault(a0)
	.long	askdef			| -36 AskKeyMapDefault()
	.long	mapraw			| -42 MapRawKey(a0,a1,d1,a2)
	.long	mapansi			| -48 MapANSI(a0,d0,a1,d1,a2)
	.long	-1

init:	movem.l	d0/a6,-(sp)
	jsr	_k_init
	movem.l	(sp)+,d0/a6
	rts

open:	addq.w	#1,32(a6)
	move.l	a6,d0
	rts

close:	subq.w	#1,32(a6)
null:	moveq	#0,d0
	rts

setdef:	move.l	a0,36(a6)
	rts

askdef:	move.l	36(a6),d0
	rts

mapraw:	move.l	a2,d0			| no keymap given: the default one
	jne	1f
	move.l	36(a6),d0
1:	move.l	d0,-(sp)
	move.l	d1,-(sp)
	move.l	a1,-(sp)
	move.l	a0,-(sp)
	jsr	_k_mapraw
	lea	16(sp),sp
	rts

mapansi:
	move.l	a2,-(sp)
	jne	1f
	move.l	36(a6),(sp)
1:	move.l	d1,-(sp)
	move.l	a1,-(sp)
	move.l	d0,-(sp)
	move.l	a0,-(sp)
	jsr	_k_mapansi
	lea	20(sp),sp
	rts
