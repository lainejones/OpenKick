| SPDX-License-Identifier: MPL-2.0
| ok060.library for OpenKick: what a 68060 needs from its system. See docs/cpu060.md
|
| - Motorola's 68060 software package (third_party/m68060sp, unchanged, own licence) emulates the instructions the CPU lacks
| - 3.1 switches the FPU off: it is switched on here, and its registers are kept over task switches
|
| It stays until the reset and has no functions of its own. On any other CPU, or when somebody else has set up the FPU
| already (the 68060.library, a newer exec), it does not open. Part of the code is data: from disk only, not for the ROM.

BASESIZE = 36					| struct Library, rounded up to longs
FRONT	= 24					| 4 vectors
SYSBASE	= 4
ThisTask = 276
AttnFlags = 296
SysFlags = 292
TDNestCnt = 295
tc_Flags = 14
tc_SPReg = 54
tc_Launch = 70
TB_LAUNCH = 7
TB_EXCEPT = 5
tc_SigExcept = 30
FLAGS	= 0x70					| AFF_68881, AFF_68882, AFF_FPU40
OTHERS	= 0x8070				| ... or exec's own mark that it keeps an FPU
REGS	= 66					| what exec's Switch() puts on the stack: PC, SR, d0-a6
AREA	= 8+12+96+12				| and what we put below it: old tc_Launch, old tc_Flags, fsave, fp0-fp7, control

	.text
	moveq	#-1,d0				| not a program
	rts

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_m_end
	.byte	0x80				| RTF_AUTOINIT
	.byte	1				| version
	.byte	9				| NT_LIBRARY
	.byte	0
	.long	name
	.long	id
	.long	inittab

name:	.asciz	"ok060.library"
id:	.asciz	"ok060.library 1.1 (1.1.2027) OpenKick\r\n"
id2:	.asciz	"680x0.library 47.0 (1.1.2027) stand-in, see ok060.library\r\n"
name60:	.asciz	"68060.library"
name40:	.asciz	"68040.library"
	.even
names:	.long	name60, name40, 0
standin: .long	open, close, null, null		| and room for calls that some makers' versions have
	.long	null, null, null, null, null, null, null, null, null, null, null, null, -1
inittab:
	.long	BASESIZE, vectors, 0, init
vectors:
	.long	open, close, null, null, -1

open:	addq.w	#1,32(a6)
	move.l	a6,d0
	rts
close:	subq.w	#1,32(a6)
null:	moveq	#0,d0
	rts

| d0 = library base, a6 = exec
init:	movem.l	d2-d7/a2-a5,-(sp)
	move.l	d0,a4
	move.b	#9,8(a4)			| ln_Type
	move.l	#name,10(a4)
	move.b	#6,14(a4)			| LIBF_SUMUSED | LIBF_CHANGED
	move.l	#0x00010001,20(a4)		| 1.1
	move.l	#id,24(a4)
	jsr	-120(a6)			| Disable
	lea	look(pc),a5
	jsr	-30(a6)				| Supervisor: d0 = PCR, or 0 if this is no 68060
	move.l	d0,d2
	beq.s	no
	move.w	AttnFlags(a6),d0
	and.w	#OTHERS,d0
	bne.s	no
	lea	integer(pc),a5
	jsr	-30(a6)
	swap	d2
	cmp.w	#0x0430,d2			| a 68LC060 or 68EC060 has no FPU
	bne.s	yes
	lea	float(pc),a5
	jsr	-30(a6)
	move.w	#-54,a0
	lea	switch(pc),a1
	lea	oldswitch(pc),a2
	bsr	patch
	move.w	#-60,a0
	lea	dispatch(pc),a1
	lea	olddispatch(pc),a2
	bsr	patch
	or.w	#FLAGS,AttnFlags(a6)
yes:	or.w	#0x80,AttnFlags(a6)		| AFF_68060
	jsr	-636(a6)			| CacheClearU
	move.l	a4,d0
	bra.s	out
no:	moveq	#0,d0
out:	move.l	d0,d2
	jsr	-126(a6)			| Enable
	tst.l	d2
	bne	1f
	lea	-FRONT(a4),a1
	moveq	#BASESIZE+FRONT,d0
	jsr	-210(a6)			| FreeMem
	bra.s	3f
