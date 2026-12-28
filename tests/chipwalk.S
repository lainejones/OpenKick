| SPDX-License-Identifier: MPL-2.0
| chipwalk.S - a0 = struct { void *new, *old; ULONG *addr, longs, sum, ran; void (*load)(); ULONG cacr; }: under the new tables add up memory at addr
| and run the routine at addr (it gives d0 = 42), then back to the old ones. 68030
	.text
	.globl	_walk
_walk:
	movem.l	d2-d3/a2-a3,-(sp)
	move.l	a0,a2
	.word	0x4E7A, 0x3002			| movec cacr,d3
	move.l	24(a2),a3
	move.l	(a2),a0
	jsr	(a3)
	move.l	28(a2),d0
	or.w	#0x0808,d0
	.word	0x4E7B, 0x0002
	move.l	8(a2),a0
	move.l	12(a2),d1
	moveq	#0,d2
1:	add.l	(a0)+,d2
	subq.l	#1,d1
	bne.s	1b
	move.l	d2,16(a2)
	move.l	8(a2),a0
	jsr	(a0)
	move.l	d0,20(a2)
	move.l	4(a2),a0
	jsr	(a3)
	or.w	#0x0808,d3
	.word	0x4E7B, 0x3002
	movem.l	(sp)+,d2-d3/a2-a3
	rts

| busread: a0 = the struct of walk; the test below, copied to addr, run there under the new tables with DMA off and the caches as in cacr
	.globl	_busread, _busprog, _busprog_end
_busread:
	movem.l	d2-d4/a2-a3,-(sp)
	move.l	a0,a2
	.word	0x4E7A, 0x3002			| movec cacr,d3
	move.w	0xDFF002,d4
	move.w	#0x03FF,0xDFF096
	move.l	24(a2),a3
	move.l	(a2),a0
	jsr	(a3)
	move.l	28(a2),d0
	or.w	#0x0808,d0
	.word	0x4E7B, 0x0002
	move.l	8(a2),a0
	jsr	(a0)
	move.l	d0,20(a2)
	move.l	d1,16(a2)
	move.l	4(a2),a0
	jsr	(a3)
	or.w	#0x8000,d4
	move.w	d4,0xDFF096
	or.w	#0x0808,d3
	.word	0x4E7B, 0x3002
	movem.l	(sp)+,d2-d4/a2-a3
	rts
| d0 = how often 1000 looks at $F00000 found $1111, d1 = what was read last. The compare lies at a multiple of 4, as in exec 40.10
	.balign	4
_busprog:
	moveq	#0,d0
	moveq	#0,d1
	lea	0xF00000,a1
	move.w	#999,d2
	nop
	nop
	nop
1:	cmp.w	#0x1111,(a1)
	bne.s	2f
	addq.l	#1,d0
2:	move.w	(a1),d1
	dbf	d2,1b
	rts
_busprog_end:
