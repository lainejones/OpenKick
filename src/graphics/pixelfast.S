/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: single pixels, and the inner loops of the pixel arrays (pixel.c): one byte for each pixel to one bit in each plane and back. For every 68000: no longs at odd addresses, no instructions that a 68060 has not */
	.text
	.even
	.globl	_p_in, _p_out, _p_map, _g_ReadPixel, _g_WritePixel

/* eight pixels are a square of 8 x 8 bits, turned over in three steps: halves, quarters, eighths. \t for work */
	.macro	HALVES	x, y, t				/* d4 0x0f0f0f0f */
	move.l	\y,\t
	lsr.l	#4,\t
	eor.l	\x,\t
	and.l	%d4,\t
	eor.l	\t,\x
	lsl.l	#4,\t
	eor.l	\t,\y
	.endm
	.macro	REST	x, t				/* d5 0x00aa00aa, d6 0x0000cccc, d7 14 */
	move.l	\x,\t
	lsr.l	#7,\t
	eor.l	\x,\t
	and.l	%d5,\t
	eor.l	\t,\x
	lsl.l	#7,\t
	eor.l	\t,\x
	move.l	\x,\t
	lsr.l	%d7,\t
	eor.l	\x,\t
	and.l	%d6,\t
	eor.l	\t,\x
	lsl.l	%d7,\t
	eor.l	\t,\x
	.endm
	.macro	FOUR	x, a				/* a long to four planes, the last one first */
	move.b	\x,(\a)
	lsr.w	#8,\x
	move.b	\x,(\a,%a3.l)
	swap	\x
	move.b	\x,(\a,%a4.l)
	lsr.w	#8,\x
	move.b	\x,(\a,%a5.l)
	.endm
	.macro	ODD	x
	move.b	(%a0)+,\x
	swap	\x
	move.w	(%a0)+,\x
	lsl.l	#8,\x
	move.b	(%a0)+,\x
	.endm
	.macro	START
	movem.l	%d2-%d7/%a2-%a5,-(%sp)
	move.l	%d1,%a3
	move.l	%d1,%a4
	add.l	%d1,%a4
	lea	(%a4,%d1.l),%a5
	lea	(%a1,%a4.l),%a2
	add.l	%a4,%a2
	move.l	#0x0f0f0f0f,%d4
	move.l	#0x00aa00aa,%d5
	move.l	#0x0000cccc,%d6
	moveq	#14,%d7
	subq.w	#1,%d0
	.endm

/* pixels to planes. a0 pixels, a1 first plane, d0 times eight pixels, d1 bytes from plane to plane, d2 planes: writes 4 of them, or 8 */
	.macro	IN	ODDLY
	cmp.w	#4,%d2
	bls.w	2f
1:	.if	\ODDLY
	ODD	%d1
	ODD	%d2
	.else
	move.l	(%a0)+,%d1
	move.l	(%a0)+,%d2
	.endif
	HALVES	%d1,%d2,%d3
	REST	%d1,%d3
	REST	%d2,%d3
	FOUR	%d2,%a1
	addq.l	#1,%a1
	FOUR	%d1,%a2
	addq.l	#1,%a2
	dbf	%d0,1b
	bra.w	9f
2:	.if	\ODDLY
	ODD	%d1
	ODD	%d2
	.else
	move.l	(%a0)+,%d1
	move.l	(%a0)+,%d2
	.endif
	and.l	%d4,%d1
	and.l	%d4,%d2
	lsl.l	#4,%d1
	or.l	%d1,%d2
	REST	%d2,%d3
	FOUR	%d2,%a1
	addq.l	#1,%a1
	dbf	%d0,2b
	bra.w	9f
	.endm
_p_in:	START
	move.l	%a0,%d3
	btst	#0,%d3
	bne.w	5f
	IN	0
5:	IN	1
9:	movem.l	(%sp)+,%d2-%d7/%a2-%a5
	rts