| Whoever asks for the makers' libraries gets one that does nothing: the real ones would set all this up once more, and
| Commodore's 68040.library on a 68060 is fatal. SetPatch asks for that one. They stay on the disk for a start without us.
1:	lea	names(pc),a3
2:	move.l	(a3)+,d0
	beq.s	3f
	move.l	d0,a5
	lea	standin(pc),a0
	sub.l	a1,a1
	sub.l	a2,a2
	moveq	#BASESIZE,d0
	moveq	#0,d1
	jsr	-84(a6)				| MakeLibrary
	tst.l	d0
	beq.s	3f
	move.l	d0,a1
	move.b	#9,8(a1)
	move.l	a5,10(a1)
	move.b	#6,14(a1)
	move.l	#0x002F0000,20(a1)		| 47.0
	move.l	#id2,24(a1)
	jsr	-396(a6)			| AddLibrary
	bra.s	2b
3:	move.l	d2,d0
	movem.l	(sp)+,d2-d7/a2-a5
	rts

patch:	move.l	a1,d0				| a0 = offset, a1 = new, a2 = where the old one goes. Not used before that:
	move.l	2(a6,a0.w),(a2)			| interrupts are off
	move.l	a6,a1
	jmp	-420(a6)			| SetFunction

| ---- in supervisor mode, by Supervisor()
look:	moveq	#0,d0
	btst	#3,AttnFlags+1(a6)		| a 68040 or better: the others may take the next one for something else
	beq.s	2f
	.word	0x4E7A, 0x8801			| movec vbr,a0
	move.l	16(a0),d1			| illegal instruction
	move.l	#1f,16(a0)
	move.l	sp,a1
	nop
	.word	0x4E7A, 0x0808			| movec pcr,d0
1:	nop
	move.l	a1,sp
	move.l	d1,16(a0)
2:	rte

integer:
	.word	0x4E7A, 0x8801
	move.l	#ispmod+128,61*4(a0)
	nop
	rte

float:	.word	0x4E7A, 0x8801
	lea	fpvec(pc),a1
	lea	oldfp(pc),a2
	moveq	#(fpend-fpvec)/8-1,d1
1:	move.l	(a1)+,d0
	move.l	(a0,d0.w),(a2)+
	move.l	(a1)+,(a0,d0.w)
	dbf	d1,1b
	.word	0x4E7A, 0x0808			| movec pcr,d0
	bclr	#1,d0
	.word	0x4E7B, 0x0808			| on
	nop
	bsr.s	fresh
	rte

fpvec:	.long	11*4, fpmod+128+0x30		| missing instructions
	.long	49*4, fpmod+128+0x28		| inexact
	.long	50*4, fpmod+128+0x20		| divide by zero
	.long	51*4, fpmod+128+0x18		| underflow
	.long	52*4, fpmod+128+0x08		| operand error
	.long	53*4, fpmod+128+0x10		| overflow
	.long	54*4, fpmod+128+0x00		| signalling NaN
	.long	55*4, fpmod+128+0x38		| data types: denormalized, packed
	.long	60*4, fpmod+128+0x40		| addressing modes
fpend:						| BSUN (48) stays as it is
oldfp:	.long	0,0,0,0,0,0,0,0,0		| in the order of fpvec
oldswitch: .long 0
olddispatch: .long 0

| ---- task switches. exec keeps its own way for a CPU without FPU; the FPU goes beside it.
| 3.1 has a Switch() for the FPU as well, but that looks for the frame type where a 68881 and a 68040 have it.

fresh:	clr.l	-(sp)				| an FPU nobody has used yet: FPCR 0, NaNs
	clr.l	-(sp)
	clr.l	-(sp)
	.word	0xF35F				| frestore (sp)+
	rts

| Switch(), supervisor mode, the task's registers still where they were: ThisTask loses the CPU
switch:	.word	0xF327				| fsave -(sp): 12 bytes, the type in the third
	movem.l	a0-a1,-(sp)
	move.l	SYSBASE.w,a1
	move.l	ThisTask(a1),a1
	tst.b	8+2(sp)
	bne.s	1f
	tst.l	tc_SigExcept(a1)		| its exception code may use the FPU, even if it did not itself
	beq.s	2f
