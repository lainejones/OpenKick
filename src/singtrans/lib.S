| SPDX-License-Identifier: MPL-2.0
| mathieeesingtrans.library for OpenKick: the library around mathtrans/ftr.S (integers, twice) and fpu.S, and the choice between them. docs/singtrans.md
	.text
	moveq	#-1,d0				| not a program
	rts
	.even
	.word	0x4AFC
romtag:	.long	romtag-2
	.long	_s_end
	.byte	0x80				| RTF_AUTOINIT
	.byte	40				| version
	.byte	9				| NT_LIBRARY
	.byte	0				| priority
	.long	name, id, inittab
name:	.asciz	"mathieeesingtrans.library"
id:	.asciz	"mathieeesingtrans 40.100 (1.1.2027) OpenKick\r\n"
	.even
inittab: .long	64, vectors, 0, init		| struct MathIEEEBase ends at 60
vectors:
	.long	open, close, expunge, null
	.long	null, null, null, null, null, null, null, null, null, null, null, null, null, null, null, null, null	| init fills them in
	.long	-1

| a0 the segments, a6 exec
init:	move.l	a5,-(sp)
	move.l	d0,a5
	move.l	a0,34(a5)
	move.l	a6,38(a5)
	move.b	#9,8(a5)			| NT_LIBRARY
	move.b	#6,14(a5)			| LIBF_SUMUSED | LIBF_CHANGED
	move.l	#(40 << 16) + 100,20(a5)
	move.l	#name,10(a5)
	move.l	#id,24(a5)
	move.w	296(a6),d0			| AttnFlags
	move.w	d0,d1
	and.w	#0x70,d1			| 68881, 68882, or the one in a 68040 or 68060
	move.w	d1,42(a5)
	beq.s	1f
	lea	_strfpu,a0
	and.w	#0xc0,d0			| (bit 6: a 68040's or 68060's, bit 7: 68060)
	beq.s	4f
	lea	_strfpx,a0
	bra.s	4f
1:	lea	_str20,a0
	and.w	#0x82,d0			| a 68020 has the long multiplication, a 68060 not any more
	subq.w	#2,d0
	beq.s	4f
	lea	_str0,a0
4:	moveq	#-28,d0			| the addresses in the 17 jumps, the last ones downwards
5:	move.l	(a0)+,(a5,d0.l)
	subq.l	#6,d0
	cmp.l	#-28-6*17,d0
	bne.s	5b
2:	cmp.w	#37,20(a6)
	bcs.s	3f
	jsr	-636(a6)			| CacheClearU()
3:	move.l	a5,d0
	move.l	(sp)+,a5
	rts
open:	addq.w	#1,32(a6)
	bclr	#3,14(a6)			| LIBB_DELEXP
	tst.w	42(a6)
	beq.s	1f
	.chip	68040
	fmove.l	#0x40,fpcr			| for this task: single precision, to the nearest
	.chip	68000
1:	move.l	a6,d0
	rts
close:	subq.w	#1,32(a6)
	bne.s	null
	btst	#3,14(a6)
	beq.s	null
expunge: tst.w	32(a6)
	beq.s	1f
	bset	#3,14(a6)
null:	moveq	#0,d0
	rts
1:	movem.l	d2/a5-a6,-(sp)
	move.l	a6,a5
	move.l	34(a5),d2
	move.l	38(a5),a6
	move.l	a5,a1
	jsr	-252(a6)			| Remove()
	move.l	a5,a1
	moveq	#0,d0
	move.w	16(a5),d0
	sub.l	d0,a1
	add.w	18(a5),d0
	jsr	-210(a6)			| FreeMem()
	move.l	d2,d0
	movem.l	(sp)+,d2/a5-a6
	rts
