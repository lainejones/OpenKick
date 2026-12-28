| SPDX-License-Identifier: MPL-2.0
| void call(APTR base, LONG lvo, ULONG *r)
| r[0..7] = d0-d7, r[8..13] = a0-a5; a6 = base. All registers come back in r,
| r[14] = a6, r[15] = how far the stack pointer moved.
	.text
	.globl	_call
_call:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a6
	move.l	52(sp),d0
	move.l	56(sp),a5
	move.l	a5,-(sp)
	move.l	sp,60(a5)
	pea	back(pc)
	lea	0(a6,d0.l),a0
	move.l	a0,-(sp)
	movem.l	(a5),d0-d7/a0-a4
	move.l	52(a5),a5
	rts
back:	move.l	a6,-(sp)
	move.l	4(sp),a6
	movem.l	d0-d7/a0-a5,(a6)
	move.l	(sp)+,56(a6)
	move.l	sp,d0
	sub.l	d0,60(a6)
	addq.l	#4,sp
	movem.l	(sp)+,d2-d7/a2-a6
	rts

| ULONG hookfn: gives back what it was called with
	.globl	_hookfn
_hookfn:
	move.l	8(a0),d0
	sub.l	#_hookfn,d0
	add.l	a2,d0
	sub.l	a1,d0
	rts