1:	.word	0x4E68				| move usp,a0
	lea	-REGS(a0),a0
	.word	0xF220, 0xBC00			| fmovem.l fpcr/fpsr/fpiar,-(a0)
	.word	0xF220, 0xE0FF			| fmovem.x fp0-fp7,-(a0)
	move.l	8+8(sp),-(a0)
	move.l	8+4(sp),-(a0)
	move.l	8(sp),-(a0)
	clr.l	-(a0)
	move.b	tc_Flags(a1),3(a0)
	move.l	tc_Launch(a1),-(a0)
	move.l	#launch,tc_Launch(a1)
	bset	#TB_LAUNCH,tc_Flags(a1)
	bsr.s	fresh
2:	movem.l	(sp)+,a0-a1
	lea	12(sp),sp
	move.l	oldswitch(pc),-(sp)
	rts

| Dispatch(): the CPU belongs to nobody. A task that ended leaves its FPU behind, without Switch()
dispatch:
	bsr.s	fresh
	move.l	olddispatch(pc),-(sp)
	rts

| tc_Launch of a task whose FPU we have, called by exec's Dispatch()
launch:	subq.l	#4,sp
	movem.l	a0-a1,-(sp)
	move.l	SYSBASE.w,a1
	move.l	ThisTask(a1),a1
	move.l	tc_SPReg(a1),a0
	lea	-AREA(a0),a0
	move.l	(a0),tc_Launch(a1)
	move.l	(a0)+,8(sp)
	bclr	#TB_LAUNCH,tc_Flags(a1)
	btst	#TB_LAUNCH,3(a0)
	beq.s	1f
	bset	#TB_LAUNCH,tc_Flags(a1)
1:	btst	#TB_EXCEPT,tc_Flags(a1)
	bne.s	3f
	pea	4(a0)
	lea	16(a0),a0
	.word	0xF218, 0xD0FF			| fmovem.x (a0)+,fp0-fp7
	.word	0xF210, 0x9C00			| fmovem.l (a0),fpcr/fpsr/fpiar
	move.l	(sp)+,a0
	.word	0xF350				| frestore (a0)
4:	btst	#TB_LAUNCH,tc_Flags(a1)
	movem.l	(sp)+,a0-a1
	bne.s	2f
	addq.l	#4,sp
2:	rts					| the task has one of its own

| exec is about to run tc_ExceptCode, on the stack right below its frame: that would go over our area. So the frame goes
| below the area for that time, and the task comes back by way of `again', which loads the FPU in user mode.
3:	move.l	d0,-(sp)
	lea	AREA-4(a0),a0			| exec's frame
	lea	-AREA-REGS(a0),a1
	moveq	#REGS/2-1,d0
5:	move.w	(a0)+,(a1)+
	dbf	d0,5b
	lea	-REGS(a1),a1
	move.l	(a1),-(a0)			| PC and CCR for `again', where the frame ended
	move.w	4(a1),-(a0)
	move.l	#again,(a1)
	move.l	a1,d0
	move.l	SYSBASE.w,a1
	move.l	ThisTask(a1),a1
	move.l	d0,tc_SPReg(a1)
	move.l	(sp)+,d0
	bra.s	4b

again:	lea	8+12(sp),sp			| no frestore here: an FPU exception still pending is lost
	.word	0xF21F, 0xD0FF			| fmovem.x (sp)+,fp0-fp7
	.word	0xF21F, 0x9C00			| fmovem.l (sp)+,fpcr/fpsr/fpiar
	lea	REGS-6(sp),sp
	rtr

| ---- what Motorola's modules call. User and supervisor see the same memory here, and there is no paging.
| Emulation is supervisor mode, and an interrupt in there cannot change the task: exec notes that it wants to (the top bit of
| SysFlags) and tries again at the next interrupt. With one emulated instruction after the other that one finds us in here
| again: other tasks waited 180 ms, on a 68040 60. So if a switch is due, exec's software interrupt comes right behind the rte.
done:	btst	#5,(sp)				| back to supervisor mode: not now
	bne.s	1f
	move.l	a0,-(sp)
	move.l	SYSBASE.w,a0
	tst.b	SysFlags(a0)
	bpl.s	2f
	tst.b	TDNestCnt(a0)			| Forbid()
	bpl.s	2f
	ori.w	#0x0700,sr			| not in here: it must be waiting when the program goes on, before its next instruction
	move.w	#0x8004,0xDFF09C		| INTREQ: SOFTINT
	tst.w	0xDFF01E			| INTREQR: the write has arrived, and the CPU's interrupt lines have followed
	tst.w	0xDFF01E
	tst.w	0xDFF01E