/* planes to pixels. a0 first plane, a1 pixels, d0 times eight, d1 bytes from plane to plane, d2 planes: reads 4 of them, or 8 */
	.macro	LOAD	a, x
	move.b	(\a,%a5.l),\x
	lsl.w	#8,\x
	move.b	(\a,%a4.l),\x
	swap	\x
	move.b	(\a,%a3.l),\x
	lsl.w	#8,\x
	move.b	(\a),\x
	addq.l	#1,\a
	.endm
	.macro	PUT	x
	.if	OD
	rol.l	#8,\x
	move.b	\x,(%a1)+
	swap	\x
	move.w	\x,(%a1)+
	swap	\x
	lsr.w	#8,\x
	move.b	\x,(%a1)+
	.else
	move.l	\x,(%a1)+
	.endif
	.endm
	.macro	OUT	ODDLY
	.set	OD, \ODDLY
	cmp.w	#4,%d2
	bls.w	2f
1:	LOAD	%a0,%d2
	LOAD	%a2,%d1
	REST	%d1,%d3
	REST	%d2,%d3
	HALVES	%d1,%d2,%d3
	PUT	%d1
	PUT	%d2
	dbf	%d0,1b
	bra.w	9b
2:	LOAD	%a0,%d2
	REST	%d2,%d3
	move.l	%d2,%d1
	lsr.l	#4,%d1
	and.l	%d4,%d1
	and.l	%d4,%d2
	PUT	%d1
	PUT	%d2
	dbf	%d0,2b
	bra.w	9b
	.endm
_p_out:	START
	lea	(%a0,%a4.l),%a2
	add.l	%a4,%a2
	move.l	%a1,%d3
	btst	#0,%d3
	bne.w	5f
	OUT	0
5:	OUT	1

/* d0 pixels, a2 how far to go on in a0 after each */
_p_map:	move.l	%a2,-(%sp)
	bra.s	2f
1:	move.b	(%a0),(%a1)+
	add.w	(%a2)+,%a0
2:	dbf	%d0,1b
	move.l	(%sp)+,%a2
	rts

/* the bitmap that has a pixel of a RastPort, and where in it. a3 RastPort, a2 its layer (locked) or 0, d2 d3 x y. Then a0 the bitmap or 0, d0 which byte, d1 the bit. Uses d2-d4, a1 */
find:	move.l	%a2,%d0
	beq.s	5f
	move.w	%d2,%d0
	add.w	16(%a2),%d0			/* bounds, Scroll_X: where on the screen */
	sub.w	44(%a2),%d0
	move.w	%d3,%d1
	add.w	18(%a2),%d1
	sub.w	46(%a2),%d1
	lea	8(%a2),%a1
1:	move.l	(%a1),%d4			/* its ClipRects */
	beq.s	7f
	move.l	%d4,%a1
	cmp.w	16(%a1),%d0
	blt.s	1b
	cmp.w	20(%a1),%d0
	bgt.s	1b
	cmp.w	18(%a1),%d1
	blt.s	1b
	cmp.w	22(%a1),%d1
	bgt.s	1b
	move.w	%d0,%d2
	move.w	%d1,%d3
	move.l	12(%a1),%d4
	beq.s	2f
	move.l	%d4,%a0				/* kept in a bitmap of its own */
	moveq	#-16,%d4
	and.w	16(%a1),%d4
	sub.w	%d4,%d2
	sub.w	18(%a1),%d3
	bra.s	3f
2:	tst.l	8(%a1)
	bne.s	8f				/* hidden, not kept */
	move.l	4(%a3),%a0
3:	move.w	(%a0),%d0			/* d2 d3: x y in a0 */
	muls	%d3,%d0
	moveq	#7,%d3
	and.w	%d2,%d3
	moveq	#-128,%d1
	lsr.b	%d3,%d1
	ext.l	%d2
	asr.l	#3,%d2
	add.l	%d2,%d0
	rts
5:	move.l	4(%a3),%a0			/* no layer */
	tst.w	%d2
	bmi.s	8f
	tst.w	%d3
	bmi.s	8f
	bsr.s	inside
	bcs.s	3b
8:	sub.l	%a0,%a0
	rts
7:	move.l	32(%a2),%d4			/* the SuperBitMap, outside the window */
	beq.s	8b
	move.l	%d4,%a0
	lea	36(%a2),%a1
1:	move.l	(%a1),%d4
	beq.s	8b
	move.l	%d4,%a1
	cmp.w	16(%a1),%d2
	blt.s	1b
	cmp.w	20(%a1),%d2
	bgt.s	1b
	cmp.w	18(%a1),%d3
	blt.s	1b
	cmp.w	22(%a1),%d3
	bgt.s	1b
	bsr.s	inside
	bcs.s	3b
	bra.s	8b
/* carry set: d2 d3 lies in the bitmap a0. Rows 0: some programs do not fill that in */
inside:	move.w	2(%a0),%d4
	beq.s	1f
	cmp.w	%d4,%d3
	bcc.s	3f
1:	moveq	#0,%d4
	move.w	(%a0),%d4
	cmp.w	#0x805c,6(%a0)			/* interleaved: a row has all planes */
	bne.s	2f
	moveq	#0,%d0
	move.b	5(%a0),%d0
	beq.s	3f
	divu	%d0,%d4
2:	move.w	%d2,%d0
	lsr.w	#3,%d0
	cmp.w	%d4,%d0
3:	rts

	.macro	ENTER	fail
	movem.l	%d2-%d5/%a2-%a3,-(%sp)
	move.l	%a1,%a3
	move.w	%d0,%d2
	move.w	%d1,%d3
	move.l	(%a3),%a2
	move.l	%a2,%d0
	beq.s	1f
	lea	72(%a2),%a0
	move.l	%a6,-(%sp)
	move.l	4.w,%a6
	jsr	-564(%a6)			/* ObtainSemaphore */
	move.l	(%sp)+,%a6
1:	bsr.w	find
	moveq	#-1,%d5				/* the result */
	move.l	%a0,%d2
	beq.\fail	9f
	.endm
	.macro	LEAVE
	move.l	%a2,%d0
	beq.s	1f
	lea	72(%a2),%a0
	move.l	%a6,-(%sp)
	move.l	4.w,%a6
	jsr	-570(%a6)			/* ReleaseSemaphore */
	move.l	(%sp)+,%a6
1:	move.l	%d5,%d0
	movem.l	(%sp)+,%d2-%d5/%a2-%a3
	rts
	.endm
	.macro	BLIT					/* until the blitter has finished. Read twice: the first look can come too early */
	tst.w	0xdff002
	btst	#6,0xdff002
	beq.s	1f
	jsr	-228(%a6)
1:
	.endm
	.macro	PLANES				/* d3: planes less one, at most 8 */
	moveq	#0,%d3
	move.b	5(%a0),%d3
	cmp.w	#8,%d3
	bls.s	1f
	moveq	#8,%d3
1:
	.endm

/* a1 RastPort, d0 x, d1 y, a6 GfxBase */
_g_ReadPixel:
	ENTER	s
	BLIT
	PLANES
	moveq	#0,%d5
	move.w	%d3,%d2
	add.w	%d2,%d2
	add.w	%d2,%d2
	lea	8(%a0,%d2.w),%a0			/* the last plane first */
	bra.s	3f
2:	add.w	%d5,%d5
	move.l	-(%a0),%a1
	move.b	(%a1,%d0.l),%d2
	and.b	%d1,%d2
	beq.s	3f
	addq.w	#1,%d5
3:	dbf	%d3,2b
9:	LEAVE

