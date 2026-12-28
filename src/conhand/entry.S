| SPDX-License-Identifier: MPL-2.0
| CON: and RAW: for OpenKick: start of the process, ROMTag. The rest is in conhand.c.
| Written from the NDK headers, the public packet documents and tests against the original.
	.text

| dos.library starts a process here for every window, or it is the first word of a LoadSeg file.
| console.device draws in the caller's task, and what has patched graphics.library uses that stack too: 3200 bytes are not much. Take one of our own.
	.globl	_c_entry
_c_entry:
	move.l	4.w,a6
	move.l	276(a6),a0		| ThisTask: PrismD gives CON: and RAW: a larger one already
	move.l	62(a0),d0
	sub.l	58(a0),d0
	cmp.l	#STACK,d0
	jge	_c_main
	move.l	#STACK+12,d0
	moveq	#1,d1			| MEMF_PUBLIC
	jsr	-198(a6)		| AllocMem
	tst.l	d0
	jeq	_c_main			| no memory: on the old stack
	move.l	d0,a0			| struct StackSwapStruct, then the stack
	lea	12(a0),a1
	move.l	a1,(a0)
	add.l	#STACK,a1
	move.l	a1,4(a0)
	move.l	a1,8(a0)
	move.l	a0,a2
	jsr	-732(a6)		| StackSwap
	jsr	_c_main
	move.l	a2,a0
	move.l	4.w,a6
	jsr	-732(a6)
	move.l	a2,a1
	move.l	#STACK+12,d0
	jsr	-210(a6)		| FreeMem
	moveq	#0,d0
	rts

STACK = 6000

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_c_end
	.byte	0			| not started at reset: dos.library finds it by name
	.byte	40			| version
	.byte	0
	.byte	-121
	.long	name
	.long	id
	.long	_c_entry

name:	.asciz	"con-handler"
id:	.asciz	"con-handler 40.100 (1.1.2027) OpenKick\r\n"
	.even