2:	move.l	(sp)+,a0
1:	rte

	.macro	VEC name, n			| on to what is in the vector table now
\name:	subq.l	#4,sp
	move.l	a0,-(sp)
	.word	0x4E7A, 0x8801			| movec vbr,a0
	move.l	\n*4(a0),4(sp)
	move.l	(sp)+,a0
	rts
	.endm
	VEC	access, 2
	VEC	divzero, 5
	VEC	chk, 6
	VEC	trapcc, 7
	VEC	trace, 9
	VEC	bsun, 48

	.macro	OLD name, n			| on to what was in the vector table before us
\name:	move.l	oldfp+\n*4(pc),-(sp)
	rts
	.endm
	OLD	fline, 0
	OLD	inex, 1
	OLD	dz, 2
	OLD	unfl, 3
	OLD	operr, 4
	OLD	ovfl, 5
	OLD	snan, 6

disabled:					| somebody switched it off: on again, and once more
	move.l	d0,-(sp)
	.word	0x4E7A, 0x0808
	bclr	#1,d0
	.word	0x4E7B, 0x0808
	move.l	(sp)+,d0
	move.l	12(sp),2(sp)
	rte

cas:	bra.l	ispmod+128+0x08
cas2:	bra.l	ispmod+128+0x10
lock:	moveq	#0,d0
	rts

copy:	move.b	(a0)+,(a1)+
	subq.l	#1,d0
	bne.s	copy
	moveq	#0,d1
	rts
readb:	moveq	#0,d0
	move.b	(a0),d0
	moveq	#0,d1
	rts
readw:	moveq	#0,d0
	move.w	(a0),d0
	moveq	#0,d1
	rts
readl:	move.l	(a0),d0
	moveq	#0,d1
	rts
| A mistake in Motorola's package: an emulated instruction with a constant in single precision (fsin.s #1) reads it from the program and
| then takes the number from its own variable, where it has not put it: the result is that of an older operand. The way for operands in
| memory does store it. The files stay as they are, so we store it, for that one caller.
FPLOAD	= 0xB56E				| where it goes on after that read
FPVAR	= -172					| the variable, from a6
ireadl:	move.l	(a0),d0
	move.l	a0,-(sp)
	lea	fpmod+128+FPLOAD(pc),a0
	cmp.l	4(sp),a0
	bne.s	1f
	move.l	d0,FPVAR(a6)
1:	move.l	(sp)+,a0
	moveq	#0,d1
	rts
writeb:	move.b	d0,(a0)
	moveq	#0,d1
	rts
writew:	move.w	d0,(a0)
	moveq	#0,d1
	rts
writel:	move.l	d0,(a0)
	moveq	#0,d1
	rts

	.macro	MEMORY top, il
	.long	copy-\top, copy-\top, copy-\top, readw-\top, \il-\top, readb-\top, readw-\top, readl-\top
	.long	writeb-\top, writew-\top, writel-\top, 0, 0, 0, 0, 0
	.endm

	.balign	4
ispmod:	.long	chk-ispmod, divzero-ispmod, trace-ispmod, access-ispmod, done-ispmod, cas-ispmod, cas2-ispmod, lock-ispmod, lock-ispmod, 0, 0, 0, 0, 0, 0, 0
	MEMORY	ispmod, readl
	.incbin	"out/isp.bin"			| Motorola's, unchanged
	.balign	4
fpmod:	.long	bsun-fpmod, snan-fpmod, operr-fpmod, ovfl-fpmod, unfl-fpmod, dz-fpmod, inex-fpmod, fline-fpmod
	.long	disabled-fpmod, trapcc-fpmod, trace-fpmod, access-fpmod, done-fpmod, 0, 0, 0
	MEMORY	fpmod, ireadl
	.incbin	"out/fpsp.bin"			| Motorola's, unchanged
	.balign	4
	.globl	_m_end
_m_end:
