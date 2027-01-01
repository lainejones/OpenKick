/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: the ordinary blits for a plain 68000, where the preparation of a small blit takes much longer than the blit. The rules are those of run() in blit.c, which does what is unusual
   (tied directions, narrow targets, too large for one blit, planes without memory) and all of it if this file were not there. For every 68000 */
	.text
	.even
/* PATCHED() in graphics.h */
	.macro	patched lvo, to
	move.w	2-\lvo(%a6),%d7
	sub.w	#0xf8,%d7
	subq.w	#7,%d7
	bhi	\to
	.endm
	.globl	_g_BltBitMap, _g_BltTemplate, _g_RectFill, _g_BltPattern, _g_BltClear, _g_Text, _g_Draw, _solid, _steps, _side, _dots

	Own = -0x1c8
	Disown = -0x1ce
	WaitB = -0xe4
	custom = 0xdff000
	nreserved = 356
	con0 = 0x40				/* from custom */
	con1 = 0x42
	masks = 0x44
	cpt = 0x48
	bpt = 0x4c
	dpt = 0x54
	size = 0x58
	cmod = 0x60
	bmod = 0x62
	dmod = 0x66
	adat = 0x74
	SRCC = 0x200
	bpr = 0					/* BitMap */
	depth = 5
	pad = 6
	planes = 8
	layer = 0				/* RastPort */
	bitmap = 4
	areaptrn = 8
	mask = 24
	rpflags = 32
	minterms = 40
	w_all = 8				/* Walk and Part of walk.h, one after the other */
	p_ = 22
	p_bm = 8
	p_x = 14				/* the low words of longs */
	p_y = 18
	terms = 44				/* where the minterms are; room for changed ones */
	own = 48
	BOTH = 56
	cp_x = 36
	cp_y = 38
	font = 52
	algostyle = 56
	spacing = 64
	drawmode = 28
	linpatcnt = 30
	lineptrn = 34
	cliprect = 8				/* Layer */
	lbounds = 16
	superbitmap = 32
	scroll_x = 44
	lock = 72
	obscured = 8				/* ClipRect */
	cbounds = 16
	Obtain = -564				/* exec */
	Release = -570
	ysize = 20				/* TextFont */
	fstyle = 22
	xsize = 24
	baseline = 26
	lochar = 32
	hichar = 33
	chardata = 34
	modulo = 38
	charloc = 40
	charspace = 44
	charkern = 48
	ROWS = 82				/* text.c has the same: bytes from row to row of the letters */
	HIGH = 12

	.macro	WAITBLIT			/* read twice: the first look can come too early */
	btst	#6,2(%a5)
	btst	#6,2(%a5)
	beq.s	.Lw\@
	bsr	busy
.Lw\@:
	.endm
	/* minterm for "A is 1 everywhere": C only if it matters. t: bits 7 to 4 */
	.macro	TERM	t, x
	move.w	\t,\x
	lsr.w	#4,\x
	or.w	\x,\t
	move.w	\t,\x
	lsr.w	#1,\x
	eor.w	\t,\x
	and.w	#0x55,\x
	beq.s	.Lt\@
	or.w	#SRCC,\t
.Lt\@:
	.endm

/* small blits are done at once, and WaitBlit() looks only now and then: so a few quick looks first. The bit can go too soon (ECS), therefore once more at the end */
busy:	.rept	8
	btst	#6,2(%a5)
	beq.s	1f
	.endr
2:	jmp	WaitB(%a6)			/* leaves all registers alone */
1:	btst	#6,2(%a5)
	bne.s	2b
	rts

/* a source and a target, no matter which planes. In: d0 column in the source, d1.l bytes to its first row, d2 column in the target, d3.l bytes to its first row, d4 pixels, d5 rows (1..1023), a2 a3 bytes
   from row to row of target and source; the blitter is ours. Out: what all planes share is in the registers; d1 d3 where the blits begin, d5 BLTSIZE, d6 BLTCON0 without a minterm, a5 custom, not Z.
   a4: 0 any direction, 1 from the first row on, -1 from the last. Z: not possible here, nothing is set. Changes d0-d7, a2-a3 */
setup:	move.w	%d0,%d6
	asr.w	#3,%d6
	and.w	#-2,%d6
	ext.l	%d6
	add.l	%d6,%d1
	move.w	%d2,%d6
	asr.w	#3,%d6
	and.w	#-2,%d6
	ext.l	%d6
	add.l	%d6,%d3
	moveq	#15,%d7
	and.w	%d7,%d0
	and.w	%d7,%d2
	subq.w	#1,%d4
	move.w	%a4,%d6
	bne	tied
	cmp.w	%d0,%d2
	bcs	5f
forth:	add.w	%d2,%d4				/* to the right, or as it is: forwards */
	neg.w	%d0
	add.w	%d2,%d0
	ror.w	#4,%d0
	and.w	%d4,%d7
	lsr.w	#4,%d4
	addq.w	#1,%d4
	add.w	%d2,%d2
	move.w	left(%pc,%d2.w),%d2
	swap	%d2
	add.w	%d7,%d7
	move.w	right(%pc,%d7.w),%d2
	move.w	#0x500,%d6
4:	cmp.w	#63,%d4
	bhi	9f
	lsl.w	#6,%d5
	or.w	%d4,%d5
	add.w	%d4,%d4
	sub.w	%d4,%a2
	sub.w	%d4,%a3
	move.l	%d2,%d7
	addq.l	#1,%d7
	beq.s	1f
	or.w	#SRCC,%d6
1:	lea	custom,%a5
	WAITBLIT
	move.l	%d2,masks(%a5)
	move.w	%d0,con1(%a5)
	move.w	%a3,bmod(%a5)
	move.w	%a2,cmod(%a5)
	move.w	%a2,dmod(%a5)
	moveq	#-1,%d7
	move.w	%d7,adat(%a5)
	rts
left:	.word	0xffff, 0x7fff, 0x3fff, 0x1fff, 0x0fff, 0x07ff, 0x03ff, 0x01ff, 0x00ff, 0x007f, 0x003f, 0x001f, 0x000f, 0x0007, 0x0003, 0x0001
right:	.word	0x8000, 0xc000, 0xe000, 0xf000, 0xf800, 0xfc00, 0xfe00, 0xff00, 0xff80, 0xffc0, 0xffe0, 0xfff0, 0xfff8, 0xfffc, 0xfffe, 0xffff
5:	add.w	%d0,%d4				/* to the left */
	sub.w	%d2,%d0
	moveq	#15,%d6
	and.w	%d4,%d6
	sub.w	%d0,%d4
	and.w	%d4,%d7
	cmp.w	%d7,%d6
	bcs	early
	move.w	%d4,%d6				/* backwards, from the last row on: both end in the same word */
	add.w	%d0,%d6
back:	lsr.w	#4,%d6
	and.w	#15,%d0
	ror.w	#4,%d0
	addq.w	#2,%d0
	lsr.w	#4,%d4
	add.w	%d7,%d7
	move.w	right(%pc,%d7.w),%d7
	swap	%d7
	add.w	%d2,%d2
	move.w	left(%pc,%d2.w),%d7
	move.l	%d7,%d2
	moveq	#0,%d7
	move.w	%d6,%d7
	add.l	%d7,%d7
	add.l	%d7,%d1
	moveq	#0,%d7
	move.w	%d4,%d7
	add.l	%d7,%d7
	add.l	%d7,%d3
	move.w	%d5,%d6
	subq.w	#1,%d6
	move.w	%a2,%d7
	muls.w	%d6,%d7
	add.l	%d7,%d3
	move.w	%a3,%d7
	muls.w	%d6,%d7
	add.l	%d7,%d1
	addq.w	#1,%d4
	move.w	#0x500,%d6
	bra	4b
tied:	bmi.s	7f
	cmp.w	%d0,%d2
	bcc	forth
	add.w	%d2,%d4
	sub.w	%d2,%d0
	and.w	%d4,%d7
	bra.s	early
7:	move.w	%d4,%d6
	add.w	%d0,%d6				/* the end of the source */
	add.w	%d2,%d4
	sub.w	%d2,%d0
	and.w	%d4,%d7
	move.w	%d6,%a5
	and.w	#15,%d6
	cmp.w	%d7,%d6
	bcs	9f
	move.w	%a5,%d6
	bra.s	back
early:	sub.w	%d2,%d7				/* the source has a word more: so begin a word early. The edge comes from shifting A, whose first word is 0 */
	cmp.w	#-1,%d7
	blt.s	9f
	lsr.w	#4,%d4
	addq.w	#2,%d4
	move.w	%d4,%d6
	add.w	%d6,%d6
	cmp.w	%a2,%d6
	bge.s	9f				/* that word belongs to the row before */
	moveq	#16,%d6
	sub.w	%d0,%d6
	ror.w	#4,%d6
	move.w	%d6,%d0
	move.w	%d2,%d6
	ror.w	#4,%d6
	or.w	#0x500,%d6
	subq.l	#2,%d3
	moveq	#0,%d2
	add.w	%d7,%d7
	bmi	4b
	lea	right(%pc),%a5
	move.w	(%a5,%d7.w),%d2
	bra	4b
9:	moveq	#0,%d7
	rts

/* d0 sx, d1 sy, d2 dx, d3 dy, d4 width, d5 height, d6 minterm, d7 mask, a0 from, a1 to, a2 temp. d0: planes */
_g_BltBitMap:
	movem.l	%d0-%d7/%a0-%a5,-(%sp)
	tst.w	%d4
	ble	slow
	subq.w	#1,%d5
	cmp.w	#1023,%d5
	bcc	slow
	addq.w	#1,%d5
	move.w	#0x805c,%d4
	cmp.w	pad(%a0),%d4			/* interleaved */
	beq	slow
	cmp.w	pad(%a1),%d4
	beq	slow
	move.b	%d6,%d4				/* does the source matter? */
	lsr.b	#2,%d4
	eor.b	%d6,%d4
	and.b	#0x30,%d4
	beq	slow
	move.w	(%a0),%a3
	move.w	(%a1),%a2
	muls.w	(%a0),%d1
	muls.w	(%a1),%d3
	lea	planes(%a0),%a0
	lea	planes(%a1),%a1
	move.l	%a0,%a4
	move.l	%a1,%a5
	tst.b	%d7
	beq	slow
1:	addq.l	#4,%a4				/* the first plane that counts */
	addq.l	#4,%a5
	lsr.b	#1,%d7
	bcc.s	1b
	move.l	-(%a4),%d6
	add.l	%d1,%d6
	move.l	-(%a5),%d7
	add.l	%d3,%d7
	sub.l	%a4,%a4
	sub.l	%d7,%d6
	bcs.s	2f				/* the source lies before the target */
	move.w	%a2,%d7
	mulu.w	%d5,%d7
	cmp.l	%d7,%d6
	bcc.s	3f
	addq.w	#1,%a4				/* the same memory */
	tst.l	%d6
	bne.s	3f
	cmp.w	%d0,%d2
	ble.s	3f
	subq.w	#2,%a4
	bra.s	3f
2:	neg.l	%d6
	move.w	%a3,%d7
	mulu.w	%d5,%d7
	cmp.l	%d7,%d6
	bcc.s	3f
	subq.w	#1,%a4
3:	jsr	Own(%a6)
	movem.l	(%sp),%d0-%d1
	movem.l	32(%sp),%a0-%a1
	muls.w	(%a0),%d1
	move.w	18(%sp),%d4
	bsr	setup
	beq	8f
	move.l	24(%sp),%d2			/* minterm */
	and.w	#0xf0,%d2
	btst	#9,%d6
	bne.s	1f
	TERM	%d2, %d4
	bra.s	2f
1:	or.w	#0x0a,%d2
2:	or.w	%d2,%d6
	move.l	28(%sp),%d7
	move.b	depth(%a0),%d0
	move.b	depth(%a1),%d4
	cmp.b	%d4,%d0
	bls.s	1f
	move.b	%d4,%d0
1:	cmp.b	#8,%d0
	bls.s	1f
	moveq	#8,%d0
1:	and.w	#15,%d0
	addq.l	#planes,%a0
	addq.l	#planes,%a1
	sub.l	%a2,%a2
	bra.s	5f
4:	lsr.b	#1,%d7
	bcc.s	6f
	move.l	(%a0)+,%d2
	beq.s	7f
	move.l	%d2,%d4
	addq.l	#1,%d4
	beq.s	7f
	add.l	%d1,%d2
	move.l	(%a1)+,%d4
	add.l	%d3,%d4
	WAITBLIT
	move.w	%d6,con0(%a5)
	move.l	%d2,bpt(%a5)
	move.l	%d4,cpt(%a5)
	move.l	%d4,dpt(%a5)
	move.w	%d5,size(%a5)
	addq.w	#1,%a2
5:	dbf	%d0,4b
	jsr	Disown(%a6)
	move.l	%a2,(%sp)
	movem.l	(%sp)+,%d0-%d7/%a0-%a5
	rts
6:	addq.l	#4,%a0
	addq.l	#4,%a1
	dbf	%d0,4b
	jsr	Disown(%a6)
	move.l	%a2,(%sp)
	movem.l	(%sp)+,%d0-%d7/%a0-%a5
	rts
7:	move.l	%a0,%d0				/* a source plane that is all 0 or all 1: this one and those behind it the other way */
	sub.l	32(%sp),%d0
	sub.w	#planes+4,%d0
	lsr.w	#2,%d0
	moveq	#-1,%d1
	lsl.l	%d0,%d1
	and.l	%d1,28(%sp)
	jsr	Disown(%a6)
	move.l	%a2,-(%sp)
	movem.l	4(%sp),%d0-%d7/%a0-%a5
	bsr	_g_BlitAny
	add.l	(%sp)+,%d0
	move.l	%d0,(%sp)
	movem.l	(%sp)+,%d0-%d7/%a0-%a5
	rts
8:	jsr	Disown(%a6)
slow:	movem.l	(%sp)+,%d0-%d7/%a0-%a5
	bra	_g_BlitAny

/* a0 source, d0 sx, d1 its bytes from row to row, a1 RastPort, d2 x, d3 y, d4 width, d5 height */
	S = BOTH				/* d0 to d7, a0, a1 as they are here: BltTemplate's saved registers, or what Text puts there */
_g_BltTemplate:
	movem.l	%d0-%d7/%a0-%a5,-(%sp)
	lea	-BOTH(%sp),%sp
	tst.w	%d4
	ble.s	1f
	tst.w	%d5
	ble.s	1f
	lea	minterms(%a1),%a2
	move.l	%a2,terms(%sp)
	bsr.s	tlock
	jsr	Own(%a6)
	bsr.s	tdraw
	jsr	Disown(%a6)
	bsr.s	tfree
1:	lea	BOTH(%sp),%sp
	movem.l	(%sp)+,%d0-%d7/%a0-%a5
	rts

