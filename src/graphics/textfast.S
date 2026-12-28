/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: the inner loops of Text (text.c). For every 68000: no longs at odd addresses, no instructions that a 68060 has not */
	.text
	.even
	.globl	_t_letter, _t_run, _t_clear, _t_slide, _t_block, _t_edge, _t_edgew

/* a letter that is one byte wide. a0 font, a1 strip, d0 d1 bytes to the next row of each, d2 rows */
_t_letter:
	cmp.w	#8,%d2
	bne.s	2f
	.rept	7
	move.b	(%a0),(%a1)
	add.l	%d0,%a0
	add.l	%d1,%a1
	.endr
	move.b	(%a0),(%a1)
	rts
2:	move.l	%d2,-(%sp)			/* C counts on d2 */
	bra.s	3f
1:	move.b	(%a0),(%a1)
	add.l	%d0,%a0
	add.l	%d1,%a1
3:	dbf	%d2,1b
	move.l	(%sp)+,%d2
	rts

/* d0 letters, each one byte wide, side by side. a0 the text, a1 strip, a2 font, a3 tf_CharLoc, d1 LoChar, d2 HiChar - LoChar, d3 d4 bytes to the next row of font and strip, d5 rows.
   0: there was one that is not a byte */
_t_run:
	movem.l	%d5-%d7/%a4-%a5,-(%sp)
	subq.w	#1,%d5
	bra.s	8f
1:	moveq	#0,%d6
	move.b	(%a0)+,%d6
	sub.w	%d1,%d6
	cmp.w	%d2,%d6
	bls.s	2f
	move.w	%d2,%d6				/* the letter for unknown ones comes after the last */
	addq.w	#1,%d6
2:	add.w	%d6,%d6
	add.w	%d6,%d6
	move.l	(%a3,%d6.w),%d6			/* where, how wide */
	cmp.w	#8,%d6
	bne.s	9f
	clr.w	%d6
	swap	%d6
	moveq	#7,%d7
	and.w	%d6,%d7
	bne.s	9f
	lsr.w	#3,%d6
	lea	(%a2,%d6.l),%a4
	move.l	%a1,%a5
	addq.l	#1,%a1
	move.w	%d5,%d7
	subq.w	#7,%d7
	bne.s	4f
	.rept	7
	move.b	(%a4),(%a5)
	add.l	%d3,%a4
	add.l	%d4,%a5
	.endr
	move.b	(%a4),(%a5)
8:	dbf	%d0,1b
	moveq	#1,%d0
	bra.s	7f
4:	move.w	%d5,%d7
5:	move.b	(%a4),(%a5)
	add.l	%d3,%a4
	add.l	%d4,%a5
	dbf	%d7,5b
	bra.s	8b
9:	moveq	#0,%d0
7:	movem.l	(%sp)+,%d5-%d7/%a4-%a5
	rts

/* d0 longs */
_t_clear:
	moveq	#0,%d1
	lsr.w	#1,%d0
	bcc.s	2f
	move.l	%d1,(%a0)+
	bra.s	2f
1:	move.l	%d1,(%a0)+
	move.l	%d1,(%a0)+
2:	dbf	%d0,1b
	rts

/* all rows to the right. a0 the strip, d0 longs in it, d1 longs in a row, d2 1..31 pixels */
_t_slide:
	movem.l	%d3-%d7,-(%sp)
	moveq	#-1,%d3
	lsr.l	%d2,%d3				/* what stays in its long */
	subq.w	#1,%d1
1:	moveq	#0,%d4				/* turned long before this one */
	move.w	%d1,%d5
2:	move.l	(%a0),%d6
	ror.l	%d2,%d6
	move.l	%d6,%d7
	eor.l	%d4,%d6
	and.l	%d3,%d6
	eor.l	%d4,%d6
	move.l	%d6,(%a0)+
	move.l	%d7,%d4
	dbf	%d5,2b
	sub.w	%d1,%d0
	subq.w	#1,%d0
	bgt.s	1b
	movem.l	(%sp)+,%d3-%d7
	rts

/* whole longs. a0 strip, a1 plane, d0 d1 bytes from the end of a row to the next, d2 longs, d3 rows, d4 how: as in text.c */
	.macro	NEXT	loop, row
	dbf	%d5,\loop
	add.l	%d0,%a0
	add.l	%d1,%a1
	dbf	%d3,\row
	bra	9f
	.endm
_t_block:
	movem.l	%d2-%d6,-(%sp)
	subq.w	#1,%d2
	subq.w	#1,%d3
	and.w	#15,%d4
	add.w	%d4,%d4
	move.w	b_table(%pc,%d4.w),%d4
	jmp	b_table(%pc,%d4.w)
b_table:	.word	b_or-b_table, b_clear-b_table, b_xor-b_table, b_copy-b_table, b_orn-b_table, b_clearn-b_table, b_xorn-b_table, b_copyn-b_table
	.word	9f-b_table, 9f-b_table, 9f-b_table, b_zero-b_table, b_ones-b_table, b_zero-b_table, b_flip-b_table, b_ones-b_table
b_or:	move.w	%d2,%d5
1:	move.l	(%a0)+,%d6
	or.l	%d6,(%a1)+
	NEXT	1b, b_or
b_clear:	move.w	%d2,%d5
1:	move.l	(%a0)+,%d6
	not.l	%d6
	and.l	%d6,(%a1)+
	NEXT	1b, b_clear
b_xor:	move.w	%d2,%d5
1:	move.l	(%a0)+,%d6
	eor.l	%d6,(%a1)+
	NEXT	1b, b_xor
b_copy:	move.w	%d2,%d5
1:	move.l	(%a0)+,(%a1)+
	NEXT	1b, b_copy
b_orn:	move.w	%d2,%d5
1:	move.l	(%a0)+,%d6
	not.l	%d6
	or.l	%d6,(%a1)+
	NEXT	1b, b_orn
b_clearn:	move.w	%d2,%d5
1:	move.l	(%a0)+,%d6
	and.l	%d6,(%a1)+
	NEXT	1b, b_clearn
b_xorn:	move.w	%d2,%d5
1:	move.l	(%a0)+,%d6
	not.l	%d6
	eor.l	%d6,(%a1)+
	NEXT	1b, b_xorn
b_copyn:	move.w	%d2,%d5
1:	move.l	(%a0)+,%d6
	not.l	%d6
	move.l	%d6,(%a1)+
	NEXT	1b, b_copyn
b_zero:	moveq	#0,%d6
	bra.s	2f
b_ones:	moveq	#-1,%d6
2:	move.w	%d2,%d5
1:	move.l	%d6,(%a1)+
	dbf	%d5,1b
	add.l	%d1,%a1
	dbf	%d3,2b
	bra.s	9f
b_flip:	move.w	%d2,%d5
1:	not.l	(%a1)+
	NEXT	1b, b_flip
9:	movem.l	(%sp)+,%d2-%d6
	rts

/* one long (t_edge) or word (t_edgew) in each row, only the pixels of a mask. a0 strip, a1 plane, d0 d1 bytes from row to row, d2 mask, d3 rows, d4 how */
	.macro	EDGE	name, sz
\name:
	movem.l	%d2-%d6,-(%sp)
	moveq	#0,%d5
	btst	#2,%d4
	beq.s	1f
	moveq	#-1,%d5
1:	subq.w	#1,%d3
	btst	#3,%d4
	bne.s	5f
	and.w	#3,%d4
	beq.s	3f
	subq.w	#2,%d4
	bmi.s	4f
	beq.s	2f
1:	move.\sz	(%a0),%d6
	add.l	%d0,%a0
	eor.\sz	%d5,%d6
	move.\sz	(%a1),%d4
	eor.\sz	%d4,%d6
	and.\sz	%d2,%d6
	eor.\sz	%d4,%d6
	move.\sz	%d6,(%a1)
	add.l	%d1,%a1
	dbf	%d3,1b
	bra.s	9f
2:	move.\sz	(%a0),%d6
	add.l	%d0,%a0
	eor.\sz	%d5,%d6
	and.\sz	%d2,%d6
	eor.\sz	%d6,(%a1)
	add.l	%d1,%a1
	dbf	%d3,2b
	bra.s	9f
3:	move.\sz	(%a0),%d6
	add.l	%d0,%a0
	eor.\sz	%d5,%d6
	and.\sz	%d2,%d6
	or.\sz	%d6,(%a1)
	add.l	%d1,%a1
	dbf	%d3,3b
	bra.s	9f
4:	move.\sz	(%a0),%d6
	add.l	%d0,%a0
	eor.\sz	%d5,%d6
	and.\sz	%d2,%d6
	not.\sz	%d6
	and.\sz	%d6,(%a1)
	add.l	%d1,%a1
	dbf	%d3,4b
	bra.s	9f
5:	and.w	#3,%d4
	subq.w	#2,%d4
	beq.s	6f
	and.\sz	%d2,%d5
	not.\sz	%d2
1:	move.\sz	(%a1),%d6
	and.\sz	%d2,%d6
	or.\sz	%d5,%d6
	move.\sz	%d6,(%a1)
	add.l	%d1,%a1
	dbf	%d3,1b
	bra.s	9f
6:	and.\sz	%d5,%d2
1:	eor.\sz	%d2,(%a1)
	add.l	%d1,%a1
	dbf	%d3,1b
9:	movem.l	(%sp)+,%d2-%d6
	rts
	.endm
	EDGE	_t_edge, l
	EDGE	_t_edgew, w
