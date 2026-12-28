| SPDX-License-Identifier: MPL-2.0
| openkick.boot: ROMTag and stack. The rest is in boot.c.
| RTF_AFTERDOS: dos.library starts it when the boot disk is mounted and SYS:, C:, LIBS:
| ... exist, after ramlib (-100) and before the Startup-Sequence.

STACK	= 16384

	.text
	moveq	#-1,d0				| not a program
	rts

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_b_end
	.byte	0x04				| RTF_AFTERDOS
	.byte	40				| version
	.byte	0				| NT_UNKNOWN
	.byte	-110				| priority
	.long	name
	.long	id
	.long	init

name:	.asciz	"openkick.boot"
id:	.asciz	"openkick.boot 40.2 (1.1.2027)\r\n"
	.even

| modules are initialised on this stack: the caller's is small
init:
	movem.l	d2/a2/a6,-(sp)
	move.l	4.w,a6
	move.l	#STACK+12,d0
	moveq	#1,d1				| MEMF_PUBLIC
	jsr	-198(a6)			| AllocMem
	move.l	d0,a2
	tst.l	d0
	beq.s	9f
	lea	12(a2),a0			| struct StackSwapStruct at the start of the block
	move.l	a0,(a2)
	add.l	#STACK,a0
	move.l	a0,4(a2)
	move.l	a0,8(a2)
	move.l	a2,a0
	jsr	-732(a6)			| StackSwap
	bsr.w	_boot
	move.l	4.w,a6
	move.l	a2,a0
	jsr	-732(a6)
	move.l	a2,a1
	move.l	#STACK+12,d0
	jsr	-210(a6)			| FreeMem
9:	movem.l	(sp)+,d2/a2/a6
	moveq	#0,d0
	rts
