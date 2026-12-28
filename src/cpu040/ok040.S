| SPDX-License-Identifier: MPL-2.0
| ok040.library for OpenKick: the FPU instructions a 68040 lacks. See docs/cpu040.md
|
| Motorola's 68040 floating point package (third_party/m68040fpsp, unchanged, own licence) emulates them; skel040.S is its system part.
| exec keeps a 68040's FPU registers over task switches by itself.
|
| It stays until the reset and has no functions of its own. On any other CPU, without FPU, or when somebody else (68040.library) was there
| first, it does not open. From disk only, not for the ROM.

BASESIZE = 36					| struct Library, rounded up to longs
FRONT	= 24					| 4 vectors
SYSBASE	= 4
AttnFlags = 296
SysFlags = 292
TDNestCnt = 295

	.text
	moveq	#-1,d0				| not a program
	rts

	.globl	_romtag, oldfp, fpsp_done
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

name:	.asciz	"ok040.library"
id:	.asciz	"ok040.library 1.0 (1.1.2027) OpenKick\r\n"
id2:	.asciz	"68040.library 47.0 (1.1.2027) stand-in, see ok040.library\r\n"
name40:	.asciz	"68040.library"
	.even
names:	.long	name40, 0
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
	move.l	#0x00010000,20(a4)		| 1.0
	move.l	#id,24(a4)
	jsr	-120(a6)			| Disable
	moveq	#0,d2
	move.w	AttnFlags(a6),d0
	and.w	#0x00F8,d0			| 68040, FPU40; not 68881, 68882 (somebody was here), not 68060
	cmp.w	#0x0048,d0
	bne.s	out
	lea	setup(pc),a5
	jsr	-30(a6)				| Supervisor: d0 = 0 on a 68060
	move.l	d0,d2
	beq.s	out
	or.w	#0x30,AttnFlags(a6)		| AFF_68881, AFF_68882: now all of it is there
	jsr	-636(a6)			| CacheClearU
	move.l	a4,d2
out:	jsr	-126(a6)			| Enable
	tst.l	d2
	bne.s	1f
	lea	-FRONT(a4),a1
	moveq	#BASESIZE+FRONT,d0
	jsr	-210(a6)			| FreeMem
	bra.s	3f
| Whoever asks for the makers' libraries gets one that does nothing: the real ones would set all this up once more, and
| Commodore's 68040.library on a 68060 is fatal. SetPatch asks for that one. They stay on the disk for a start without us.
1:	lea	names,a3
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

| supervisor mode, by Supervisor()
setup:	movec	vbr,a0
	move.l	16(a0),d1			| illegal instruction
	move.l	#1f,16(a0)
	move.l	sp,a1
	moveq	#0,d0
	nop
	.word	0x4E7A, 0x0808			| movec pcr,d0: a 68060 has it. 3.1 takes one for a 68040
	moveq	#0,d0
	bra.s	2f
1:	moveq	#1,d0
2:	move.l	a1,sp
	move.l	d1,16(a0)
	tst.l	d0
	beq.s	4f
	lea	fpvec,a1
	lea	oldfp,a2
	moveq	#(fpend-fpvec)/8-1,d1
3:	move.l	(a1)+,d0
	move.l	(a0,d0.w),(a2)+
	move.l	(a1)+,(a0,d0.w)
	dbf	d1,3b
	moveq	#1,d0
4:	nop
	rte

fpvec:	.long	11*4, fline			| missing instructions
	.long	48*4, bsun			| comparison with a NaN
	.long	49*4, inex			| inexact
	.long	50*4, dz			| divide by zero
	.long	51*4, unfl			| underflow
	.long	52*4, operr			| operand error
	.long	53*4, ovfl			| overflow
	.long	54*4, snan			| signalling NaN
	.long	55*4, unsupp			| data types: denormalized, packed
fpend:
oldfp:	.long	0,0,0,0,0,0,0,0,0		| in the order of fpvec

| Emulation is supervisor mode, and an interrupt in there cannot change the task: exec notes that it wants to (the top bit of
| SysFlags) and tries again at the next interrupt. With one emulated instruction after the other that one finds us in here
| again: other tasks waited 180 ms, on a 68040 60. So if a switch is due, exec's software interrupt comes right behind the rte.
fpsp_done:
	btst	#5,(sp)				| back to supervisor mode: not now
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

