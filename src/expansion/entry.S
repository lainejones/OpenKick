| SPDX-License-Identifier: MPL-2.0
| expansion.library for OpenKick: the two ROMTags (the library, "diag init"), vectors, register glue. The rest is in expansion.c.
| Written from the NDK headers, the public Zorro documents and tests against the original.
	.text

	moveq	#-1,d0			| not a program
	rts

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	tag2
	.byte	0x02			| RTF_SINGLETASK: the memory on boards has to be there before exec looks around
	.byte	40			| version
	.byte	9			| NT_LIBRARY
	.byte	110			| priority
	.long	_k_name
	.long	_k_id
	.long	libinit

tag2:	.word	0x4AFC
	.long	tag2
	.long	_k_end
	.byte	0x01			| RTF_COLDSTART
	.byte	40
	.byte	0
	.byte	105
	.long	diagname
	.long	diagname
	.long	diaginit

	.globl	_k_name, _k_id, _k_memname, _k_dosname, _k_keep
| "OKKP", first address: memory from there to the end of its board belongs to somebody. SoftKick writes the address into the image it puts
| there (GVP A530: the board itself shows it at $F80000, docs/softkick.md)
	.balign	4
_k_keep:	.long	0x4F4B4B50, 0
| "OKWR", then the boards that have their address already when we start, for SoftKick to fill in: the high address bytes, first board in the
| lowest byte, 0 = no more, and what each says of itself (ExpansionRom). Behind that what SoftKick puts in the place of exec's RESET, JMP (A0):
| after a RESET the board shows nothing until its memory has an address again, so that has to be done from the instruction cache, where the first
| round of the loop puts all of this. OVL has to go down, too: it hides chip RAM and exec's code expects it so
	.globl	_k_bases, _k_roms
	.long	0x4F4B5752
_k_bases:	.long	0
_k_roms:	.space	64
	ori.w	#0x0700,sr
	lea	0x1000000,a0
	sub.l	-20(a0),a0
	move.l	4(a0),a0
	move.l	_k_bases(pc),d3
	moveq	#9,d0
	.word	0x4E7B, 0x0002			| movec d0,cacr: instruction cache on, empty
	moveq	#1,d1
	bra.w	1f
	.balign	4
1:	move.l	d3,d2
	tst.w	d1
	bne.s	2f
	reset
2:	clr.b	0xBFE001
	move.b	#3,0xBFE201
	move.w	#20000,d0
3:	dbf	d0,3b
4:	move.b	d2,d0
	beq.s	6f
	lsl.b	#4,d0
	move.b	d0,0xE8004A
	move.b	d2,0xE80048
	lsr.l	#8,d2
	move.w	#400,d0
5:	dbf	d0,5b
	bra.s	4b
6:	dbf	d1,1b
	move.w	#0x0808,d0
	ext.l	d0
	.word	0x4E7B, 0x0002
	jmp	(a0)
_k_name:	.asciz	"expansion.library"
_k_id:		.asciz	"expansion 40.100 (1.1.2027) OpenKick\r\n"
diagname:	.asciz	"diag init"
_k_memname:	.asciz	"expansion memory"
_k_dosname:	.asciz	"dos.library"
	.even

vectors:
	.word	-1
	.word	open-vectors, close-vectors, null-vectors, null-vectors
	.word	addcd-vectors		|  -30 AddConfigDev(a0)
	.word	addboot-vectors		|  -36 AddBootNode(d0,d1,a0,a1)
	.word	allocboard-vectors	|  -42 AllocBoardMem(d0)
	.word	alloccd-vectors		|  -48 AllocConfigDev()
	.word	allocexp-vectors	|  -54 AllocExpansionMem(d0,d1)
	.word	cfgboard-vectors	|  -60 ConfigBoard(a0,a1)
	.word	cfgchain-vectors	|  -66 ConfigChain(a0)
	.word	find-vectors		|  -72 FindConfigDev(a0,d0,d1)
	.word	freeboard-vectors	|  -78 FreeBoardMem(d0,d1)
	.word	freecd-vectors		|  -84 FreeConfigDev(a0)
	.word	freeexp-vectors		|  -90 FreeExpansionMem(d0,d1)
	.word	readbyte-vectors	|  -96 ReadExpansionByte(a0,d0)
	.word	readrom-vectors		| -102 ReadExpansionRom(a0,a1)
	.word	remcd-vectors		| -108 RemConfigDev(a0)
	.word	writebyte-vectors	| -114 WriteExpansionByte(a0,d0,d1)
	.word	obtain-vectors		| -120 ObtainConfigBinding()
	.word	release-vectors		| -126 ReleaseConfigBinding()
	.word	setbind-vectors		| -132 SetCurrentBinding(a0,d0)
	.word	getbind-vectors		| -138 GetCurrentBinding(a0,d0)
	.word	makedos-vectors		| -144 MakeDosNode(a0)
	.word	adddos-vectors		| -150 AddDosNode(d0,d1,a0)
	.word	null-vectors		| -156 reserved
	.word	writeword-vectors	| -162 WriteExpansionWord(a0,d0,d1)
	.word	-1

