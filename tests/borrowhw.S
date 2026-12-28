| SPDX-License-Identifier: MPL-2.0
| t_off: a0 = struct { struct Load *off, *on; ULONG at, sum; }: checksum of the 1 KB at `at' with the MMU off. Through ok_super
	.text
	.globl	_t_off
_t_off:	movem.l	d2/a2-a3,-(sp)
	move.l	a0,a2
	move.l	(a2),a0
	jsr	_ok_load30
	move.l	8(a2),a0
	moveq	#0,d2
	move.w	#255,d1
1:	rol.l	#1,d2
	move.l	(a0)+,d0
	eor.l	d0,d2
	dbf	d1,1b
	move.l	d2,12(a2)
	move.l	4(a2),a0
	jsr	_ok_load30
	movem.l	(sp)+,d2/a2-a3
	rts
| t_on: the same as it is now, as the supervisor sees it
	.globl	_t_on
_t_on:	movem.l	d2/a2,-(sp)
	move.l	a0,a2
	move.l	8(a2),a0
	moveq	#0,d2
	move.w	#255,d1
1:	rol.l	#1,d2
	move.l	(a0)+,d0
	eor.l	d0,d2
	dbf	d1,1b
	move.l	d2,12(a2)
	movem.l	(sp)+,d2/a2
	rts
