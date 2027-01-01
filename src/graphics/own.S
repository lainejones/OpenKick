| SPDX-License-Identifier: MPL-2.0
| graphics.library: who has the blitter. BlitLock is -1 when nobody wants it, else the number of those who do less one: the owner, every task in BlitWaitQ (a Node on its stack, ln_Name = the
| task, woken with SIGF_SINGLE and then the owner), and the queue of QBlit() as a whole. That is 3.1's arrangement: its own calls and ours can be mixed.
| The queue: blthd, blttl; bit 15 of beamsync = QBSBlit(). It works in the blitter's interrupt; blitter = the node whose last blit is under way. Flags: 2 the queue owns the blitter, 0x80 it waits
| for the beam, 0x40 it is free for a task that is on its way into the list. All calls keep d0, d1, a0, a1.
	.text
	.even
	.globl	_g_ownload, _g_ownmerge, _g_ask, _g_build
	.globl	_g_OwnBlitter, _g_DisownBlitter, _g_WaitBlit, _g_QBlit, _g_QBSBlit, _g_blitint, _g_beamint, _g_frameint
	blthd = 0x3a
	blttl = 0x3e
	blitterf = 0x2e
	blitlock = 0xaa
	flags = 0xa8
	waitq = 0xae
	rows = 0x15e
	custom = 0xdff000
	IDNest = 0x126
	ThisTask = 0x114
	Wait = -318
	Signal = -324
	SetSignal = -306

| what a MonitorSpec has in ms_LoadView and ms_MrgCop: the view is on the stack, GfxBase in a6
_g_ownload:
	move.l	4(%sp),%a1
	jsr	_g_loadview
	moveq	#0,%d0
	rts
_g_ownmerge:
	move.l	4(%sp),%a1
	jmp	_g_mrgcop

| a routine of a graphics card's driver: all registers are kept, except for the answer
_g_ask:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),%a3
	movem.l	52(%sp),%a0-%a1
	movem.l	60(%sp),%d0-%d1
	move.l	68(%sp),%a6
	move.l	%a0,%a2
	jsr	(%a3)
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
_g_build:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),%a3
	move.l	68(%sp),%a6
	move.l	56(%sp),%a4
	move.l	64(%sp),-(%sp)
	move.l	64(%sp),-(%sp)
	move.l	64(%sp),-(%sp)
	move.l	64(%sp),-(%sp)
	jsr	(%a3)
	lea	16(%sp),%sp
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts

| two words: the upper bits of the line and the rest. Only on line 0 or 256 can they be from two different lines; then once more. Games wait with it: nothing but d0 is touched
	.globl	_g_VBeamPos, _g_k_VBeamPos
_g_VBeamPos:
_g_k_VBeamPos:
	move.l	0xDFF004,%d0
	lsr.l	#8,%d0
	tst.b	%d0
	bne.s	1f
	move.l	0xDFF004,%d0
	lsr.l	#8,%d0
1:	and.l	#0x7FF,%d0
	rts

| the server for the vertical blank: a1 = GfxBase
_g_frameint:
	move.l	%a6,-(%sp)
	move.l	%a1,-(%sp)
	bsr	_g_frame
	addq.l	#4,%sp
	move.l	(%sp)+,%a6
	moveq	#0,%d0
	rts

	.macro	disable			| a0 = SysBase
	move.w	#0x4000,custom+0x9a
	addq.b	#1,IDNest(%a0)
	.endm
	.macro	enable
	subq.b	#1,IDNest(%a0)
	bge.s	9f
	move.w	#0xc000,custom+0x9a
9:
	.endm

_g_OwnBlitter:
	addq.w	#1,blitlock(%a6)		| one instruction: no interrupt gets in between
	bne.s	1f
	rts
1:	move.l	%a0,-(%sp)
	move.l	4.w,%a0
	disable
	bclr	#6,flags+1(%a6)			| given up since that addq, when we were not in the list yet
	beq.s	1f
	enable
	move.l	(%sp)+,%a0
	rts