/* the three have Walk, Part and the parameters above the return address */
	T = 4
tlock:	move.l	T+S+36(%sp),%a1
	tst.l	layer(%a1)
	bne.s	1f
	rts
1:	movem.w	T+S+8(%sp),%d0-%d7		/* x, y, width, height are the odd words */
	add.w	%d1,%d5
	subq.w	#1,%d5
	add.w	%d3,%d7
	subq.w	#1,%d7
	lea	T+w_all(%sp),%a0
	move.w	%d1,(%a0)+
	move.w	%d3,(%a0)+
	move.w	%d5,(%a0)+
	move.w	%d7,(%a0)
	lea	T(%sp),%a0
	bra	_begin
tfree:	move.l	T+S+36(%sp),%a1
	tst.l	layer(%a1)
	bne.s	1f
	rts
1:	lea	T(%sp),%a0
	bra	_end

tdraw:	movem.l	T+S(%sp),%d0-%d5
	movem.l	T+S+32(%sp),%a0-%a1
	tst.l	layer(%a1)
	bne	5f
	move.w	%d1,%a3
	moveq	#0,%d1
	move.l	bitmap(%a1),%a1
	bsr	piece
	beq.s	1f
	rts
1:	movem.w	T+S+8(%sp),%d0-%d7
	add.w	%d1,%d5
	subq.w	#1,%d5
	add.w	%d3,%d7
	subq.w	#1,%d7
	lea	T+p_(%sp),%a0
	move.w	%d1,(%a0)
	move.w	%d3,2(%a0)
	move.w	%d5,4(%a0)
	move.w	%d7,6(%a0)
	move.l	T+S+36(%sp),%a1
	move.l	bitmap(%a1),p_bm(%a0)
	clr.l	12(%a0)
	clr.l	16(%a0)
	lea	T+S(%sp),%a1
	bra	_b_part
4:	movem.w	T+p_(%sp),%d2-%d5
	sub.w	%d2,%d4
	addq.w	#1,%d4
	sub.w	%d3,%d5
	addq.w	#1,%d5
	movem.l	T+S(%sp),%d0-%d1
	move.w	%d1,%a3
	add.w	%d2,%d0
	sub.w	T+w_all(%sp),%d0
	move.w	%d3,%d1
	sub.w	T+w_all+2(%sp),%d1
	muls.w	T+S+6(%sp),%d1
	add.w	T+p_+p_x(%sp),%d2
	add.w	T+p_+p_y(%sp),%d3
	move.l	T+S+32(%sp),%a0
	move.l	T+p_+p_bm(%sp),%a1
	bsr	piece
	bne.s	5f
	lea	T+p_(%sp),%a0
	lea	T+S(%sp),%a1
	bsr	_b_part
5:	lea	T(%sp),%a0
	move.l	T+S+36(%sp),%a1
	lea	T+p_(%sp),%a2
	move.l	%a2,%d0
	bsr	_part
	tst.w	%d0
	bne.s	4b
	rts

/* a1 RastPort, a0 text, d0 letters. The everyday case: letters of 8 pixels, no styles. They are put side by side in chip memory (the blitter is ours, so the room is too), then every plane gets them in one blit.
   Without that memory: TextAny, which does everything itself */
_g_Text:
	movem.l	%d2-%d7/%a2-%a5,-(%sp)
	patched	0x24, 9f
	move.l	nreserved+12(%a6),%d7
	beq	9f
	move.l	%d7,%a5
	cmp.l	#0x4f4b7478,(%a5)+
	bne	9f
	move.l	font(%a1),%a2
	moveq	#80,%d1
	subq.w	#1,%d0
	cmp.w	%d1,%d0
	bcc	8f
	addq.w	#1,%d0
	move.w	xsize(%a2),%d4			/* all letters as wide as the font, and 640 pixels at most */
	beq	9f
	cmp.w	#16,%d4
	bhi	9f
	mulu.w	%d0,%d4
	cmp.w	#640,%d4
	bhi	9f
	move.w	ysize(%a2),%d5
	cmp.w	#HIGH,%d5
	bhi	9f
	move.l	charspace(%a2),%d1
	or.l	charkern(%a2),%d1
	bne	9f
	tst.w	spacing(%a1)
	bne	9f
	moveq	#7,%d1
	and.b	algostyle(%a1),%d1
	bne	9f
	btst	#6,fstyle(%a2)			/* FSF_COLORFONT */
	bne	9f
	move.w	cp_x(%a1),%d2
	move.l	layer(%a1),%d1
	bne.s	1f
	tst.w	%d2
	bmi	9f
	move.l	bitmap(%a1),%a3
	cmp.w	#0x805c,pad(%a3)
	beq	9f
	move.w	(%a3),%d1
	lsl.w	#3,%d1
	sub.w	%d4,%d1
	cmp.w	%d2,%d1
	blt	9f
	bra.s	2f
1:	move.l	%d1,%a3
	tst.l	superbitmap(%a3)
	bne	9f
2:	move.w	cp_y(%a1),%d3
	sub.w	baseline(%a2),%d3
	lea	-BOTH-56(%sp),%sp
	move.w	%d0,%d6
	move.l	%a0,%d7
	moveq	#0,%d0
	moveq	#ROWS,%d1
	movem.l	%d0-%d7,S(%sp)
	move.l	%a5,S+32(%sp)
	move.l	%a1,S+36(%sp)
	lea	minterms(%a1),%a3
	move.l	%a3,terms(%sp)
	bsr	tlock
	jsr	Own(%a6)
	lea	custom,%a5
	WAITBLIT
	move.l	S+28(%sp),%a0
	move.l	S+32(%sp),%a1
	move.w	S+26(%sp),%d0
	move.w	S+22(%sp),%d5
	moveq	#0,%d1
	move.b	lochar(%a2),%d1
	moveq	#0,%d2
	move.b	hichar(%a2),%d2
	sub.w	%d1,%d2
	move.w	modulo(%a2),%d3
	move.l	charloc(%a2),%a3
	move.w	xsize(%a2),%d4
	move.l	chardata(%a2),%a2
	cmp.w	#8,%d4
	beq.s	1f
	bsr	narrow
	bra.s	2f
1:	bsr.s	strip
2:	bne.s	7f
	move.l	S+36(%sp),%a1
	move.w	S+18(%sp),%d4
	add.w	%d4,cp_x(%a1)
	bsr	tdraw
	jsr	Disown(%a6)
	bsr	tfree
	lea	BOTH+56(%sp),%sp
	movem.l	(%sp)+,%d2-%d7/%a2-%a5
	moveq	#0,%d0
	rts
7:	jsr	Disown(%a6)			/* a letter that is not a byte */
	bsr	tfree
	move.w	S+26(%sp),%d0
	move.l	S+28(%sp),%a0
	move.l	S+36(%sp),%a1
	lea	BOTH+56(%sp),%sp
	bra.s	9f
8:	addq.w	#1,%d0
9:	movem.l	(%sp)+,%d2-%d7/%a2-%a5
	bra	_g_TextAny

/* d0 letters from a0 to the strip a1. a2 their pixels, d3 bytes from row to row there, a3 tf_CharLoc, d1 first letter, d2 last one less that, d5 rows. Not Z: one of them is not a byte */
strip:	moveq	#8,%d4
	subq.w	#1,%d0
	subq.w	#1,%d5
	cmp.w	#7,%d5
	bne.s	5f
	cmp.w	#192,%d3
	bne.s	5f
1:	moveq	#0,%d6				/* topaz 8 and what is built like it */
	move.b	(%a0)+,%d6
	sub.w	%d1,%d6
	cmp.w	%d2,%d6
	bhi.s	3f
2:	add.w	%d6,%d6
	add.w	%d6,%d6
	move.l	(%a3,%d6.w),%d6
	cmp.w	%d4,%d6
	bne.s	9f
	swap	%d6
	moveq	#7,%d7
	and.w	%d6,%d7
	bne.s	9f
	lsr.w	#3,%d6
	lea	(%a2,%d6.w),%a4
	move.b	(%a4),(%a1)+
	move.b	192(%a4),ROWS-1(%a1)
	move.b	2*192(%a4),2*ROWS-1(%a1)
	move.b	3*192(%a4),3*ROWS-1(%a1)
	move.b	4*192(%a4),4*ROWS-1(%a1)
	move.b	5*192(%a4),5*ROWS-1(%a1)
	move.b	6*192(%a4),6*ROWS-1(%a1)
	move.b	7*192(%a4),7*ROWS-1(%a1)
	dbf	%d0,1b
	moveq	#0,%d0
9:	rts
3:	move.w	%d2,%d6				/* the letter for unknown ones comes after the last */
	addq.w	#1,%d6
	bra.s	2b
5:	ext.l	%d3
6:	moveq	#0,%d6
	move.b	(%a0)+,%d6
	sub.w	%d1,%d6
	cmp.w	%d2,%d6
	bls.s	1f
	move.w	%d2,%d6
	addq.w	#1,%d6
1:	add.w	%d6,%d6
	add.w	%d6,%d6
	move.l	(%a3,%d6.w),%d6
	cmp.w	%d4,%d6
	bne.s	9b
	swap	%d6
	moveq	#7,%d7
	and.w	%d6,%d7
	bne.s	9b
	lsr.w	#3,%d6
	lea	(%a2,%d6.w),%a4
	move.l	%a1,%a5
	addq.l	#1,%a1
	move.w	%d5,%d7
7:	move.b	(%a4),(%a5)
	add.l	%d3,%a4
	lea	ROWS(%a5),%a5
	dbf	%d7,7b
	dbf	%d0,6b
	moveq	#0,%d0
	rts

/* the same for letters of d4 pixels, 1 to 16. Not Z: one of them is wider than that */
narrow:	movem.l	%d1-%d2/%a1,-(%sp)
	subq.w	#1,%d5
	move.w	%d4,%d6				/* empty first */
	mulu.w	%d0,%d6
	subq.w	#1,%d6
	lsr.w	#5,%d6
	moveq	#0,%d2
	move.w	%d5,%d7
1:	move.l	%a1,%a4
	move.w	%d6,%d1
2:	move.l	%d2,(%a4)+
	dbf	%d1,2b
	lea	ROWS(%a1),%a1
	dbf	%d7,1b
	movem.l	(%sp)+,%d1-%d2/%a1
	subq.w	#1,%d0
	ext.l	%d3
	move.w	%d4,-(%sp)
	moveq	#0,%d4				/* the letter's column */
1:	moveq	#0,%d6
	move.b	(%a0)+,%d6
	sub.w	%d1,%d6
	cmp.w	%d2,%d6
	bls.s	2f
	move.w	%d2,%d6
	addq.w	#1,%d6
2:	add.w	%d6,%d6
	add.w	%d6,%d6
	move.l	(%a3,%d6.w),%d6
	cmp.w	(%sp),%d6
	bhi.s	8f
	tst.w	%d6
	beq.s	7f
	movem.l	%d1-%d2,-(%sp)
	moveq	#-1,%d2
	lsr.l	%d6,%d2
	not.l	%d2
	swap	%d6
	moveq	#15,%d7
	and.w	%d6,%d7
	lsr.w	#4,%d6
	add.w	%d6,%d6
	lea	(%a2,%d6.w),%a4
	move.w	%d4,%d6
	lsr.w	#4,%d6
	add.w	%d6,%d6
	lea	(%a1,%d6.w),%a5
	moveq	#15,%d6
	and.w	%d4,%d6
	lsr.l	%d6,%d2
	move.w	%d5,%d1
	sub.w	%d7,%d6
	bmi.s	4f
3:	move.l	(%a4),%d7
	lsr.l	%d6,%d7
	and.l	%d2,%d7
	or.l	%d7,(%a5)
	add.l	%d3,%a4
	lea	ROWS(%a5),%a5
	dbf	%d1,3b
	bra.s	6f
4:	neg.w	%d6
5:	move.l	(%a4),%d7
	lsl.l	%d6,%d7
	and.l	%d2,%d7
	or.l	%d7,(%a5)
	add.l	%d3,%a4
	lea	ROWS(%a5),%a5
	dbf	%d1,5b
6:	movem.l	(%sp)+,%d1-%d2
7:	add.w	(%sp),%d4
	dbf	%d0,1b
	addq.l	#2,%sp
	moveq	#0,%d0
	rts
8:	addq.l	#2,%sp
	moveq	#1,%d0
	rts

/* all planes. d0 column in the source, d1.l bytes to its first row, a3 from row to row, a0 the source, a1 BitMap, d2 d3 where, d4 d5 how much. Z: nothing done */
piece:	cmp.w	#1023,%d5
	bhi	9f
	muls.w	(%a1),%d3
	move.w	(%a1),%a2
	sub.l	%a4,%a4
	bsr	setup
	beq	9f
	add.l	%a0,%d1
	move.l	T+T+S+36(%sp),%a3
	move.b	mask(%a3),%d7
	move.l	T+T+terms(%sp),%a3
	moveq	#8,%d0
	cmp.b	depth(%a1),%d0
	bls.s	1f
	move.b	depth(%a1),%d0
1:	addq.l	#planes,%a1
	bra.s	5f
2:	lsr.b	#1,%d7
	bcc.s	4f
	moveq	#0,%d2
	move.b	(%a3)+,%d2
	and.b	#0xf0,%d2
	cmp.b	#0xa0,%d2			/* stays as it is */
	beq.s	3f
	btst	#9,%d6
	bne.s	1f
	TERM	%d2, %d4
	bra.s	6f
1:	or.b	#0x0a,%d2
6:	or.w	%d6,%d2
	move.l	(%a1)+,%d4
	add.l	%d3,%d4
	WAITBLIT
	move.w	%d2,con0(%a5)
	move.l	%d1,bpt(%a5)
	move.l	%d4,cpt(%a5)
	move.l	%d4,dpt(%a5)
	move.w	%d5,size(%a5)
	dbf	%d0,2b
	moveq	#1,%d0
	rts
4:	addq.l	#1,%a3
3:	addq.l	#4,%a1
5:	dbf	%d0,2b
	moveq	#1,%d0
	rts
9:	moveq	#0,%d0
	rts

/* what becomes of a plane, by bits 7 and 6 of its minterm (what a 1, a 0 becomes): 0, turned round, nothing, 1. First with edges, then without */
fills:	.word	0x030a, 0x035a, 0, 0x03fa
	.word	0x0100, 0x0355, 0, 0x01ff

/* all pixels of a piece (a0) in the planes of d0, a1 their minterms. d0: 0 if it is too large for one blit */
_solid:	movem.l	%d2-%d7/%a2-%a5,-(%sp)
	bsr.s	fpiece
	movem.l	(%sp)+,%d2-%d7/%a2-%a5
	rts
fpiece:	movem.w	(%a0),%d2-%d5
	move.w	p_x(%a0),%d1
	add.w	%d1,%d2
	add.w	%d1,%d4
	move.w	p_y(%a0),%d1
	add.w	%d1,%d3
	add.w	%d1,%d5
	move.l	p_bm(%a0),%a2
/* the same with d2 d3 d4 d5 the corners, a2 BitMap */
fbox:	sub.w	%d3,%d5
	addq.w	#1,%d5
	cmp.w	#1023,%d5
	bhi	9f
	moveq	#15,%d7
	move.w	%d2,%d6
	and.w	%d7,%d6
	add.w	%d6,%d6
	lea	left(%pc),%a5
	move.w	(%a5,%d6.w),%d1
	swap	%d1
	and.w	%d4,%d7
	add.w	%d7,%d7
	move.w	right-left(%a5,%d7.w),%d1
	lsr.w	#4,%d2
	lsr.w	#4,%d4
	sub.w	%d2,%d4
	addq.w	#1,%d4
	cmp.w	#63,%d4
	bhi	9f
	muls.w	(%a2),%d3
	add.w	%d2,%d2
	ext.l	%d2
	add.l	%d2,%d3
	lsl.w	#6,%d5
	or.w	%d4,%d5
	move.w	(%a2),%d2
	add.w	%d4,%d4
	sub.w	%d4,%d2
	lea	fills(%pc),%a4
	move.w	%d1,%d6				/* one word: both edges are in it */
	move.l	%d1,%d7
	swap	%d7
	and.w	%d7,%d6
	addq.w	#1,%d6
	bne.s	1f
	addq.l	#8,%a4
1:	lea	custom,%a5
	WAITBLIT
	clr.w	con1(%a5)
	moveq	#-1,%d7
	move.w	%d7,adat(%a5)
	move.l	%d1,masks(%a5)
	move.w	%d2,cmod(%a5)
	move.w	%d2,dmod(%a5)
	moveq	#8,%d7
	cmp.b	depth(%a2),%d7
	bls.s	1f
	move.b	depth(%a2),%d7
1:	addq.l	#planes,%a2
	bra.s	5f
2:	lsr.b	#1,%d0
	bcc.s	4f
	move.b	(%a1)+,%d6
	rol.b	#3,%d6
	and.w	#6,%d6
	move.w	(%a4,%d6.w),%d6
	beq.s	3f
	move.l	(%a2)+,%d2
	add.l	%d3,%d2
	WAITBLIT
	move.w	%d6,con0(%a5)
	move.l	%d2,cpt(%a5)
	move.l	%d2,dpt(%a5)
	move.w	%d5,size(%a5)
	dbf	%d7,2b
	moveq	#1,%d0
	rts
4:	addq.l	#1,%a1
3:	addq.l	#4,%a2
5:	dbf	%d7,2b
	moveq	#1,%d0
	rts
9:	moveq	#0,%d0
	rts

/* a1 RastPort, d0 x, d1 y, d2 X, d3 Y */
_g_RectFill:
	movem.l	%d2-%d7/%a2-%a5,-(%sp)
	patched	0x138, 8f
	tst.l	areaptrn(%a1)
	bne.s	8f
	btst	#3,rpflags+1(%a1)			/* AREAOUTLINE */
	bne.s	8f
	move.w	%d2,%d4
	sub.w	%d0,%d4
	blt.s	7f
	cmp.w	#960,%d4
	bcc.s	8f
	move.w	%d3,%d5
	sub.w	%d1,%d5
	blt.s	7f
	cmp.w	#1023,%d5
	bcc.s	8f
fillit:	move.w	%d3,%d5
	move.w	%d2,%d4
	move.w	%d1,%d3
	move.w	%d0,%d2
	move.l	%a1,%a3
	tst.l	layer(%a3)
	bne.s	1f
	jsr	Own(%a6)
	move.l	bitmap(%a3),%a2
	lea	minterms(%a3),%a1
	move.b	mask(%a3),%d0
	bsr	fbox
	jsr	Disown(%a6)
7:	movem.l	(%sp)+,%d2-%d7/%a2-%a5
	rts
8:	movem.l	(%sp)+,%d2-%d7/%a2-%a5
	bra	_g_RectAny
1:	lea	-BOTH-4(%sp),%sp
	move.l	%a3,BOTH(%sp)
	movem.w	%d2-%d5,w_all(%sp)
	move.l	%sp,%a0
	bsr	_begin
	jsr	Own(%a6)
	bra.s	3f
2:	move.l	BOTH(%sp),%a3
	lea	p_(%sp),%a0
	lea	minterms(%a3),%a1
	move.b	mask(%a3),%d0
	bsr	fpiece
3:	move.l	%sp,%a0
	move.l	BOTH(%sp),%a1
	lea	p_(%sp),%a2
	move.l	%a2,%d0
	bsr	_part
	tst.w	%d0
	bne.s	2b
	jsr	Disown(%a6)
	move.l	%sp,%a0
	bsr	_end
	lea	BOTH+4(%sp),%sp
	bra.s	7b

/* a1 RastPort, d0 X, d1 Y. Nearly all lines: up to 999 steps, no layer or all of it in one visible piece. DrawAny has the rest */
_g_Draw:
	movem.l	%d2-%d7/%a2-%a5,-(%sp)
	move.l	%a1,%a4
	move.w	cp_x(%a4),%d2
	move.w	cp_y(%a4),%d3
	move.w	%d0,%d4
	sub.w	%d2,%d4
	bvs	9f
	move.w	%d1,%d5
	sub.w	%d3,%d5
	bvs	9f
	bne.s	1f
	move.w	%d4,%d6				/* a level line: a fill, if it has no pattern */
	add.w	#15,%d6
	cmp.w	#30,%d6
	bls.s	1f
	cmp.w	#-1,lineptrn(%a4)
	bne	9f
	btst	#1,rpflags+1(%a4)
	bne	9f
	move.w	%d4,%d6
	add.w	#960,%d6
	cmp.w	#1920,%d6
	bhi	9f
	bra.s	2f
1:	move.w	%d4,%d6
	add.w	#999,%d6
	cmp.w	#1998,%d6
	bhi	9f
	move.w	%d5,%d6
	add.w	#999,%d6
	cmp.w	#1998,%d6
	bhi	9f
2:	moveq	#3,%d6
	and.b	drawmode(%a4),%d6
	subq.b	#2,%d6
	bne.s	1f
	btst	#0,rpflags+1(%a4)		/* COMPLEMENT without the first dot */
	beq	9f
1:	move.l	bitmap(%a4),%a2
	tst.l	layer(%a4)
	bne	10f
	move.w	%d0,cp_x(%a4)
	move.w	%d1,cp_y(%a4)
	bsr	line
	movem.l	(%sp)+,%d2-%d7/%a2-%a5
	rts

10:	move.w	%d0,%d6
	move.w	%d1,%d7
	move.l	layer(%a4),%a3
	move.l	%a6,%a5
	lea	lock(%a3),%a0
	move.l	4.w,%a6
	jsr	Obtain(%a6)
	move.l	%a5,%a6
	tst.l	superbitmap(%a3)
	bne.s	8f
	add.w	lbounds(%a3),%d2
	sub.w	scroll_x(%a3),%d2
	add.w	lbounds+2(%a3),%d3
	sub.w	scroll_x+2(%a3),%d3
	lea	cliprect(%a3),%a0