_g_WritePixel:
	tst.l	(%a1)				/* no layer: the short way */
	bne.s	1f
	tst.l	0x3a(%a6)			/* as below */
	bne.s	1f
	tst.l	0x42(%a6)
	bne.s	1f
	movem.l	%d2-%d3/%a2,-(%sp)
	move.l	4(%a1),%a0
	cmp.w	#0x805c,6(%a0)
	beq.s	2f
	move.w	2(%a0),%d2
	beq.s	3f
	cmp.w	%d2,%d1
	bcc.s	2f
3:	move.w	%d1,%d2
	bmi.s	2f
	move.w	%d0,%d3
	bmi.s	2f
	asr.w	#3,%d3
	cmp.w	(%a0),%d3
	bcs.s	4f
2:	movem.l	(%sp)+,%d2-%d3/%a2
1:	bra	5f
4:	muls.w	(%a0),%d2
	ext.l	%d3
	add.l	%d3,%d2
	not.b	%d0
	moveq	#0,%d1
	and.w	#7,%d0
	bset	%d0,%d1
	move.l	4.w,%a2
	addq.b	#1,295(%a2)			/* Forbid */
	BLIT
	PLANES
	move.b	24(%a1),%d0
	addq.l	#8,%a0
	lea	40(%a1),%a1
	bra.s	6f
2:	move.l	(%a0)+,%a2
	lsr.b	#1,%d0
	bcc.s	7f
	add.l	%d2,%a2
	btst	#6,(%a1)
	beq.s	4f
	tst.b	(%a1)+
	bmi.s	3f
	eor.b	%d1,(%a2)
	bra.s	6f
3:	or.b	%d1,(%a2)
	bra.s	6f
4:	tst.b	(%a1)+
	bmi.s	6f
	not.b	%d1
	and.b	%d1,(%a2)
	not.b	%d1
	bra.s	6f
7:	addq.l	#1,%a1
6:	dbf	%d3,2b
	move.l	%a6,%a2
	move.l	4.w,%a6
	jsr	-138(%a6)			/* Permit */
	move.l	%a2,%a6
	movem.l	(%sp)+,%d2-%d3/%a2
	moveq	#0,%d0
	rts
5:	ENTER	w
	/* no blit may begin meanwhile that has the pixel's word: with Forbid() no other task starts one, only a queued one can come out of the interrupt. Then the blitter must be ours */
	moveq	#0,%d4
	tst.l	0x3a(%a6)			/* blthd, bsblthd */
	bne.s	2f
	tst.l	0x42(%a6)
	beq.s	3f
2:	moveq	#1,%d4
	jsr	-456(%a6)			/* OwnBlitter */
	bra.s	4f
3:	move.l	4.w,%a1
	addq.b	#1,295(%a1)
4:	BLIT
	PLANES
	move.b	24(%a3),%d2			/* Mask */
	lea	8(%a0),%a0
	lea	40(%a3),%a1			/* minterms: bit 7 what 1 becomes, bit 6 what 0 becomes */
	move.l	%a2,-(%sp)
	bra.s	6f
2:	move.l	(%a0)+,%a2
	move.b	(%a1)+,%d5
	lsr.b	#1,%d2
	bcc.s	6f
	add.b	%d5,%d5
	bcs.s	4f
	bmi.s	3f
	not.b	%d1
	and.b	%d1,(%a2,%d0.l)
	not.b	%d1
	bra.s	6f
3:	eor.b	%d1,(%a2,%d0.l)
	bra.s	6f
4:	bpl.s	6f
	or.b	%d1,(%a2,%d0.l)
6:	dbf	%d3,2b
	move.l	(%sp)+,%a2
	moveq	#0,%d5
	tst.w	%d4
	beq.s	7f
	jsr	-462(%a6)			/* DisownBlitter */
	bra.s	9f
7:	move.l	%a6,-(%sp)
	move.l	4.w,%a6
	jsr	-138(%a6)			/* Permit */
	move.l	(%sp)+,%a6
9:	LEAVE