1:	movem.l	%d0-%d1/%a1-%a3/%a5-%a6,-(%sp)	| behind the others, until somebody hands it over
	lea	-14(%sp),%sp
	move.l	%sp,%a2
	move.l	%a6,%a3
	move.l	%a0,%a6
	clr.w	8(%a2)
	move.l	ThisTask(%a6),10(%a2)
	moveq	#0,%d0
	moveq	#16,%d1
	jsr	SetSignal(%a6)
	lea	waitq+4(%a3),%a0
	move.l	4(%a0),%a1
	move.l	%a2,4(%a0)
	move.l	%a0,(%a2)
	move.l	%a1,4(%a2)
	move.l	%a2,(%a1)
	move.l	%a6,%a0
	enable
2:	moveq	#16,%d0
	jsr	Wait(%a6)
	move.l	%a6,%a0				| a stray signal: still in the list
	disable
	move.l	waitq(%a3),%a1
3:	move.l	(%a1),%d0
	beq.s	4f
	cmp.l	%a1,%a2
	beq.s	5f
	move.l	%d0,%a1
	bra.s	3b
5:	enable
	bra.s	2b
4:	enable
	lea	14(%sp),%sp
	movem.l	(%sp)+,%d0-%d1/%a1-%a3/%a5-%a6
	move.l	(%sp)+,%a0
	rts

_g_DisownBlitter:
	subq.w	#1,blitlock(%a6)
	bge.s	3f
	rts
3:	move.l	%a0,-(%sp)
	move.l	4.w,%a0
	disable
	tst.l	blthd(%a6)			| the queue goes first
	beq.s	2f
	bsr.s	startqueue
	bra.s	1f
2:	bsr.s	handover
1:	enable
	move.l	(%sp)+,%a0
	rts

| both: interrupts off
startqueue:
	or.w	#2,flags(%a6)
	move.w	#0x8040,custom+0x9a
	move.w	#0x8040,custom+0x9c
	rts
handover:					| to the first waiting task
	movem.l	%d0-%d1/%a0-%a1/%a6,-(%sp)
	move.l	waitq(%a6),%a1
	move.l	(%a1),%d0
	beq.s	1f
	move.l	%d0,%a0
	move.l	4(%a1),4(%a0)
	move.l	%d0,waitq(%a6)
	move.l	10(%a1),%a1
	moveq	#16,%d0
	move.l	4.w,%a6
	jsr	Signal(%a6)
	movem.l	(%sp)+,%d0-%d1/%a0-%a1/%a6
	rts
1:	movem.l	(%sp)+,%d0-%d1/%a0-%a1/%a6
	bset	#6,flags+1(%a6)			| counted, but not in the list yet: the next one in OwnBlitter() finds this
	rts

| the first look can come too early (old Agnus) and the bit can go too soon (ECS), so it is read more than once; the CIA reads leave the blitter the bus
_g_WaitBlit:
	btst	#6,custom+2
	btst	#6,custom+2
	beq.s	2f
1:	tst.b	0xbfe001
	tst.b	0xbfe001
	btst	#6,custom+2
	bne.s	1b
	tst.b	0xbfe001
	btst	#6,custom+2
	bne.s	1b
2:	rts

_g_QBSBlit:
	move.l	%d0,-(%sp)
	move.w	rows(%a6),%d0			| no line after the last one
	subq.w	#1,%d0
	cmp.w	12(%a1),%d0
	bcc.s	1f
	move.w	%d0,12(%a1)
1:	or.w	#0x8000,12(%a1)
	move.l	(%sp)+,%d0
	bra.s	queue
_g_QBlit:
	and.w	#0x7fff,12(%a1)
queue:
	move.l	%a0,-(%sp)
	move.l	4.w,%a0
	disable
	clr.l	(%a1)
	tst.l	blthd(%a6)
	bne.s	1f
	move.l	%a1,blthd(%a6)
	move.l	%a1,blttl(%a6)
	addq.w	#1,blitlock(%a6)
	bne.s	2f
	bsr	startqueue
	bra.s	2f
1:	move.l	%a2,-(%sp)
	move.l	blttl(%a6),%a2
	move.l	%a1,(%a2)
	move.l	%a1,blttl(%a6)
	move.l	(%sp)+,%a2
2:	enable
	move.l	(%sp)+,%a0
	rts

| the blitter's interrupt: a1 = GfxBase
_g_blitint:
	movem.l	%d2/%a2/%a6,-(%sp)
	move.l	%a1,%a6
	move.w	#0x40,custom+0x9c
	btst	#1,flags+1(%a6)
	beq	9f
1:	btst	#6,custom+2
	btst	#6,custom+2
	bne	9f				| comes again when it is ready
	move.l	blitterf(%a6),%d0
	beq.s	3f
	clr.l	blitterf(%a6)			| this one is done
	move.l	%d0,%a1
	move.l	(%a1),blthd(%a6)
	btst	#6,8(%a1)
	beq.s	2f
	move.l	14(%a1),%a0
	move.l	%a0,%d1
	beq.s	2f
	move.l	%a0,%a2
	lea	custom,%a0
	jsr	(%a2)
2:	move.w	#0x4000,custom+0x9a		| an interrupt of a higher level may use the queue too
	tst.l	blthd(%a6)
	beq	7f
	move.l	waitq(%a6),%a0			| after each one a task that waits
	tst.l	(%a0)
	beq.s	25f
	bsr	letgo
	bsr	handover
	move.w	#0xc000,custom+0x9a
	bra	9f
25:	move.w	#0xc000,custom+0x9a
3:	move.l	blthd(%a6),%d0
	beq	9f
	move.l	%d0,%a2
	move.w	12(%a2),%d2
	bpl.s	5f
	and.w	#0x7fff,%d2			| not before the beam gets to this line
	bsr	beam
	bge.s	5f
	bsr	alarm
	bsr	beam				| got there meanwhile? The alarm may have been too late
	blt	9f
5:	and.w	#0xff7f,flags(%a6)
	move.l	%a2,%a1
	lea	custom,%a0
	move.l	4(%a2),%a2
	move.l	%a1,-(%sp)
	jsr	(%a2)
	move.l	(%sp)+,%a1
	tst.l	%d0				| not 0: call me again
	bne.s	6f
	move.l	%a1,blitterf(%a6)
6:	bra	1b
7:	bsr	letgo				| all done
	subq.w	#1,blitlock(%a6)
	blt.s	8f
	bsr	handover
8:	move.w	#0xc000,custom+0x9a
9:	movem.l	(%sp)+,%d2/%a2/%a6
	moveq	#0,%d0
	rts
letgo:
	and.w	#0xfffd,flags(%a6)
	move.w	#0x0040,custom+0x9a
	rts
beam:						| d0 = the beam's line - d2, and the flags for it
	move.l	custom+4,%d0
	lsr.l	#8,%d0
	and.w	#0x1ff,%d0
	sub.w	%d2,%d0
	rts
alarm:						| at line d2. CIA B counts lines, from 0 at the top
	or.w	#0x80,flags(%a6)
	move.w	%d2,%d0
	move.w	%d2,%d1
	lea	0xbfd000,%a0
	or.b	#0x80,0xf00(%a0)
	clr.b	0xa00(%a0)
	lsr.w	#8,%d1
	move.b	%d1,0x900(%a0)
	move.b	%d0,0x800(%a0)
	and.b	#0x7f,0xf00(%a0)
	movem.l	%a1/%a6,-(%sp)
	move.l	0x2a(%a6),%d1			| ciab.resource
	beq.s	1f
	move.l	%d1,%a6
	move.w	#0x84,%d0
	jsr	-18(%a6)			| AbleICR
1:	movem.l	(%sp)+,%a1/%a6
	rts

| that alarm: a1 = GfxBase
_g_beamint:
	tst.b	flags+1(%a1)
	bpl.s	1f
	move.w	#0x8040,custom+0x9c
1:	moveq	#0,%d0
	rts
