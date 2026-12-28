| SPDX-License-Identifier: MPL-2.0
| Markers for a hang at the start: one ROMTag between any two modules, each writes "[number]" with
| exec's RawPutChar (the A4000's TF4060 sends that to its Pi, /run/a314d/serial.log). Written by
| the list below; not part of a normal ROM. With LIGHT (out/trace4.mod): only four, one letter each,
| because the full set's 76 characters take time between the modules and may hide a timing fault.
| okrom.py build ... --add openkick.trace=out/trace.mod

	.text
	moveq	#-1,d0
	rts

	.macro	MARK n, pri
tag\@:	.word	0x4AFC
	.long	tag\@, end\@
	.byte	0x01, 1, 0, \pri
	.long	name\@, name\@, init\@
name\@:	.asciz	"ok.trace\@"
	.even
init\@:	moveq	#\n,d0
	bra	put
end\@:
	.endm

#ifdef LIGHT
	MARK	'A', 102			| after utility
	MARK	'B', 15			| before intuition and scsi.device
	MARK	'C', 7			| after them
	MARK	'D', -57			| before strap

put:	move.l	a6,-(sp)
	move.l	4.w,a6
	jsr	-516(a6)			| RawPutChar
	move.l	(sp)+,a6
	moveq	#0,d0
	rts
#else
	MARK	0, 115
	MARK	1, 109
	MARK	2, 104
	MARK	3, 102
	MARK	4, 90
	MARK	5, 75
	MARK	6, 67
	MARK	7, 62
	MARK	8, 55
	MARK	9, 47
	MARK	10, 42
	MARK	11, 30
	MARK	12, 15
	MARK	13, 7
	MARK	14, 2
	MARK	15, -20
	MARK	16, -38
	MARK	17, -45
	MARK	18, -52
	MARK	19, -57

	.balign 4
	.long 0x4F4B5030+0
	movem.l d0/d2,-(sp)
	move.w #32,d0
	bsr put
	movem.l (sp)+,d0/d2
	.word 0x203c,0x0000,0x05b0
	rts
	.balign 4
	.long 0x4F4B5030+1
	movem.l d0/d2,-(sp)
	move.w #33,d0
	bsr put
	movem.l (sp)+,d0/d2
	.word 0x41f9,0x00c0,0x0000
	rts
	.balign 4
	.long 0x4F4B5030+2
	movem.l d0/d2,-(sp)
	move.w #34,d0
	bsr put
	movem.l (sp)+,d0/d2
	.word 0x203c,0x0000,0x05b0
	rts
	.balign 4
	.long 0x4F4B5030+3
	movem.l d0/d2,-(sp)
	move.w #35,d0
	bsr put
	movem.l (sp)+,d0/d2
	.word 0x223c,0x0001,0x0004
	rts
	.balign 4
	.long 0x4F4B5030+4
	movem.l d0/d2,-(sp)
	move.w #36,d0
	bsr put
	movem.l (sp)+,d0/d2
	.word 0x41f9,0x00df,0xf000
	rts
| the number on the bus, for the Pi's JTAG samples: $C3nnC3nn written to COLOR00/01 for about 1/8 s
put:	move.l	d2,-(sp)
	move.w	d0,d2
	or.w	#0xC300,d2
	move.w	d2,d0
	swap	d2
	move.w	d0,d2
	move.l	#120000,d0
1:	move.l	d2,0xDFF180
	subq.l	#1,d0
	bne.s	1b
	move.l	(sp)+,d2
	moveq	#0,d0
	rts
#endif
