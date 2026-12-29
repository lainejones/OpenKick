| SPDX-License-Identifier: MPL-2.0
| A module that lies packed in the ROM and is unpacked into RAM when it is started. tools/packrom.py fills in the ROMTag and puts the
| packed module behind this code. PC-relative but for the ROMTag. 68000.
| Unpack comes from IDESCSI (rom/loader.S), here under the MPL-2.0 with its author's permission; the format is described in IDESCSI's tools/pack.py.
	.text

tag:	.word	0x4AFC
	.long	tag			| the rest: packrom.py
	.long	0
	.byte	0, 0, 0, 0
	.long	0, 0
	.long	init

| behind this code: long bytes to unpack, long bytes of the module among them, word offset of its ROMTag, packed data. Behind the module
| come its relocations: the distance to the next one / 2 as a byte, 0 = as a word behind it, twice 0 = the end
init:	movem.l	d2-d3/d7/a2-a5,-(sp)
	lea	end(pc),a4
	move.l	(a4)+,d0
	moveq	#1,d1			| MEMF_PUBLIC
	jsr	-198(a6)		| AllocMem
	tst.l	d0
	jeq	9f
	move.l	d0,a2			| here it will live
	move.l	d0,a1
	move.l	(a4)+,d2
	lea	0(a2,d2.l),a5		| the relocations
	move.w	(a4)+,d2
	lea	0(a2,d2.w),a3		| the ROMTag
	bsr	Unpack
	move.l	a2,d1
	move.l	a2,a0
1:	moveq	#0,d0
	move.b	(a5)+,d0
	jne	2f
	move.b	(a5)+,d0
	lsl.w	#8,d0
	move.b	(a5)+,d0
	tst.w	d0
	jeq	3f
2:	add.l	d0,d0
	add.l	d0,a0
	add.l	d1,(a0)
	jra	1b
3:	jsr	-636(a6)		| CacheClearU
	move.l	a3,a1
	moveq	#0,d1
	jsr	-102(a6)		| InitResident
9:	movem.l	(sp)+,d2-d3/d7/a2-a5
	rts

| a4 = packed data, a1 = where to. d7 = the bit queue, d3 = minus the last offset. Trashes d0/d3/d7/a0/a1/a4
Unpack:	moveq	#-128,d7
	moveq	#-1,d3
UnLits:	bsr.s	UnGamma			| so many literal bytes
1:	move.b	(a4)+,(a1)+
	subq.l	#1,d0
	bne.s	1b
	bsr.s	UnBit			| then the last offset again (0) or a new one
	bcs.s	UnNew
	bsr.s	UnGamma
	bra.s	UnCopy
UnNew:	bsr.s	UnGamma			| the offset's high part, 256 = the end
	cmp.w	#256,d0
	beq.s	UnDone
	subq.l	#1,d0
	lsl.l	#8,d0
	move.b	(a4)+,d0
	not.l	d0
	move.l	d0,d3
	bsr.s	UnGamma
	addq.l	#1,d0
UnCopy:	lea	0(a1,d3.l),a0
1:	move.b	(a0)+,(a1)+
	subq.l	#1,d0
	bne.s	1b
	bsr.s	UnBit			| then literals (0) or a new offset
	bcc.s	UnLits
	bra.s	UnNew
UnDone:	rts

UnBit:	add.b	d7,d7			| the next bit, in the carry and in X
	bne.s	1f
	move.b	(a4)+,d7
	addx.b	d7,d7
1:	rts

UnGamma:
	moveq	#1,d0
1:	bsr.s	UnBit
	bcs.s	2f
	bsr.s	UnBit
	addx.l	d0,d0
	bra.s	1b
2:	rts
	.balign	4
end:
