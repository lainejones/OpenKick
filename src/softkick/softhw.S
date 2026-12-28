| SPDX-License-Identifier: MPL-2.0
| softhw.S - SoftKick's part that stays in chip RAM, and the jump into it. See docs/softkick.md
| 68030, 68040 and 68060. Opcodes the assembler may refuse are written as words.
	.text

| ---- void soft_go(void *arg): through Supervisor(), never comes back. arg = struct { ULONG n; struct { ULONG from, to, longs; } c[4]; ULONG restart; }
| Runs from a copy in fast RAM (it is position independent): the chip RAM it writes to is still somebody's.
| a0 = arg, a1 = a stack in the same fast RAM, d0 = 40 for a 68040 or 68060, else 30
	.globl	_soft_go, _soft_go_end
_soft_go:
	ori.w	#0x0700,sr
	move.l	a1,sp
	lea	0xDFF000,a6
	move.w	#0x0F00,0x180(a6)		| red: in supervisor mode
	move.w	#0x7FFF,0x9A(a6)		| no interrupts, no DMA: nobody writes to chip RAM but us
	tst.w	2(a6)
1:	btst	#6,2(a6)			| the blitter first: without DMA it would never end
	bne.s	1b
	move.w	#0x7FFF,0x96(a6)
	move.w	#0x0F00,0x180(a6)		| again: the copper may have changed it
	move.l	28(a0),a2			| the log, until the copy below replaces it
	move.l	#0x4F4B4C47,0x7FC(a2)
	moveq	#1,d1
	move.l	d1,0x800(a2)
	move.b	#'a',0x804(a2)
	moveq	#0,d1
	cmp.w	#40,d0
	bne.s	2f
	.word	0xF4F8				| cpusha bc
	nop
	.word	0x4E7B, 0x1002			| cacr = 0
	.word	0x4E7B, 0x1003			| tc = 0
	.word	0x4E7B, 0x1004, 0x4E7B, 0x1005, 0x4E7B, 0x1006, 0x4E7B, 0x1007
	.word	0xF4D8				| cinva bc
	.word	0xF518				| pflusha
	bra.s	3f
2:	move.l	d1,-(sp)
	.word	0xF017, 0x4000			| pmove (sp),tc
	.word	0xF017, 0x0800			| tt0
	.word	0xF017, 0x0C00			| tt1
	addq.l	#4,sp
	move.w	#0x0808,d1
	.word	0x4E7B, 0x1002			| caches off and empty
3:	move.w	#0x00F0,0x180(a6)		| green: the MMU and the caches are off
	move.b	#'b',0x804(a2)
	move.l	(a0)+,d2
4:	movem.l	(a0)+,a1-a2
	move.l	(a0)+,d1
5:	move.l	(a1)+,(a2)+
	subq.l	#1,d1
	bne.s	5b
	subq.l	#1,d2
	bne.s	4b
	move.l	(a0),a2				| the log: stage 1. `SoftKick LOG' after a keyboard reset into the machine's own ROM
	move.b	#'1',0x804(a2)
	move.w	#0x000F,0x180(a6)		| blue: the image is in place, nothing restarted yet (docs/softkick.md)
	clr.l	4.w				| the first time there is no ExecBase to hand on: this one is another Kickstart's
	move.l	(a0),a0
	jmp	(a0)
_soft_go_end:

| ---- GVP A530 (docs/softkick.md): its BANK register at $68 shows part of its own RAM at $F80000, and that survives a RESET.
| void soft_gtry(struct { ULONG board, value, mark, rom, seen; } *), through ok_super(): the long at `mark' turned round for a moment, the ROM read
	.globl	_soft_gtry, _soft_ggo, _soft_ggo_end
_soft_gtry:
	movem.l	d2/a2,-(sp)
	move.w	#0x0808,d0
	ext.l	d0
	.word	0x4E7A, 0x2002			| movec cacr,d2
	.word	0x4E7B, 0x0002			| both caches off and empty
	move.l	(a0),a1
	move.l	8(a0),a2
	move.l	(a2),d1
	not.l	(a2)
	nop
	move.w	6(a0),0x68(a1)
	nop
	move.l	12(a0),a2
	move.l	(a2),16(a0)
	nop
	move.w	#0,0x68(a1)
	nop
	move.l	8(a0),a2
	move.l	d1,(a2)
	or.l	d0,d2
	.word	0x4E7B, 0x2002
	movem.l	(sp)+,d2/a2
	rts

| void soft_ggo(void *arg): through Supervisor(), never comes back. From a copy in chip RAM: the image may go over anything in fast RAM.
| a0 = struct { ULONG from, to, longs, board, value, log; }, longs = 0 for the machine's own ROM. a1 = a stack in chip RAM
	.balign	4
_soft_ggo:
	ori.w	#0x0700,sr
	move.l	a1,sp
	lea	0xDFF000,a6
	move.w	#0x7FFF,0x9A(a6)
	tst.w	2(a6)
1:	btst	#6,2(a6)			| the blitter first: without DMA it would never end
	bne.s	1b
	move.w	#0x7FFF,0x96(a6)
	move.w	#0x000F,0x180(a6)		| blue: copying
	move.l	12(a0),a2			| the board's own DMA too: a disk or network block still on its way would land in the copy
	move.w	#0,0x40(a2)
	move.w	#1,0x78(a2)
	move.w	#0x0808,d0
	ext.l	d0
	.word	0x4E7B, 0x0002
	movem.l	(a0)+,a1-a2
	move.l	(a0)+,d1
	beq.s	5f
	cmp.l	a2,a1				| the two may overlap
	bcs.s	3f
2:	move.l	(a1)+,(a2)+
	subq.l	#1,d1
	bne.s	2b
	bra.s	5f
3:	move.l	d1,d0
	lsl.l	#2,d0
	add.l	d0,a1
	add.l	d0,a2
4:	move.l	-(a1),-(a2)
	subq.l	#1,d1
	bne.s	4b
5:	move.l	(a0)+,a1
	move.w	2(a0),0x68(a1)
	nop
	clr.l	4.w				| an ExecBase of another Kickstart is nothing to hand on
	move.w	#0x0F0F,0x180(a6)		| magenta: switched
	move.l	4(a0),a2			| the log, for `SoftKick LOG'
	move.l	#0x4F4B4C47,(a2)
	moveq	#2,d1
	move.l	d1,4(a2)
	move.w	#0x4730,8(a2)			| "G0"
	tst.w	2(a0)
	beq.s	13f
	lea	0xF80000,a1			| is the image right where it is shown?
	moveq	#0,d1
	move.w	#0x3FFF,d0
	add.l	d1,d1				| X = 0
10:	.rept	8
	move.l	(a1)+,d2
	addx.l	d2,d1
	.endr
	dbf	d0,10b
	moveq	#0,d2
	addx.l	d2,d1
	move.b	#'1',9(a2)
	addq.l	#1,d1
	beq.s	13f
	move.b	#'x',9(a2)			| no: back to the machine's own ROM
	move.l	-4(a0),a1
	move.w	#0,0x68(a1)
	nop
| After a RESET the board shows the machine's own ROM until its memory has an address again (tests/gvpwake.c); then the image is there at once, BANK is not lost.
| So RESET, OVL down, and the boards up to that memory get their addresses here (the last long of a0's block, first board in the lowest byte), before anybody
| runs from $F80000. From the instruction cache, as RESET hides chip RAM: the first round only fills it. Then the image, behind its own RESET.
| The log gets three digits more, 1 = the image was to be seen: right after RESET, with OVL down, with the addresses given
13:	move.l	8(a0),d6
	lea	0xFFFFE8,a3
	move.l	(a3),d2
	lea	0x1000000,a0
	sub.l	-20(a0),a0
	move.l	4(a0),a0
	moveq	#9,d0
	.word	0x4E7B, 0x0002			| movec d0,cacr: instruction cache on, empty
	moveq	#1,d1
	bra.w	20f
	.balign	4
20:	move.l	d6,d7
	tst.w	d1
	bne.s	21f
	reset
21:	move.l	(a3),d3
	clr.b	0xBFE001
	move.b	#3,0xBFE201
	move.w	#20000,d0
22:	dbf	d0,22b
	move.l	(a3),d4
26:	move.b	d7,d0
	beq.s	28f
	lsl.b	#4,d0
	move.b	d0,0xE8004A
	move.b	d7,0xE80048
	lsr.l	#8,d7
	move.w	#400,d0
27:	dbf	d0,27b
	bra.s	26b
28:	move.l	(a3),d5
	dbf	d1,20b
	move.l	#0x30303000,d0
	cmp.l	d2,d3
	bne.s	23f
	bset	#24,d0
23:	cmp.l	d2,d4
	bne.s	24f
	bset	#16,d0
24:	cmp.l	d2,d5
	bne.s	25f
	bset	#8,d0
25:	move.l	d0,10(a2)
	moveq	#5,d0
	move.l	d0,4(a2)
	move.w	#0x0808,d0
	ext.l	d0
	.word	0x4E7B, 0x0002
	jmp	(a0)
_soft_ggo_end:

| ---- what stays: copied to chip RAM, uncached, mapped 1:1 by our tables and by okmmu.library's
	.globl	_soft_stay, _soft_stay_end, _soft_data
	.balign	4
_soft_stay:
	bra.w	capture				| +0: exec's ColdCapture
	bra.w	restart				| +4: in place of the image's own ColdReboot code
_soft_data:					| +8
k_cpu:	.long	0				| 30 or 40
k_entry:	.long	0				| where the image starts
k_base:	.long	0				| the small ExecBase
k_sum:	.long	0				| its ColdCapture again: the ROM clears it
k_tc:	.long	0
k_urp:	.long	0				| 68030: CRP, SRP (2 longs each), TT0, TT1
k_srp:	.long	0
k_tt:	.long	0, 0, 0, 0
k_old:	.long	0				| the image's ExecBase from before a software reset
k_branch: .long	0				| 68060: clears the branch cache, which knows logical addresses
k_reset: .long	0				| the restart code in the machine's own ROM, or 0
k_try:	.long	0				| TRY=n: only a part, then back into the machine's own ROM. 1: being called, 2: the MMU too
k_save:	.long	0, 0			| behind what softkick.c fills in

| the machine's own ROM calls this right after a reset: overlay off, nothing sized or configured. a5 = the way back into it
capture:
	btst	#6,0xBFE001			| left mouse button: the machine's own ROM
	beq.w	9f
	ori.w	#0x0700,sr
	lea	_soft_stay(pc),a0
	move.b	#'2',0x809(a0)
	move.l	k_try(pc),d0
	bne.w	try
	move.w	#0x00FF,0xDFF180		| cyan: the machine's own ROM has called us (yellow, green and red are its own signs of a fault)
	lea	k_old(pc),a0			| its own ExecBase, not ours: exec looks for KickTags and capture vectors there
	move.l	(a0),4.w			| (accelerators put modules there and restart). 0 the first time
	clr.l	(a0)
	lea	k_tc(pc),a0
	move.l	k_entry(pc),a1
	move.l	k_cpu(pc),d0
	moveq	#0,d1
	cmp.w	#40,d0
	bne.s	2f
	move.l	k_branch(pc),d0
	.word	0x4E7B, 0x0002			| caches off, the branch cache empty
	.word	0xF4D8				| cinva bc
	.word	0x4E7B, 0x1003			| tc = 0
	move.l	4(a0),d0
	.word	0x4E7B, 0x0806			| urp
	.word	0x4E7B, 0x0807			| srp
	move.l	12(a0),d0
	.word	0x4E7B, 0x0004			| itt0
	.word	0x4E7B, 0x0006			| dtt0
	move.l	16(a0),d0
	.word	0x4E7B, 0x0005			| itt1
	.word	0x4E7B, 0x0007			| dtt1
	.word	0xF518				| pflusha
	move.l	(a0),d0
	.word	0x4E7B, 0x0003			| tc
	nop
	bra.s	8f
2:	move.w	#0x0808,d1
	.word	0x4E7B, 0x1002
	addq.l	#4,a0
	.word	0xF010, 0x4C00			| pmove (a0),crp
	subq.l	#4,a0
	.word	0xF010, 0x4000			| pmove (a0),tc
	.word	0xF000, 0x2400			| pflusha
8:	lea	_soft_stay(pc),a0		| is the image still right? The carry goes around in X: move, moveq, dbf and lea leave it alone
	move.b	#'m',0x80A(a0)
	move.l	d2,k_save-_soft_stay(a0)
	move.l	a1,k_save+4-_soft_stay(a0)
	lea	0xF80000,a1
	moveq	#0,d1
	move.w	#0x3FFF,d0
	add.l	d1,d1				| X = 0
7:	.rept	8
	move.l	(a1)+,d2
	addx.l	d2,d1
	.endr
	dbf	d0,7b
	moveq	#0,d2
	addx.l	d2,d1
	move.l	k_save(pc),d2
	move.l	k_save+4(pc),a1
	addq.l	#1,d1
	bne.s	damaged
	move.b	#'3',0x80A(a0)
	move.w	#0x0F0F,0xDFF180		| magenta: the MMU is on. Exec makes the screen nearly black at once
	jmp	(a1)
9:	jmp	(a5)

| memory lost something (power off for a moment only): the machine's own ROM. ColdCapture is clear by now, so it stays there
damaged:
	move.b	#'x',0x80A(a0)
	lea	0x740(a0),a2			| for `SoftKick LOG': plain sums of its 16 parts of 32 KB, twice. What they should be is at 0x700
	moveq	#31,d3
	lea	0xF80000,a1
1:	moveq	#0,d1
	move.w	#0x1FFF,d0
2:	add.l	(a1)+,d1
	dbf	d0,2b
	move.l	d1,(a2)+
	cmp.l	#0x1000000,a1
	bne.s	3f
	lea	0xF80000,a1
3:	dbf	d3,1b
	move.l	k_cpu(pc),d0
	moveq	#0,d1
	cmp.w	#40,d0
	bne.s	2f
	.word	0x4E7B, 0x1003			| tc = 0
	.word	0x4E7B, 0x1004, 0x4E7B, 0x1005, 0x4E7B, 0x1006, 0x4E7B, 0x1007
	.word	0xF4D8, 0xF518
	jmp	(a5)
2:	lea	k_tt(pc),a0			| a zero
	.word	0xF010, 0x4000			| tc
	.word	0xF000, 0x2400
	jmp	(a5)

| TRY=2, 68030: MMU on, add up the image where it is shown, MMU off. '3' in the log if the sum is right, else 'x'
try:	subq.l	#2,d0
	bne.s	9b
	cmp.l	#30,k_cpu-_soft_stay(a0)
	bne.s	9b
	move.b	#'m',0x80A(a0)
	lea	k_urp(pc),a1
	.word	0xF011, 0x4C00			| pmove (a1),crp
	lea	k_tc(pc),a1
	.word	0xF011, 0x4000			| tc
	.word	0xF000, 0x2400			| pflusha
	lea	0xF80000,a1
	moveq	#0,d1
1:	add.l	(a1)+,d1
	bcc.s	2f
	addq.l	#1,d1
2:	cmp.l	#0x1000000,a1
	bne.s	1b
	lea	k_tt(pc),a1			| a zero
	.word	0xF011, 0x4000
	.word	0xF000, 0x2400
	move.b	#'3',0x80A(a0)
	addq.l	#1,d1
	beq.w	9b
	move.b	#'x',0x80A(a0)
	bra.w	9b

| software reset. Any MMU state; this page is 1:1 in all of them. After RESET chip RAM is hidden by the ROM:
| RESET and JMP are one longword, fetched together
restart:
	ori.w	#0x0700,sr
	move.w	#0x7FFF,0xDFF09A
	tst.w	0xDFF002
1:	btst	#6,0xDFF002			| the blitter first: without DMA it would never end
	bne.s	1b
	move.w	#0x7FFF,0xDFF096
	lea	_soft_stay(pc),a0		| the log: A for the first software reset, B ..., and the marks 2 and 3 anew
	move.b	0x808(a0),d0
	cmp.b	#'A',d0
	bcc.s	1f
	moveq	#'A'-1,d0
1:	addq.b	#1,d0
	move.b	d0,0x808(a0)
	move.l	#3,0x804(a0)			| what a tracing image wrote before goes
	move.b	#'.',0x809(a0)
	move.b	#'.',0x80A(a0)
	move.l	k_cpu(pc),d0
	moveq	#0,d1
	cmp.w	#40,d0
	bne.s	2f
	.word	0xF4F8				| cpusha bc
	nop
	.word	0x4E7B, 0x1002
	.word	0x4E7B, 0x1003
	.word	0x4E7B, 0x1004, 0x4E7B, 0x1005, 0x4E7B, 0x1006, 0x4E7B, 0x1007
	.word	0xF4D8, 0xF518
	bra.s	3f
2:	lea	k_tt(pc),a0			| a zero
	.word	0xF010, 0x4000			| tc off
	.word	0xF010, 0x0800
	.word	0xF010, 0x0C00
	move.w	#0x0808,d1
	.word	0x4E7B, 0x1002
3:	lea	k_old(pc),a1
	move.l	4.w,(a1)
	move.l	k_base(pc),a1
	move.l	a1,4.w
	beq.s	5f				| SoftKick OFF: the machine's own ROM
	move.l	k_sum(pc),42(a1)		| ColdCapture
5:	move.w	#0x0F80,0xDFF180		| orange: RESET comes next. Still orange = nothing ran after it (docs/softkick.md: an A2000 does that with its own ROM too)
	move.l	k_reset(pc),d0			| RESET hides chip RAM. Behind a 16 bit bus (A2000) the JMP may not have been fetched by then: use the ROM's
	beq.s	6f
	move.l	d0,a0
	jmp	(a0)
6:	lea	0x1000000,a0			| the documented way to restart
	sub.l	-20(a0),a0
	move.l	4(a0),a0
	subq.l	#2,a0
	nop
	jmp	4f(pc)
	.balign	4
4:	reset
	jmp	(a0)
	nop
	nop
_soft_stay_end:
