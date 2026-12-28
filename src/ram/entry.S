| SPDX-License-Identifier: MPL-2.0
| RAM: handler for OpenKick: start of the process, ROMTag. The rest is in ram.c.
| Written from the NDK headers, the public packet documents and tests against the original.
	.text

| A process starts here: from dos.library through rt_Init, or as the first word of a LoadSeg file.
| The stack that RAM:'s device node gives (1200 bytes with 3.1) is small: take one of our own.
	.globl	_k_entry
_k_entry:
	move.l	4.w,a6
	move.l	276(a6),a0		| ThisTask: OpenKick's dos.library gives enough already
	move.l	62(a0),d0
	sub.l	58(a0),d0
	cmp.l	#STACK,d0
	jge	1f
	move.l	#STACK+12,d0
	moveq	#1,d1			| MEMF_PUBLIC
	jsr	-198(a6)		| AllocMem
	tst.l	d0
	jeq	1f
	move.l	d0,a0			| struct StackSwapStruct, then the stack
	lea	12(a0),a1
	move.l	a1,(a0)
	add.l	#STACK,a1
	move.l	a1,4(a0)
	move.l	a1,8(a0)
	move.l	a0,a2
	jsr	-732(a6)		| StackSwap
	jsr	_k_main			| comes back only if the start failed
	move.l	a2,a0
	move.l	4.w,a6
	jsr	-732(a6)
	move.l	a2,a1
	move.l	#STACK+12,d0
	jsr	-210(a6)		| FreeMem
	moveq	#20,d0
	rts
1:	jra	_k_main			| or no memory: on the old stack, which will not find any either

STACK = 4096

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_k_end
	.byte	0			| not started at reset: dos.library finds it by name
	.byte	40			| version
	.byte	0
	.byte	-123
	.long	name
	.long	id
	.long	_k_entry

name:	.asciz	"ram-handler"
id:	.asciz	"ram 40.100 (1.1.2027) OpenKick\r\n"
	.globl	_k_dosname, _k_utilname, _k_volname, _k_timername
_k_dosname:	.asciz	"dos.library"
_k_utilname:	.asciz	"utility.library"
_k_timername:	.asciz	"timer.device"
_k_volname:	.asciz	"Ram Disk"
	.even

| LONG k_hook(struct Hook *hook, APTR object, APTR message)
	.globl	_k_hook
_k_hook:
	movem.l	d2-d7/a2-a6,-(sp)
	movem.l	48(sp),a0/a2/a3
	move.l	a3,a1
	move.l	8(a0),a3
	jsr	(a3)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
