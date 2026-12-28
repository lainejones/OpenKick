| SPDX-License-Identifier: MPL-2.0
| dmahw.S - a "DMA device" for dmatest: reads and writes memory with the data cache switched off, not emptied. The CPU then
| goes to memory and leaves the cache as it is, like a device on the bus. Called through ok_super (interrupts off).
	.text
| a0 = struct { UBYTE *mem; UBYTE *buf (chip RAM, not cached); ULONG len; ULONG write; ULONG cacr; }
	.globl	_t_dma
_t_dma:
	movem.l	d2-d3/a2-a3,-(sp)
	movem.l	(a0),a1-a2
	move.l	8(a0),d1
	move.l	12(a0),d3
	.word	0x4E7A, 0x0002			| movec cacr,d0
	move.l	d0,16(a0)
	move.l	d0,d2
	and.l	#0x5FFFFEFF,d0			| data cache (68040, 68060), store buffer, data cache (68030) off
	nop
	.word	0x4E7B, 0x0002
	nop
	tst.l	d1
	beq.s	3f
	tst.l	d3
	beq.s	2f
1:	move.b	(a2)+,(a1)+
	subq.l	#1,d1
	bne.s	1b
	bra.s	3f
2:	move.b	(a1)+,(a2)+
	subq.l	#1,d1
	bne.s	2b
3:	nop
	.word	0x4E7B, 0x2002			| movec d2,cacr
	movem.l	(sp)+,d2-d3/a2-a3
	moveq	#0,d0
	rts
