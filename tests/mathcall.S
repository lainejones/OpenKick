| SPDX-License-Identifier: MPL-2.0
| docall(struct Call *): a library call with d0 to d3 and all it leaves behind: d0, d1, the condition codes, and whether d2 to d7 and a2 to a6 are as they were
	.text
	.globl	_docall
_docall:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a0
	move.l	a0,-(sp)
	move.l	(a0)+,a1
	move.l	(a0)+,a6
	movem.l	(a0),d0-d3
	move.l	#0x44444444,d4
	move.l	#0x55555555,d5
	move.l	#0x66666666,d6
	move.l	#0x77777777,d7
	move.l	#0x2a2a2a2a,a2
	move.l	#0x3a3a3a3a,a3
	move.l	#0x4a4a4a4a,a4
	move.l	#0x5a5a5a5a,a5
	jsr	(a1)
	move.l	(sp)+,a0			| none of these changes the condition codes
	movem.l	d0-d7/a2-a6,24(a0)
	smi	76(a0)
	seq	77(a0)
	svs	78(a0)
	scs	79(a0)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
| loopcall(f, base, d0, d1, times): the call again and again, for its time
	.globl	_loopcall, _nothing
_loopcall:
	movem.l	d2-d5/a2/a6,-(sp)
	movem.l	28(sp),a2/a6
	movem.l	36(sp),d2-d4
	bra.s	2f
1:	move.l	d2,d0
	move.l	d3,d1
	jsr	(a2)
2:	subq.l	#1,d4
	bpl.s	1b
	movem.l	(sp)+,d2-d5/a2/a6
_nothing:
	rts
| loopcall2(f, base, in, times): the same with d0 to d3 from in
	.globl	_loopcall2
_loopcall2:
	movem.l	d2-d7/a2-a4/a6,-(sp)
	movem.l	44(sp),a2/a6
	movem.l	52(sp),a3
	move.l	56(sp),d7
	bra.s	2f
1:	movem.l	(a3),d0-d3
	jsr	(a2)
2:	subq.l	#1,d7
	bpl.s	1b
	movem.l	(sp)+,d2-d7/a2-a4/a6
	rts
| docall2(struct Call *, second), loopcall3(f, base, in, times, second): the same with a0 = second, where IEEEDPSincos puts the cosine
	.globl	_docall2, _loopcall3
_docall2:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a0
	move.l	a0,-(sp)
	move.l	(a0)+,a1
	move.l	(a0)+,a6
	movem.l	(a0),d0-d3
	move.l	56(sp),a0
	move.l	#0x44444444,d4
	move.l	#0x55555555,d5
	move.l	#0x66666666,d6
	move.l	#0x77777777,d7
	move.l	#0x2a2a2a2a,a2
	move.l	#0x3a3a3a3a,a3
	move.l	#0x4a4a4a4a,a4
	move.l	#0x5a5a5a5a,a5
	jsr	(a1)
	move.l	(sp)+,a0
	movem.l	d0-d7/a2-a6,24(a0)
	smi	76(a0)
	seq	77(a0)
	svs	78(a0)
	scs	79(a0)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
_loopcall3:
	movem.l	d2-d7/a2-a4/a6,-(sp)
	movem.l	44(sp),a2/a6
	movem.l	52(sp),a3
	move.l	56(sp),d7
	move.l	60(sp),a4
	bra.s	2f
1:	movem.l	(a3),d0-d3
	move.l	a4,a0
	jsr	(a2)
2:	subq.l	#1,d7
	bpl.s	1b
	movem.l	(sp)+,d2-d7/a2-a4/a6
	rts
