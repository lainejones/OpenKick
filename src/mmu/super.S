| SPDX-License-Identifier: MPL-2.0
| super.S - everything that runs in supervisor mode for okmmu.library and its test.
| Each routine is called as LONG f(void *arg) from user mode and gets there through
| exec's Supervisor(). Opcodes the assembler may refuse are written as words.
| 68020 and up.

SYSBASE	= 4
	.text

| ---- LONG ok_super(void (*f)(), APTR arg): d0 of f, called with a0 = arg, interrupts off
	.globl	_ok_super
_ok_super:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a4			| f
	move.l	52(sp),a3			| arg
	move.l	SYSBASE.w,a6
	lea	1f(pc),a5
	jsr	-30(a6)				| Supervisor
	movem.l	(sp)+,d2-d7/a2-a6
	rts
1:	ori.w	#0x0700,sr
	move.l	a3,a0
	jsr	(a4)
	rte

| ---- risky accesses: vectors replaced by ones that come back to `resume' (a2), stack as in d7
| a table of 256 vectors, made on the supervisor stack would be 1 KB: the caller gives the room
	.macro	GUARD				| a1 = room for 256 longs
	.word	0x4E7A, 0x6801			| movec vbr,d6
	move.l	d6,a2
	move.l	a1,d5
	move.w	#255,d0
7:	move.l	(a2)+,(a1)+
	dbf	d0,7b
	move.l	d5,a1
	lea	trap(pc),a2
	move.l	a2,8(a1)			| access fault
	move.l	a2,12(a1)			| address error
	move.l	a2,16(a1)			| illegal
	move.l	a2,32(a1)			| privilege
	move.l	a2,44(a1)			| line F
	move.l	a2,52(a1)			| coprocessor protocol
	move.l	a2,224(a1)			| MMU configuration
	bsr	pushall
	.word	0x4E7B, 0x5801			| movec d5,vbr
	move.l	sp,d7
	move.l	sp,a4				| to leave by, whatever d7 becomes
	.endm
	.macro	UNGUARD
	.word	0x4E7B, 0x6801			| movec d6,vbr
	.endm
trap:	move.l	d7,sp
	jmp	(a2)

| write the data cache back so that the CPU's own vector reads see the new table
pushall:
	move.l	SYSBASE.w,a6
	btst	#3,297(a6)			| AttnFlags: 68040 or better
	beq.s	8f
	.word	0xF4F8				| cpusha bc
	rts
8:	.word	0x4E7A, 0x0002			| movec cacr,d0
	or.w	#0x0808,d0			| clear both caches
	.word	0x4E7B, 0x0002
	rts

| ---- ok_probe: a0 = struct { ULONG pcr, tc, urp, srp, tt[4]; UBYTE has60, hastc, fpu, pad; ULONG vec[256]; }
	.globl	_ok_probe
_ok_probe:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	a0,a3
	lea	36(a3),a1
	GUARD
	clr.l	32(a3)
	lea	1f(pc),a2
	.word	0x4E7A, 0x0808			| movec pcr,d0
	move.l	d0,(a3)
	addq.b	#1,32(a3)
1:	btst	#3,297(a6)
	beq.s	2f
	lea	3f(pc),a2
	.word	0x4E7A, 0x0003			| movec tc,d0
	move.l	d0,4(a3)
	.word	0x4E7A, 0x0806			| urp
	move.l	d0,8(a3)
	.word	0x4E7A, 0x0807			| srp
	move.l	d0,12(a3)
	.word	0x4E7A, 0x0004			| itt0 itt1 dtt0 dtt1
	move.l	d0,16(a3)
	.word	0x4E7A, 0x0005
	move.l	d0,20(a3)
	.word	0x4E7A, 0x0006
	move.l	d0,24(a3)
	.word	0x4E7A, 0x0007
	move.l	d0,28(a3)
	addq.b	#1,33(a3)
	bra.s	3f
2:	lea	3f(pc),a2			| 68030, or a 68851
	subq.l	#8,d7				| room, below which nothing is kept
	move.l	d7,sp
	move.l	sp,a0
	.word	0xF010, 0x4200			| pmove tc,(a0)
	move.l	(a0),4(a3)
	.word	0xF010, 0x4E00			| pmove crp,(a0)
	move.l	(a0),8(a3)
	move.l	4(a0),12(a3)
	.word	0xF010, 0x4A00			| pmove srp,(a0)
	move.l	(a0),16(a3)
	move.l	4(a0),20(a3)
	addq.b	#1,33(a3)
	btst	#2,297(a6)			| only a 68030 has these
	beq.s	3f
	.word	0xF010, 0x0A00			| pmove tt0,(a0)
	move.l	(a0),24(a3)
	.word	0xF010, 0x0E00			| tt1
	move.l	(a0),28(a3)
3:	lea	4f(pc),a2
	.word	0xF200, 0xB000			| fmove.l fpcr,d0
	addq.b	#1,34(a3)
4:	UNGUARD
	move.l	a4,sp
	movem.l	(sp)+,d2-d7/a2-a6
	moveq	#0,d0
	rts

| ---- ok_peek: a0 = struct { APTR addr; ULONG value; ULONG write; ULONG faulted; ULONG vec[256]; }
| reads (or writes value to) one long and says if it faulted
	.globl	_ok_peek
_ok_peek:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	a0,a3
	lea	16(a3),a1
	GUARD
	moveq	#1,d4
	lea	1f(pc),a2
	move.l	(a3),a0
	nop					| finish earlier writes
	tst.l	8(a3)
	bne.s	2f
	move.l	(a0),d0
	nop
	move.l	d0,4(a3)
	bra.s	3f
2:	move.l	4(a3),d0
	move.l	d0,(a0)
	nop
3:	moveq	#0,d4
1:	UNGUARD
	move.l	d4,12(a3)
	move.l	a4,sp
	movem.l	(sp)+,d2-d7/a2-a6
	moveq	#0,d0
	rts

| ---- ok_load40 / ok_load30: a0 = struct { ULONG tc, urp, srp, tt[4], branch; }: load all of it
| translation off in between; the code and the stack are mapped 1:1 before and after
	.globl	_ok_load40
_ok_load40:
	.word	0xF4F8				| cpusha bc
	moveq	#0,d0
	.word	0x4E7B, 0x0003			| tc off
	.word	0xF518				| pflusha
	move.l	4(a0),d0
	.word	0x4E7B, 0x0806
	move.l	8(a0),d0
	.word	0x4E7B, 0x0807
	move.l	12(a0),d0
	.word	0x4E7B, 0x0004
	move.l	16(a0),d0
	.word	0x4E7B, 0x0005
	move.l	20(a0),d0
	.word	0x4E7B, 0x0006
	move.l	24(a0),d0
	.word	0x4E7B, 0x0007
	move.l	(a0),d0
	.word	0x4E7B, 0x0003
	.word	0xF518
	move.l	28(a0),d1			| 68060: clear the branch cache, it knows logical addresses
	bra.s	branch

| 68030: urp/srp are the two longs of CRP, tt[0..1] those of SRP, tt[2..3] TT0 and TT1
	.globl	_ok_load30
_ok_load30:
	clr.l	-(sp)
	move.l	sp,a1
	.word	0xF011, 0x4000			| pmove (a1),tc: off
	lea	4(a0),a1
	moveq	#3,d0
	and.l	(a1),d0				| never set: loading it would be a configuration error
	beq.s	2f
	.word	0xF011, 0x4C00			| crp
2:	lea	12(a0),a1
	moveq	#3,d0
	and.l	(a1),d0
	beq.s	1f
	.word	0xF011, 0x4800			| srp
1:	lea	20(a0),a1
	.word	0xF011, 0x0800			| tt0
	lea	24(a0),a1
	.word	0xF011, 0x0C00			| tt1
	move.l	a0,a1
	.word	0xF011, 0x4000			| tc
	.word	0xF000, 0x2400			| pflusha
	addq.l	#4,sp
	.word	0x4E7A, 0x0002			| movec cacr,d0
	or.w	#0x0808,d0
	.word	0x4E7B, 0x0002
	moveq	#0,d0
	rts

| ---- after a change of the tables
	.globl	_ok_flush40
_ok_flush40:					| a0 = the bit that clears the branch cache, or 0
	.word	0xF4F8, 0xF518
	move.l	a0,d1
branch:	beq.s	1f
	.word	0x4E7A, 0x0002			| movec cacr,d0
	or.l	d1,d0
	.word	0x4E7B, 0x0002
1:	moveq	#0,d0
	rts
	.globl	_ok_flush30
_ok_flush30:
	.word	0xF000, 0x2400
	.word	0x4E7A, 0x0002
	or.w	#0x0808,d0
	.word	0x4E7B, 0x0002
	rts

| ---- ok_fast: a0 = struct { ULONG pcr, on, off; } for a 68060: sets PCR, and bits in CACR; pcr and on get the old values
	.globl	_ok_fast
_ok_fast:
	.word	0xF4F8				| cpusha bc: clears the branch cache too
	.word	0x4E7A, 0x1808			| movec pcr,d1
	move.l	(a0),d0
	move.l	d1,(a0)+
	.word	0x4E7B, 0x0808			| movec d0,pcr
	.word	0x4E7A, 0x0002			| movec cacr,d0
	move.l	(a0),d1
	move.l	d0,(a0)+
	or.l	d1,d0
	move.l	(a0),d1
	not.l	d1
	and.l	d1,d0
	.word	0x4E7B, 0x0002
	moveq	#0,d0
	rts

| ---- in place of exec's CacheControl(): 3.1's is made for the 68040 and clears the bits only a 68060 has.
| Jumped to with a pointer to struct { ULONG bits; void (*old)(); } on the stack, above the return address.
	.globl	_ok_cachecontrol
_ok_cachecontrol:
	move.l	a5,-(sp)
	move.l	4(sp),a5
	move.l	4(a5),a5
	jsr	(a5)				| d0 d1 a6 as they came; d0 = the answer
	move.l	4(sp),a5
	move.l	(a5),d1
	beq.s	1f
	lea	2f(pc),a5
	jsr	-30(a6)				| Supervisor
1:	move.l	(sp)+,a5
	addq.l	#4,sp
	rts
2:	ori.w	#0x0700,sr
	move.l	d0,-(sp)
	.word	0x4E7A, 0x0002			| movec cacr,d0
	tst.w	d0				| code cache off: the branch cache stays off as well
	bmi.s	3f
	and.l	#0xFF7FFFFF,d1
3:	or.l	d1,d0
	.word	0x4E7B, 0x0002
	move.l	(sp)+,d0
	rte

| ---- in place of exec's ColdReboot(): the MMU off first. RESET takes the RAM away that the tables are in (an accelerator's, a board's), and then
| the processor finds no way to the next instruction. Jumped to with a pointer to struct { ULONG bits; void (*old)(); } on the stack.
| Not for SoftKick: its tables are what makes the image visible, and it restarts by itself
	.globl	_ok_coldreboot
_ok_coldreboot:
	move.l	(sp)+,a3			| nobody comes back
	move.l	4(a3),a3
	lea	1f(pc),a5
	jmp	-30(a6)				| Supervisor
1:	move.w	#0x2700,sr
	btst	#3,297(a6)			| AttnFlags: 68040 or better
	beq.s	2f
	.word	0xF4F8				| cpusha bc
	moveq	#0,d0
	.word	0x4E7B, 0x0003			| movec d0,tc
	.word	0xF518				| pflusha
	jmp	(a3)
2:	clr.l	-(sp)
	move.l	sp,a1
	.word	0xF011, 0x4000			| pmove (a1),tc
	.word	0xF000, 0x2400			| pflusha
	.word	0x4E7A, 0x0002			| movec cacr,d0
	or.w	#0x0808,d0			| clear both caches: they know the image in fast RAM
	.word	0x4E7B, 0x0002
	jmp	(a3)				| exec's calls Supervisor() again, from here too

| ---- in place of exec's CachePreDMA() and CachePostDMA(). Jumped to with a pointer to
| struct { struct Base *b; void (*old)(); ULONG on; void (*f)(); } on the stack, above the return address. a0 a1 d0: exec's
	.globl	_ok_dma
_ok_dma:
	move.l	a6,-(sp)
	move.l	4(sp),a6
	tst.l	8(a6)
	beq.s	1f
	move.l	a5,-(sp)
	move.l	12(a6),a5
	move.l	(a6),a6
	jsr	(a5)
	move.l	(sp)+,a5
	move.l	(sp)+,a6
	addq.l	#4,sp
	rts
1:	move.l	4(a6),4(sp)			| the old one instead, as if called directly
	move.l	(sp)+,a6
	rts

| ---- ok_push: a0 = struct { ULONG phys, lines; }: data cache only, written back and forgotten; lines 0 = all of it
	.globl	_ok_push
_ok_push:
	nop
	move.l	4(a0),d0
	beq.s	2f
	move.l	(a0),a0
1:	.word	0xF468				| cpushl dc,(a0)
	lea	16(a0),a0
	subq.l	#1,d0
	bne.s	1b
	nop
	rts
2:	.word	0xF478				| cpusha dc
	nop
	moveq	#0,d0
	rts

| ---- ok_page: a0 = struct { ULONG *descriptor, new, phys; }: another cache mode for one page. Nothing is written
| between the push and the change: the stack may be in that page
	.globl	_ok_page
_ok_page:
	move.l	(a0),a1
	move.l	4(a0),d0
	move.l	8(a0),a0
	nop
	.word	0xF470				| cpushp dc,(a0)
	nop
	move.l	d0,(a1)
	nop
	.word	0xF518				| pflusha
	moveq	#0,d0
	rts

	.globl	_ok_clear30
_ok_clear30:
	.word	0x4E7A, 0x0002			| movec cacr,d0
	or.w	#0x0800,d0			| clear the data cache
	.word	0x4E7B, 0x0002
	moveq	#0,d0
	rts

| ---- ok_trial: a0 = struct { void *new, *old; ULONG *addr; ULONG value; void (*load)(); }
| the value at addr under the new tables, then back to the old ones
	.globl	_ok_trial
_ok_trial:
	movem.l	a2-a3,-(sp)
	move.l	a0,a2
	move.l	16(a2),a3
	move.l	(a2),a0
	jsr	(a3)
	move.l	8(a2),a0
	move.l	(a0),12(a2)
	nop
	move.l	4(a2),a0
	jsr	(a3)
	movem.l	(sp)+,a2-a3
	rts
