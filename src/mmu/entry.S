| SPDX-License-Identifier: MPL-2.0
| okmmu.library for OpenKick: ROMTag and vectors. The rest is in mmu.c and super.S.
| The code is for the 68020 and up; on a 68000 or 68010 the library does not open.

BASESIZE = 3072					| at least sizeof(struct Base) in mmu.c
VECTORS	= 11
FRONT	= (VECTORS*6+3)/4*4			| MakeLibrary rounds this part up to longs

	.text
	moveq	#-1,d0				| not a program
	rts

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_m_end
	.byte	0x80				| RTF_AUTOINIT
	.byte	1				| version
	.byte	9				| NT_LIBRARY
	.byte	0
	.long	_m_name
	.long	_m_id
	.long	inittab

	.globl	_m_name, _m_id
_m_name: .asciz	"okmmu.library"
_m_id:	.asciz	"okmmu.library 1.5 (1.1.2027) OpenKick\r\n"
	.even

inittab:
	.long	BASESIZE, vectors, 0, init
vectors:
	.long	open, close, null, null
	.long	_MMUInfo, _MMUGetMap, _MMUSetMap, _MMUEnable, _MMUDisable, _MMURomToFast, _MMUCopyback
	.long	-1

init:	btst	#1,297(a6)			| AttnFlags: 68020 or better
	beq.s	1f
	move.l	d0,-(sp)
	bsr	_m_init
	addq.l	#4,sp
	rts
1:	move.l	d0,a1				| give the library base back
	lea	-FRONT(a1),a1
	move.l	#BASESIZE+FRONT,d0
	jsr	-210(a6)			| FreeMem
	moveq	#0,d0
	rts

open:	addq.w	#1,32(a6)
	move.l	a6,d0
	rts
close:	subq.w	#1,32(a6)
null:	moveq	#0,d0				| it never leaves: the tables may be in use
	rts