libinit:				| a6 = exec
	movem.l	d2-d7/a2-a6,-(sp)
	lea	vectors(pc),a0
	suba.l	a1,a1
	suba.l	a2,a2
	move.l	#390,d0			| struct Base in expansion.c
	moveq	#0,d1
	jsr	-84(a6)			| MakeLibrary
	move.l	d0,-(sp)
	jeq	1f
	jsr	_k_init
1:	move.l	(sp)+,d0
	movem.l	(sp)+,d2-d7/a2-a6
	rts

	.globl	_k_cold
_k_cold:				| (old ExecBase): its ColdCapture, once. It comes back with jmp (a5)
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a6
	move.l	42(a6),a0
	clr.l	42(a6)
	lea	1f(pc),a5
	jmp	(a0)
1:	movem.l	(sp)+,d2-d7/a2-a6
	rts

diaginit:
	movem.l	d2-d7/a2-a6,-(sp)
	lea	_k_name(pc),a1
	jsr	-408(a6)		| OldOpenLibrary
	move.l	d0,-(sp)
	jeq	1f
	jsr	_k_diag
	move.l	(sp),a1
	jsr	-414(a6)		| CloseLibrary
1:	addq.l	#4,sp
	movem.l	(sp)+,d2-d7/a2-a6
	moveq	#0,d0
	rts

| ULONG k_calldiag(board, copy, configdev, base, code): the board's own program, with the registers it is promised
	.globl	_k_calldiag
_k_calldiag:
	movem.l	d2-d7/a2-a6,-(sp)
	lea	48(sp),a1
	movem.l	(a1)+,a0/a2/a3/a5
	move.l	(a1),a1
	move.l	4.w,a6
	jsr	(a1)
	movem.l	(sp)+,d2-d7/a2-a6
	rts

open:	addq.w	#1,32(a6)
	move.l	a6,d0
	rts
close:	subq.w	#1,32(a6)
null:	moveq	#0,d0
	rts

| all arguments go to C in the same order: base, a0, a1, d0, d1
	.macro	glue name, func
\name:	pea	\func(pc)
	jra	call
	.endm
call:					| the function lies on top of the return address
	move.l	d1,-(sp)
	move.l	d0,-(sp)
	move.l	a1,-(sp)
	move.l	a0,-(sp)
	move.l	a6,-(sp)
	move.l	20(sp),a0
	jsr	(a0)
	lea	24(sp),sp
	rts

	glue	addcd,_k_addcd
	glue	addboot,_k_addboot
	glue	allocboard,_k_allocboard
	glue	alloccd,_k_alloccd
	glue	allocexp,_k_allocexp
	glue	cfgboard,_k_cfgboard
	glue	cfgchain,_k_cfgchain
	glue	find,_k_find
	glue	freeboard,_k_freeboard
	glue	freecd,_k_freecd
	glue	freeexp,_k_freeexp
	glue	readbyte,_k_readbyte
	glue	readrom,_k_readrom
	glue	remcd,_k_remcd
	glue	writebyte,_k_writebyte
	glue	setbind,_k_setbind
	glue	getbind,_k_getbind
	glue	makedos,_k_makedos
	glue	adddos,_k_adddos
	glue	writeword,_k_writeword

| void k_leave(APTR board): the left mouse button while an image shown by a GVP A530 starts: BANK = 0 and a reset, then it is the machine's own ROM.
| From chip RAM, as the ROM goes away under us; RESET hides chip RAM, so with that ROM's own RESET, JMP (A0)
	.globl	_k_leave
_k_leave:
	move.l	4(sp),a0
	lea	1f(pc),a1			| not exec's Supervisor(): this early it is still an empty stub (rts)
	move.l	a1,0x20.w			| a user program: the next instruction traps, and is done again as supervisor
1:	ori.w	#0x0700,sr
	lea	2f(pc),a1
	lea	0x60000,a2
	move.l	a2,a3
	moveq	#(9f-2f)/4,d0
3:	move.l	(a1)+,(a2)+
	dbf	d0,3b
	jmp	(a3)
	.balign	4
2:	move.w	#0,0x68(a0)
	nop
	clr.l	4.w
	lea	0xF80000,a2
	lea	0x1000000,a0
	sub.l	-20(a0),a0
	move.l	4(a0),a0
	subq.l	#2,a0
	move.w	#0x3FFF,d0
4:	cmp.l	#0x4E704ED0,(a2)
	beq.s	5f
	addq.l	#2,a2
	dbf	d0,4b
6:	bra.s	6b
5:	jmp	(a2)
	.balign	4
9:
obtain:	lea	344(a6),a0
	move.l	a6,-(sp)
	move.l	4.w,a6
	jsr	-564(a6)
	move.l	(sp)+,a6
	rts
release:
	lea	344(a6),a0
	move.l	a6,-(sp)
	move.l	4.w,a6
	jsr	-570(a6)
	move.l	(sp)+,a6
	rts
