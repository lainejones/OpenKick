| SPDX-License-Identifier: MPL-2.0
| timer.device for OpenKick: ROMTag and vectors; the rest is in timer.c.
| Written from the NDK headers, the autodocs and tests against the original (docs/timer.md).

	.text

	moveq	#-1,d0			| not a program
	rts

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_t_end
	.byte	0x81			| RTF_AUTOINIT, RTF_COLDSTART
	.byte	40			| version
	.byte	3			| NT_DEVICE
	.byte	50			| priority
	.long	_t_name
	.long	_t_id
	.long	inittab

	.globl	_t_name
	.globl	_t_id
_t_name:
	.asciz	"timer.device"
_t_id:
	.asciz	"timer 40.103 (1.1.2027) OpenKick\r\n"
	.even

inittab:
	.long	DEVSIZE			| struct Dev, see timer.c
	.long	vectors
	.long	0
	.long	_t_init

vectors:
	.long	_t_open, _t_close, null, null		|  -6 .. -24
	.long	_t_beginio, _t_abortio			| -30 -36
	.long	_t_AddTime, _t_SubTime, _t_CmpTime	| -42 -48 -54
	.long	_t_ReadEClock, GetSysTime		| -60 -66
	.long	-1

null:	moveq	#0,d0
	rts

GetSysTime:
	move.l	a0,-(sp)		| promised: a0 stays
	jsr	_t_GetSysTime
	move.l	(sp)+,a0
	rts

| the functions that promise a0 and a1. dest a0, source a1
_t_AddTime:
	move.l	4(a0),d0
	add.l	4(a1),d0
	move.l	(a0),d1
	add.l	(a1),d1
1:	cmp.l	#1000000,d0		| as 3.1: signed, until it is tidy
	jlt	2f
	sub.l	#1000000,d0
	addq.l	#1,d1
	jra	1b
2:	move.l	d1,(a0)
	move.l	d0,4(a0)
	rts
_t_SubTime:
	move.l	(a0),d1
	sub.l	(a1),d1
	move.l	4(a0),d0
	sub.l	4(a1),d0
	jge	2f
1:	subq.l	#1,d1
	add.l	#1000000,d0
	jlt	1b
2:	move.l	d1,(a0)
	move.l	d0,4(a0)
	rts
| 0 the same, 1 dest is earlier, -1 dest is later
_t_CmpTime:
	move.l	(a0),d0
	cmp.l	(a1),d0
	jne	1f
	move.l	4(a0),d0
	cmp.l	4(a1),d0
	jne	1f
	moveq	#0,d0
	rts
1:	jhi	2f
	moveq	#1,d0
	rts
2:	moveq	#-1,d0
	rts

| the vertical blank server: 0 and Z, so that the others get their turn
	.globl	_t_vbserver
_t_vbserver:
	jsr	_t_vblank
	moveq	#0,d0
	rts

| d0 what to write to the control register, with the strobe; a0 low byte of the counter, a1 control register. See timer.c
| Three times the same: first to have the code in the cache (fetched in between, it would take a tick more), then to see the pace, then with the strobe.
| The real chip loads a tick or two after that, and takes what is in the latch THEN: so three idle accesses before anybody writes there.
	.globl	_t_strobe
_t_strobe:
	movem.l	d2-d5,-(sp)
	move.b	d0,d2
	move.b	d0,d3
	and.b	#0xef,d3		| CIACRBF_LOAD
	moveq	#1,d4
	moveq	#0,d5
1:	move.b	(a0),d0
	move.b	d3,(a1)
	move.b	(a0),d1
	tst.w	d4
	jmi	2f
	move.b	d0,d5
	sub.b	d1,d5
	dbra	d4,1b
	move.b	d2,d3
	jra	1b
2:	tst.b	(a1)
	tst.b	(a1)
	tst.b	(a1)
	lsl.w	#8,d5
	move.b	d0,d5
	move.l	d5,d0
	movem.l	(sp)+,d2-d5
	rts