3:	move.l	(%a0),%d0			/* the piece where it begins */
	beq.s	8f
	move.l	%d0,%a0
	cmp.w	cbounds(%a0),%d2
	blt.s	3b
	cmp.w	cbounds+4(%a0),%d2
	bgt.s	3b
	cmp.w	cbounds+2(%a0),%d3
	blt.s	3b
	cmp.w	cbounds+6(%a0),%d3
	bgt.s	3b
	tst.l	obscured(%a0)
	bne.s	8f
	move.w	%d2,%d0
	add.w	%d4,%d0
	cmp.w	cbounds(%a0),%d0
	blt.s	8f
	cmp.w	cbounds+4(%a0),%d0
	bgt.s	8f
	move.w	%d3,%d0
	add.w	%d5,%d0
	cmp.w	cbounds+2(%a0),%d0
	blt.s	8f
	cmp.w	cbounds+6(%a0),%d0
	bgt.s	8f
	move.w	%d6,cp_x(%a4)
	move.w	%d7,cp_y(%a4)
	bsr.s	line
	bsr.s	7f
	movem.l	(%sp)+,%d2-%d7/%a2-%a5
	rts
7:	move.l	layer(%a4),%a0
	lea	lock(%a0),%a0
	move.l	%a6,%a5
	move.l	4.w,%a6
	jsr	Release(%a6)
	move.l	%a5,%a6
	rts
8:	bsr.s	7b
	move.w	%d6,%d0
	move.w	%d7,%d1
9:	move.l	%a4,%a1
	movem.l	(%sp)+,%d2-%d7/%a2-%a5
	bra	_g_DrawAny

/* the octants: x falls, y falls, y is the longer way */
octs:	.byte	0x11, 0x15, 0x19, 0x1d, 0x01, 0x09, 0x05, 0x0d

/* a4 RastPort, a2 BitMap, d2 d3 from where there, d4 d5 how far */
line:	bclr	#0,rpflags+1(%a4)
	jsr	Own(%a6)
	moveq	#0,%d7
	tst.w	%d4
	bpl.s	1f
	neg.w	%d4
	addq.w	#1,%d7
1:	tst.w	%d5
	beq	level
	bpl.s	1f
	neg.w	%d5
	addq.w	#2,%d7
notlevel:
1:	cmp.w	%d4,%d5
	bls.s	1f
	exg	%d4,%d5
	addq.w	#4,%d7
1:	move.b	octs(%pc,%d7.w),%d7
	move.b	rpflags+1(%a4),%d0
	and.w	#2,%d0				/* ONE_DOT, the same bit in BLTCON1 */
	or.w	%d0,%d7
	move.b	linpatcnt(%a4),%d0
	sub.b	%d4,linpatcnt(%a4)
	ror.w	#4,%d0
	and.w	#0xf000,%d0
	or.w	%d0,%d7
	muls.w	(%a2),%d3
	move.w	%d2,%d6
	asr.w	#3,%d6
	and.w	#-2,%d6
	ext.l	%d6
	add.l	%d6,%d3
	ror.w	#4,%d2
	and.w	#0xf000,%d2
	or.w	#0x0b0a,%d2
	move.w	%d2,%d6				/* BLTCON0 without the minterm */
	add.w	%d5,%d5
	move.w	%d5,%d0
	add.w	%d0,%d0				/* 4 min */
	sub.w	%d4,%d5				/* 2 min - max */
	move.w	%d5,%d1
	sub.w	%d4,%d1
	add.w	%d1,%d1				/* 4 min - 4 max */
	add.w	%d5,%d5				/* 4 min - 2 max: the first error */
	bpl.s	1f
	or.w	#0x40,%d7
1:	addq.w	#1,%d4
	lsl.w	#6,%d4
	addq.w	#2,%d4
	move.w	lineptrn(%a4),%a3
	lea	minterms(%a4),%a1
	move.b	mask(%a4),%d2
	bsr.s	go
	jmp	Disown(%a6)

/* a line, all planes: a2 BitMap, a1 minterms, d2 planes, d3.l where the first word is, d4 BLTSIZE, d5 first error, d0 d1 BLTBMOD BLTAMOD, d6 BLTCON0 without the minterm, d7 BLTCON1, a3 pattern */
go:	lea	custom,%a5
	WAITBLIT
	move.w	%d1,bmod+2(%a5)			/* A */
	moveq	#-1,%d1
	move.l	%d1,masks(%a5)
	move.w	%d0,bmod(%a5)
	move.w	(%a2),%d0
	move.w	%d0,cmod(%a5)
	move.w	%d0,dmod(%a5)
	move.w	#0x8000,adat(%a5)
	moveq	#8,%d0
	cmp.b	depth(%a2),%d0
	bls.s	1f
	move.b	depth(%a2),%d0
1:	addq.l	#planes,%a2
	bra.s	4f
2:	lsr.b	#1,%d2
	bcc.s	3f
	moveq	#0,%d1
	move.b	(%a1)+,%d1
	and.b	#0xf0,%d1
	or.w	%d6,%d1
	move.l	(%a2)+,%a0
	add.l	%d3,%a0
	WAITBLIT
	move.w	%d7,con1(%a5)
	move.w	%d1,con0(%a5)
	move.w	%a3,bmod+0x10(%a5)		/* BDAT */
	move.w	%d5,bpt+6(%a5)			/* APT, the low word */
	move.l	%a0,cpt(%a5)
	move.l	%a0,dpt(%a5)
	move.w	%d4,size(%a5)
	dbf	%d0,2b
	rts
3:	addq.l	#1,%a1
	addq.l	#4,%a2
4:	dbf	%d0,2b
	rts

level:	cmp.w	#15,%d4
	bls	notlevel
	sub.b	%d4,linpatcnt(%a4)
	tst.w	%d7
	bne.s	1f
	add.w	%d2,%d4
	bra.s	2f
1:	move.w	%d2,%d0
	sub.w	%d4,%d0
	move.w	%d2,%d4
	move.w	%d0,%d2
2:	move.w	%d3,%d5
	lea	minterms(%a4),%a1
	move.b	mask(%a4),%d0
	move.l	%a4,-(%sp)			/* fbox needs a4, and who called us unlocks the layer with it */
	bsr	fbox
	move.l	(%sp)+,%a4
	jmp	Disown(%a6)

/* steps d0 to d1 of a line (a0, struct Line in draw.c) that all lie in the piece a1; d2 planes, a2 minterms. The blitter is ours. What is longer than one blit: stepsAny() */
	l_x = 0
	l_y = 2
	l_max = 4
	l_min = 6
	l_sx = 10
	l_sy = 11
	l_steep = 12
	l_dots = 13
	l_cnt = 14
	l_pat = 16
_steps:	movem.l	%d0-%d7/%a0-%a5,-(%sp)
	move.w	l_max(%a0),%d4
	cmp.w	#8000,%d4
	bhi	9f
	move.w	%d1,%d6
	sub.w	%d0,%d6
	bcs	9f
	addq.w	#1,%d6
	cmp.w	#1000,%d6
	bhi	9f
	move.w	l_min(%a0),%d5
	move.w	%d0,%a4
	moveq	#0,%d3				/* how far the other way */
	move.w	%d5,%d7
	tst.w	%d0
	beq.s	2f
	mulu.w	%d0,%d7
	divu.w	%d4,%d7
	move.w	%d7,%d3
	swap	%d7
	move.w	%d4,%d1
	sub.w	%d7,%d1
	cmp.w	%d1,%d7
	bcs.s	1f
	addq.w	#1,%d3
	sub.w	%d4,%d7
1:	tst.b	l_dots(%a0)			/* one dot in each row: is this the row's first one? */
	beq.s	1f
	tst.b	l_steep(%a0)
	bne.s	1f
	move.w	%d7,%d1
	sub.w	%d5,%d1
	add.w	%d1,%d1
	add.w	%d4,%d1
	bpl	9f
1:	add.w	%d5,%d7
2:	ext.l	%d7
	add.l	%d7,%d7
	moveq	#0,%d1
	move.w	%d4,%d1
	sub.l	%d1,%d7
	add.l	%d7,%d7				/* the error */
	move.l	%d7,%a5
	move.w	%d2,-(%sp)
	tst.b	l_steep(%a0)
	bne.s	3f
	moveq	#0x11,%d1
	tst.b	l_sx(%a0)
	bpl.s	1f
	neg.w	%d0
	addq.w	#4,%d1
1:	tst.b	l_sy(%a0)
	bpl.s	4f
	neg.w	%d3
	addq.w	#8,%d1
	bra.s	4f
3:	moveq	#1,%d1
	tst.b	l_sy(%a0)
	bpl.s	1f
	neg.w	%d0
	addq.w	#4,%d1
1:	tst.b	l_sx(%a0)
	bpl.s	1f
	neg.w	%d3
	addq.w	#8,%d1
1:	exg	%d0,%d3
4:	tst.l	%d7
	bpl.s	1f
	or.w	#0x40,%d1
1:	tst.b	l_dots(%a0)
	beq.s	1f
	addq.w	#2,%d1
1:	moveq	#0,%d7
	move.b	l_cnt(%a0),%d7
	sub.w	%a4,%d7
	ror.w	#4,%d7
	and.w	#0xf000,%d7
	or.w	%d1,%d7
	move.l	p_bm(%a1),%a3
	add.w	l_x(%a0),%d0
	add.w	p_x(%a1),%d0
	add.w	l_y(%a0),%d3
	add.w	p_y(%a1),%d3
	muls.w	(%a3),%d3
	move.w	%d0,%d1
	asr.w	#3,%d1
	and.w	#-2,%d1
	ext.l	%d1
	add.l	%d1,%d3
	ror.w	#4,%d0
	and.w	#0xf000,%d0
	or.w	#0x0b0a,%d0
	exg	%d0,%d6
	lsl.w	#6,%d0
	addq.w	#2,%d0
	exg	%d0,%d4				/* d4 size, d0 max */
	move.w	%d5,%d1
	sub.w	%d0,%d1
	add.w	%d1,%d1
	add.w	%d1,%d1
	move.w	%d5,%d0
	add.w	%d0,%d0
	add.w	%d0,%d0
	move.l	%a5,%d5
	move.w	(%sp)+,%d2
	move.l	%a2,%a1
	move.l	%a3,%a2
	move.w	l_pat(%a0),%a3
	bsr	go
	movem.l	(%sp)+,%d0-%d7/%a0-%a5
	rts
9:	movem.l	(%sp)+,%d0-%d7/%a0-%a5
	bra	_stepsAny

/* four pixels, all in the piece a0: columns d0 d1, rows d2 d3; d4 planes, a1 minterms */
_dots:	movem.l	%d2-%d7/%a2-%a5,-(%sp)
	move.l	p_bm(%a0),%a2
	move.w	p_x(%a0),%d5
	add.w	%d5,%d0
	add.w	%d5,%d1
	move.w	p_y(%a0),%d5
	add.w	%d5,%d2
	add.w	%d5,%d3
	muls.w	(%a2),%d2
	muls.w	(%a2),%d3
	sub.l	%d2,%d3
	moveq	#7,%d5
	and.w	%d0,%d5
	moveq	#-128,%d6
	lsr.b	%d5,%d6
	moveq	#7,%d5
	and.w	%d1,%d5
	moveq	#-128,%d7
	lsr.b	%d5,%d7
	asr.w	#3,%d0
	asr.w	#3,%d1
	moveq	#8,%d5
	cmp.b	depth(%a2),%d5
	bls.s	1f
	move.b	depth(%a2),%d5
1:	addq.l	#planes,%a2
	bra.s	8f
2:	move.l	(%a2)+,%a5
	lsr.b	#1,%d4
	bcc.s	7f
	add.l	%d2,%a5
	btst	#6,(%a1)			/* bit 7: what a 1 becomes, bit 6: what a 0 becomes */
	beq.s	4f
	tst.b	(%a1)+
	bmi.s	3f
	eor.b	%d6,(%a5,%d0.w)
	eor.b	%d7,(%a5,%d1.w)
	add.l	%d3,%a5
	eor.b	%d6,(%a5,%d0.w)
	eor.b	%d7,(%a5,%d1.w)
	bra.s	8f
3:	or.b	%d6,(%a5,%d0.w)
	or.b	%d7,(%a5,%d1.w)
	add.l	%d3,%a5
	or.b	%d6,(%a5,%d0.w)
	or.b	%d7,(%a5,%d1.w)
	bra.s	8f
4:	tst.b	(%a1)+
	bmi.s	8f
	not.b	%d6
	not.b	%d7
	and.b	%d6,(%a5,%d0.w)
	and.b	%d7,(%a5,%d1.w)
	add.l	%d3,%a5
	and.b	%d6,(%a5,%d0.w)
	and.b	%d7,(%a5,%d1.w)
	not.b	%d6
	not.b	%d7
	bra.s	8f
7:	addq.l	#1,%a1
8:	dbf	%d5,2b
	movem.l	(%sp)+,%d2-%d7/%a2-%a5
	rts

/* a1 memory, d0 rows and bytes in a row, d1 flags: 1 wait, 2 d0 is that, 4 not 0 but what is in the upper half */
_g_BltClear:
	btst	#1,%d1
	beq	9f
	movem.l	%d2-%d4/%a2/%a5,-(%sp)
	moveq	#0x7f,%d2
	cmp.w	%d2,%d0
	bhi.s	8f
	move.w	%d0,%d2
	lsr.w	#1,%d2
	beq.s	8f
	move.l	%d0,%d3
	swap	%d3
	tst.w	%d3
	beq.s	8f
	cmp.w	#1023,%d3
	bhi.s	8f
	lsl.w	#6,%d3
	or.w	%d2,%d3
	move.l	%d1,%d4
	move.l	%a1,%a2
	jsr	Own(%a6)
	move.l	%d4,%d2
	swap	%d2
	btst	#2,%d4
	bne.s	1f
	moveq	#0,%d2
1:	lea	custom,%a5
	WAITBLIT
	move.l	#0x01f00000,con0(%a5)
	moveq	#-1,%d1
	move.l	%d1,masks(%a5)
	move.w	%d2,adat(%a5)
	clr.w	dmod(%a5)
	move.l	%a2,dpt(%a5)
	move.w	%d3,size(%a5)
	btst	#0,%d4
	beq.s	1f
	jsr	WaitB(%a6)
1:	jsr	Disown(%a6)
	movem.l	(%sp)+,%d2-%d4/%a2/%a5
	rts
8:	movem.l	(%sp)+,%d2-%d4/%a2/%a5
9:	bra	_g_ClearAny

/* a1 RastPort, a0 mask, d0 x, d1 y, d2 X, d3 Y, d4 the mask's bytes from row to row. Without a pattern: a fill, or, without a layer and as wide as the words it touches, a template */
_g_BltPattern:
	tst.l	areaptrn(%a1)
	bne	9f
	movem.l	%d0-%d7/%a0-%a5,-(%sp)
	move.w	%d2,%d6
	sub.w	%d0,%d6
	blt	8f
	cmp.w	#960,%d6
	bcc	8f
	move.w	%d3,%d7
	sub.w	%d1,%d7
	blt	8f
	cmp.w	#1023,%d7
	bcc	8f
	move.l	%a0,%d5
	beq.s	5f
	tst.l	layer(%a1)
	bne	8f
	move.w	%d0,%d5
	move.w	%d2,%a2
	lsr.w	#4,%d2
	lsr.w	#4,%d5
	sub.w	%d5,%d2
	addq.w	#1,%d2
	add.w	%d2,%d2
	cmp.w	%d4,%d2
	bne	8f
	lea	-BOTH(%sp),%sp
	lea	S(%sp),%a2			/* as BltTemplate has them */
	clr.l	(%a2)+
	move.l	%d2,(%a2)+
	addq.w	#1,%d6
	addq.w	#1,%d7
	move.l	%d0,%d2
	move.l	%d1,%d3
	move.l	%d6,%d4
	move.l	%d7,%d5
	movem.l	%d2-%d5,(%a2)
	lea	own(%sp),%a2
	move.l	%a2,terms(%sp)
	lea	minterms(%a1),%a3
	moveq	#7,%d0
1:	move.b	(%a3)+,%d1			/* where the mask is 0 all stays */
	and.b	#0xc0,%d1
	or.b	#0x20,%d1
	move.b	%d1,(%a2)+
	dbf	%d0,1b
	jsr	Own(%a6)
	bsr	tdraw
	jsr	Disown(%a6)
	lea	BOTH+8(%sp),%sp
	movem.l	(%sp)+,%d2-%d7/%a0-%a5
	rts
5:	movem.l	(%sp)+,%d0-%d7/%a0-%a5
	movem.l	%d2-%d7/%a2-%a5,-(%sp)
	bra	fillit
8:	movem.l	(%sp)+,%d0-%d7/%a0-%a5
9:	bra	_g_PatternAny

/* a side of an area, x y (d0 d1) to X Y (d2 d3), all of it in the piece a0 with its only plane; a1 minterm. d4: the whole line, or 0: one dot in each row and none in the highest, for the fill (y and Y differ).
   The blitter is ours. d0: 0 if it is too long, nothing drawn */
_side:	movem.l	%d2-%d7/%a2-%a5,-(%sp)
	moveq	#0,%d7				/* bits: x falls, y falls, steep, whole */
	tst.w	%d4
	beq.s	1f
	moveq	#8,%d7
1:	sub.w	%d0,%d2
	bvs	9f
	bpl.s	1f
	neg.w	%d2
	addq.w	#1,%d7
1:	sub.w	%d1,%d3
	bvs	9f
	bpl.s	1f
	neg.w	%d3
	addq.w	#2,%d7
1:	moveq	#0,%d4
	move.w	%d2,%d4				/* the longer way */
	moveq	#0,%d5
	move.w	%d3,%d5
	cmp.w	%d4,%d5
	bls.s	1f
	exg	%d4,%d5
	addq.w	#4,%d7
1:	cmp.w	#1000,%d4
	bcc	9f
	move.w	%d4,%d6				/* the last step, then steps less one */
	moveq	#0,%d2				/* the first step */
	moveq	#0,%d3				/* how far the other way by then */
	btst	#3,%d7
	bne.s	5f
	btst	#2,%d7
	beq.s	2f
	subq.w	#1,%d6				/* steep: a dot for each step */
	btst	#1,%d7
	bne.s	5f
	moveq	#1,%d2
	move.w	%d5,%d3
	add.w	%d3,%d3
	cmp.w	%d4,%d3
	bcc.s	1f
	moveq	#0,%d3
	bra.s	6f
1:	moveq	#1,%d3
	bra.s	6f
2:	btst	#1,%d7
	bne.s	3f
	move.w	%d4,%d2				/* down: from the first step of the second row on */
	lsr.w	#1,%d2
	bcs.s	1f
	add.w	%d5,%d2
	subq.w	#1,%d2
	divu.w	%d5,%d2
	bra.s	4f
1:	divu.w	%d5,%d2
	addq.w	#1,%d2
4:	sub.w	%d2,%d6
	moveq	#1,%d3
	bra.s	6f
3:	move.w	%d4,%d3				/* up: to the last step of the row before the last */
	addq.w	#1,%d3
	lsr.w	#1,%d3
	bcs.s	1f
	add.w	%d5,%d3
	subq.w	#1,%d3
	divu.w	%d5,%d3
	sub.w	%d3,%d6
	bra.s	4f
1:	divu.w	%d5,%d3
	sub.w	%d3,%d6
	subq.w	#1,%d6
4:	moveq	#0,%d3
	tst.w	%d6
	bmi	8f
5:	move.w	%d5,%d2				/* from the first step on: the error is 4 min - 2 max */
	add.w	%d2,%d2
	sub.w	%d4,%d2
	add.w	%d2,%d2
	move.w	%d2,%a3
	moveq	#0,%d2
	bra.s	7f
6:	move.w	%d2,%a5				/* 4 ((step + 1) min - other max) - 2 max */
	addq.w	#1,%d2
	mulu.w	%d5,%d2
	tst.w	%d3
	beq.s	1f
	sub.l	%d4,%d2
1:	add.l	%d2,%d2
	sub.l	%d4,%d2
	add.l	%d2,%d2
	move.l	%d2,%a3
	move.w	%a5,%d2
7:	btst	#2,%d7
	beq.s	1f
	exg	%d2,%d3
1:	btst	#0,%d7
	beq.s	1f
	neg.w	%d2
1:	btst	#1,%d7
	beq.s	1f
	neg.w	%d3
1:	add.w	%d2,%d0
	add.w	%d3,%d1
	move.l	p_bm(%a0),%a2
	add.w	p_x(%a0),%d0
	add.w	p_y(%a0),%d1
	muls.w	(%a2),%d1
	move.l	%d1,%d3
	move.w	%d0,%d1
	asr.w	#3,%d1
	and.w	#-2,%d1
	ext.l	%d1
	add.l	%d1,%d3
	ror.w	#4,%d0
	and.w	#0xf000,%d0
	or.w	#0x0b0a,%d0
	exg	%d0,%d6
	addq.w	#1,%d0
	lsl.w	#6,%d0
	addq.w	#2,%d0				/* BLTSIZE */
	move.w	%d7,%d1
	and.w	#7,%d1
	lea	octs(%pc),%a5
	move.b	(%a5,%d1.w),%d1
	btst	#3,%d7
	bne.s	1f
	addq.w	#2,%d1				/* ONEDOT */
1:	move.w	%d1,%d7
	move.l	%a3,%d2
	bpl.s	1f
	or.w	#0x40,%d7
1:	move.w	%d5,%d1
	sub.w	%d4,%d1
	add.w	%d1,%d1
	add.w	%d1,%d1				/* 4 (min - max) */
	move.w	%d0,%d4
	move.w	%d5,%d0
	add.w	%d0,%d0
	add.w	%d0,%d0
	move.l	%d2,%d5
	moveq	#1,%d2
	move.w	#-1,%a3
	bsr	go
8:	movem.l	(%sp)+,%d2-%d7/%a2-%a5
	moveq	#1,%d0
	rts
9:	movem.l	(%sp)+,%d2-%d7/%a2-%a5
	moveq	#0,%d0
	rts
