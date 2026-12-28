| SPDX-License-Identifier: MPL-2.0
| cpustate - prints CACR, VBR, on a 68040/060 also TC, ITT0, ITT1, DTT0, DTT1, on a 68060 PCR; and SR, SSP. For comparing two ROMs
	.text
	move.l	4.w,a6
	lea	buf(pc),a4
	move.w	296(a6),d7
	lea	sup(pc),a5
	jsr	-30(a6)
	lea	dosn(pc),a1
	moveq	#36,d0
	jsr	-552(a6)
	move.l	d0,a6
	lea	fmt(pc),a0
	move.l	a0,d1
	lea	buf(pc),a0
	move.l	a0,d2
	jsr	-954(a6)		| VPrintf
	moveq	#0,d0
	rts
sup:	move.w	d7,2(a4)
	move.w	(sp),6(a4)
	btst	#1,d7
	beq.s	9f
	.word	0x4E7A,0x0002
	move.l	d0,8(a4)
	.word	0x4E7A,0x0801
	move.l	d0,12(a4)
	btst	#3,d7
	beq.s	9f
	.word	0x4E7A,0x0003
	move.l	d0,16(a4)
	.word	0x4E7A,0x0004
	move.l	d0,20(a4)
	.word	0x4E7A,0x0005
	move.l	d0,24(a4)
	.word	0x4E7A,0x0006
	move.l	d0,28(a4)
	.word	0x4E7A,0x0007
	move.l	d0,32(a4)
9:	rte
dosn:	.asciz	"dos.library"
fmt:	.asciz	"attn %08lx sr %08lx cacr %08lx vbr %08lx tc %08lx itt0 %08lx itt1 %08lx dtt0 %08lx dtt1 %08lx\n"
	.even
buf:	.space	40
