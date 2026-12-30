| SPDX-License-Identifier: MPL-2.0
| entrysp: what a program finds on its stack at its first instruction. Prints, in bytes: the task's stack size, first word to upper end, 4(sp), pr_ReturnAddr and 8(sp) against the upper end, lower end against sp - size + 8 (the sum that Aztec C makes)
	.text
	.globl	_start
_start:	move.l	sp,a2
	move.l	4.w,a6
	move.l	276(a6),a3
	lea	vals(pc),a4
	move.l	62(a3),d2
	move.l	d2,d0
	sub.l	58(a3),d0
	move.l	d0,(a4)+		| upper - lower
	move.l	d2,d0
	sub.l	a2,d0
	move.l	d0,(a4)+		| upper - sp
	move.l	4(a2),(a4)+		| the size it is told
	move.l	d2,d0
	sub.l	176(a3),d0
	move.l	d0,(a4)+		| upper - pr_ReturnAddr
	move.l	d2,d0
	sub.l	8(a2),d0
	move.l	d0,(a4)+		| upper - 8(sp)
	move.l	a2,d0
	sub.l	4(a2),d0
	addq.l	#8,d0
	sub.l	58(a3),d0
	move.l	d0,(a4)+		| Aztec's lower end - lower
	lea	dosn(pc),a1
	moveq	#37,d0
	jsr	-552(a6)
	move.l	d0,a6
	lea	fmt(pc),a0
	move.l	a0,d1
	lea	vals(pc),a0
	move.l	a0,d2
	jsr	-954(a6)
	moveq	#0,d0
	rts
	.even
vals:	.long	0,0,0,0,0,0
dosn:	.asciz	"dos.library"
fmt:	.asciz	"size %ld sp -%ld told %ld return -%ld 8(sp) -%ld aztec %ld\n"
