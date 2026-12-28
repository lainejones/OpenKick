| SPDX-License-Identifier: MPL-2.0
| The disk file system (DOS\0 to DOS\5) for OpenKick: start of the process, ROMTag. The rest is in ffs.c.
| Written from the NDK headers, the published disk format and tests against the original.
	.text

| The segment begins with its length in long words, as L:FastFileSystem does: a node with dn_GlobalVec -1 starts here and runs over the length
| (ori.b #x,d0), one with 0 is started as BCPL is, at global 1 of the table, with the packet in d1. The length covers only what BCPL has to see.
| In the ROM the node's segment is rt_Init: the word for the next segment, which LoadSeg() puts in front of a file, has to be there already (-DINROM).
_k_seg:
#ifdef INROM
	.long	0
#endif
	.globl	_k_entry
_k_entry:
	.long	(tabend-_k_entry)/4
	moveq	#0,d7
	jra	1f
	.globl	_k_bcpl
_k_bcpl:
	move.l	d1,d7
1:	move.l	4.w,a6
	move.l	276(a6),a0		| the drives of the ROM have enough already
	move.l	62(a0),d0
	sub.l	58(a0),d0
	cmp.l	#STACK,d0
	jge	2f
	move.l	#STACK+12,d0
	moveq	#1,d1			| MEMF_PUBLIC
	jsr	-198(a6)		| AllocMem
	tst.l	d0
	jeq	2f
	move.l	d0,a0			| struct StackSwapStruct, then the stack
	lea	12(a0),a1
	move.l	a1,(a0)
	add.l	#STACK,a1
	move.l	a1,4(a0)
	move.l	a1,8(a0)
	jsr	-732(a6)		| StackSwap
2:	move.l	d7,-(sp)
	jsr	_k_main			| comes back only if the start failed
	move.l	4.w,a6
	sub.l	a1,a1
	jsr	-288(a6)		| RemTask: nothing to go back to on the BCPL stack

STACK = 3500				| 1800 are in use at most, and what the drive's device wants
ASK = 6144

| LONG k_ask(LONG (*f)(struct Ask *), struct Ask *a): a requester, on a stack for it alone. Seldom, so it need not be there all the time
	.globl	_k_ask
_k_ask:
	movem.l	d2/a2/a6,-(sp)
	move.l	4.w,a6
	move.l	#ASK+12,d0
	moveq	#1,d1
	jsr	-198(a6)		| AllocMem
	move.l	d0,d2
	jne	3f
	movem.l	16(sp),a0/a1		| no memory: on this one
	move.l	a1,-(sp)
	jsr	(a0)
	addq.l	#4,sp
	jra	4f
3:	move.l	d2,a0
	lea	12(a0),a1
	move.l	a1,(a0)
	add.l	#ASK,a1
	move.l	a1,4(a0)
	move.l	20(sp),-(a1)		| the argument lies there already
	move.l	a1,8(a0)
	move.l	16(sp),a2
	jsr	-732(a6)
	jsr	(a2)
	move.l	d0,a2
	move.l	d2,a0
	move.l	4.w,a6
	jsr	-732(a6)
	move.l	d2,a1
	move.l	#ASK+12,d0
	jsr	-210(a6)		| FreeMem
	move.l	a2,d0
4:	movem.l	(sp)+,d2/a2/a6
	rts

	.balign	4
	.long	0			| globals: offset and number, back to front up to the 0; then the highest one
	.long	1, _k_bcpl-_k_entry
	.long	1
tabend:

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_k_end
	.byte	0			| not started at reset: dos.library finds it by name
	.byte	40			| version
	.byte	0
	.byte	-81
	.long	name
	.long	id
	.long	_k_seg

name:	.asciz	"filesystem"
id:	.asciz	"fs 40.100 (1.1.2027) OpenKick\r\n"
	.globl	_k_dosname
_k_dosname:	.asciz	"dos.library"
	.even

| the disk was changed: a1 = struct Change
	.globl	_k_changed
_k_changed:
	move.l	a6,-(sp)
	move.l	4.w,a6
	move.l	4(a1),d0
	move.l	(a1),a1
	jsr	-324(a6)		| Signal
	move.l	(sp)+,a6
	moveq	#0,d0
	rts

| LONG k_hook(struct Hook *hook, APTR object, APTR message)
	.globl	_k_hook
_k_hook:
	move.l	a2,-(sp)
	move.l	8(sp),a0
	move.l	12(sp),a2
	move.l	16(sp),a1
	move.l	8(a0),d0
	pea	1f(pc)
	move.l	d0,-(sp)
	rts
1:	move.l	(sp)+,a2
	rts

| 32 bit arithmetic for a 68000. Divisors are block and table sizes: below 65536, two DIVU do
	.globl	___mulsi3, ___udivsi3, ___umodsi3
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
___umodsi3:
	move.l	8(sp),d1
	move.l	4(sp),d0
	jsr	divide
	move.l	d1,d0
	rts
___udivsi3:
	move.l	8(sp),d1
	move.l	4(sp),d0
divide:	move.l	d2,-(sp)			| d0 / d1: d0, rest d1
	move.l	d1,d2
	swap	d2
	tst.w	d2
	jne	1f
	moveq	#0,d2
	swap	d0			| d0 = low:high
	move.w	d0,d2			| d2 = 0:high
	divu.w	d1,d2			| d2 = rest:quotient's upper half
	move.w	d2,d0			| d0 = low:upper
	swap	d0			| d0 = upper:low
	move.w	d0,d2			| d2 = rest:low
	divu.w	d1,d2			| d2 = rest:lower
	move.w	d2,d0			| d0 = upper:lower
	clr.w	d2
	swap	d2
	move.l	d2,d1
	move.l	(sp)+,d2
	rts
1:	move.l	d3,-(sp)			| never in practice
	moveq	#0,d2
	moveq	#31,d3
2:	add.l	d0,d0
	addx.l	d2,d2
	cmp.l	d1,d2
	jcs	3f
	sub.l	d1,d2
	addq.b	#1,d0
3:	dbra	d3,2b
	move.l	d2,d1
	move.l	(sp)+,d3
	move.l	(sp)+,d2
	rts
