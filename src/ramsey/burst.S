| SPDX-License-Identifier: MPL-2.0
| openkick.burst: memory on the A4000's motherboard faster. Ramsey, its controller, can give a line of four longwords in one go: bit 1 of its control register
| $DE0003 for a 68030, with bit 2 (the order a 68040 wants) for a 68040 or 68060. After a reset both are off. Only with memory there, and only for the Ramsey of the
| A4000 (version $0F at $DE0043): no other one was at hand. The switch is made by code in chip memory with interrupts off; then 64 bytes, written before,
| are read again: if one is wrong it goes back to how it was. docs/burst.md
	.text
	moveq	#-1,d0			| not a program
	rts
CTRL = 0xDE0003
VERS = 0xDE0043
MOTHER = 0x04000000			| motherboard memory: from here
CPU = 0x08000000			| to here
romtag:	.word	0x4AFC
	.long	romtag, end
	.byte	0x01, 40, 0, 101	| COLDSTART, version, no type, priority: after expansion.library, before almost everything
	.long	name, id, init
name:	.asciz	"openkick.burst"
id:	.asciz	"openkick.burst 40.1 (1.1.2027)\r\n"
	.even
| a6 ExecBase
init:	movem.l	d2-d5/a2-a5,-(sp)
	move.w	296(a6),d2		| AttnFlags
	moveq	#2,d3
	btst	#3,d2			| 68040 or more
	jne	1f
	btst	#2,d2			| 68030
	jeq	9f
	jra	2f
1:	moveq	#6,d3
2:	move.l	322(a6),a2		| MemList
3:	tst.l	(a2)
	jeq	9f
	move.l	20(a2),d0		| mh_Lower
	cmp.l	#MOTHER,d0
	jcs	4f
	cmp.l	#CPU,d0
	jcs	5f
4:	move.l	(a2),a2
	jra	3b
5:	cmp.b	#0x0F,VERS
	jne	9f
	move.l	a2,a0
	moveq	#80,d0
	jsr	-186(a6)		| Allocate(): from this memory
	move.l	d0,a3
	tst.l	d0
	jeq	9f
	moveq	#sw_end-sw,d0
	moveq	#2,d1			| MEMF_CHIP
	jsr	-198(a6)		| AllocMem()
	move.l	d0,a4
	tst.l	d0
	jeq	8f
	lea	sw(pc),a0
	move.l	a4,a1
	moveq	#(sw_end-sw)/2-1,d0
6:	move.w	(a0)+,(a1)+
	dbra	d0,6b
	jsr	-636(a6)		| CacheClearU()
	move.l	a4,a5
	jsr	-30(a6)			| Supervisor()
	move.l	a4,a1
	moveq	#sw_end-sw,d0
	jsr	-210(a6)		| FreeMem()
8:	move.l	a2,a0
	move.l	a3,a1
	moveq	#80,d0
	jsr	-192(a6)		| Deallocate()
9:	movem.l	(sp)+,d2-d5/a2-a5
	rts

| in chip memory, as supervisor. d2 AttnFlags, d3 bits, a3 80 bytes of the memory
sw:	or.w	#0x0700,sr
	move.l	a3,d0
	add.l	#15,d0
	and.w	#0xFFF0,d0
	move.l	d0,a0			| whole lines
	move.l	a0,a1
	move.l	#0x5AC33C96,d1
	moveq	#15,d0
1:	move.l	d1,(a1)+
	rol.l	#5,d1
	add.l	d0,d1
	dbra	d0,1b
	bsr.w	flush
	lea	CTRL,a1
	move.b	(a1),d4
	or.b	d4,d3
	move.b	d3,(a1)
	tst.b	(a1)			| written before anything else is read
	nop
	move.l	#0x5AC33C96,d1
	moveq	#15,d0
2:	cmp.l	(a0)+,d1
	jne	3f
	rol.l	#5,d1
	add.l	d0,d1
	dbra	d0,2b
	rte
3:	move.b	d4,(a1)
	tst.b	(a1)
	nop
	bsr.w	flush
	rte
| the data cache to the memory, and empty
flush:	btst	#3,d2
	jne	4f
	movec	cacr,d5
	or.w	#0x0800,d5		| CD: clear, the 68030 writes through
	movec	d5,cacr
	rts
4:	nop
	cpusha	dc
	nop
	rts
	.even
sw_end:
	.even
end:
