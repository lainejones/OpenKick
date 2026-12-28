| skel040.S for OpenKick: the part of Motorola's 68040 floating point package that each system writes for itself.
| MODIFIED VERSION, made from skeleton.sa 3.2 (third_party/m68040fpsp): other exits, no counters, the inexact handler
| only sorts out Motorola's bug 1232. Its licence:
|
|	MOTOROLA MICROPROCESSOR & MEMORY TECHNOLOGY GROUP
|	M68000 Hi-Performance Microprocessor Division
|	M68040 Software Package
|
|	M68040 Software Package Copyright (c) 1993, 1994 Motorola Inc.
|	All rights reserved.
|
|	THE SOFTWARE is provided on an "AS IS" basis and without warranty.
|	To the maximum extent permitted by applicable law,
|	MOTOROLA DISCLAIMS ALL WARRANTIES WHETHER EXPRESS OR IMPLIED,
|	INCLUDING IMPLIED WARRANTIES OF MERCHANTABILITY OR FITNESS FOR A
|	PARTICULAR PURPOSE and any warranty against infringement with
|	regard to the SOFTWARE (INCLUDING ANY MODIFIED VERSIONS THEREOF)
|	and any accompanying written materials.
|
|	To the maximum extent permitted by applicable law,
|	IN NO EVENT SHALL MOTOROLA BE LIABLE FOR ANY DAMAGES WHATSOEVER
|	(INCLUDING WITHOUT LIMITATION, DAMAGES FOR LOSS OF BUSINESS
|	PROFITS, BUSINESS INTERRUPTION, LOSS OF BUSINESS INFORMATION, OR
|	OTHER PECUNIARY LOSS) ARISING OF THE USE OR INABILITY TO USE THE
|	SOFTWARE.  Motorola assumes no responsibility for the maintenance
|	and support of the SOFTWARE.
|
|	You are hereby granted a copyright license to use, modify, and
|	distribute the SOFTWARE so long as this entire notice is retained
|	without alteration in any modified and/or redistributed versions,
|	and that such modified versions are clearly identified as such.
|	No licenses are granted by implication, estoppel or otherwise
|	under any patents or trademarks of Motorola, Inc.

	.include "fpsp.defs"
	.text
	.globl	dz, inex, ovfl, unfl, snan, operr, bsun, fline, unsupp
	.globl	real_dz, real_inex, real_ovfl, real_unfl, real_snan, real_operr, real_bsun, real_fline, real_unsupp
	.globl	real_trace, fpsp_fmt_error, fpsp_done, mem_read, mem_write

| What the package takes on, and where it goes when the exception is the program's own: on to who had the vector before us, with
| the exception still waiting in the FPU, as the CPU itself would leave it.
ovfl:	jmp	fpsp_ovfl
unfl:	jmp	fpsp_unfl
snan:	jmp	fpsp_snan
operr:	jmp	fpsp_operr
bsun:	jmp	fpsp_bsun
fline:	jmp	fpsp_fline
unsupp:	jmp	fpsp_unsupp

	.macro	OLD name, n
\name:	move.l	oldfp+\n*4,-(sp)
	rts
	.endm
	OLD	real_fline, 0
	OLD	real_bsun, 1
	OLD	real_inex, 2
	OLD	real_dz, 3
	OLD	real_unfl, 4
	OLD	real_operr, 5
	OLD	real_ovfl, 6
	OLD	real_snan, 7
	OLD	real_unsupp, 8
dz:	jmp	real_dz

| Bug 1232 of the first 68040s (frame version $40): after a task switch with a signalling NaN, overflow or underflow waiting, that the program
| has not enabled, the CPU reports "inexact" instead. The status register knows better.
inex:	link	a6,#-LOCAL_SIZE
	fsave	-(sp)
	cmp.b	#VER_40,(sp)
	bne.s	9f
	btst	#E1,E_BYTE(a6)
	beq.s	9f
	fmove.l	fpsr,-(sp)
	btst	#snan_bit,2(sp)
	bne.s	1f
	btst	#ovfl_bit,2(sp)
	bne.s	2f
	btst	#unfl_bit,2(sp)
	bne.s	3f
	addq.l	#4,sp
9:	frestore (sp)+
	unlk	a6
	bra	real_inex
1:	addq.l	#4,sp
	frestore (sp)+
	unlk	a6
	bra	snan
2:	addq.l	#4,sp
	frestore (sp)+
	unlk	a6
	bra	ovfl
3:	addq.l	#4,sp
	frestore (sp)+
	unlk	a6
	bra	unfl

real_trace:					| the program is being stepped: on to who does that now
	subq.l	#4,sp
	move.l	a0,-(sp)
	movec	vbr,a0
	move.l	9*4(a0),4(sp)
	move.l	(sp)+,a0
	rts

fpsp_fmt_error:					| an FPU state nobody has heard of: nothing to go back to
	move.l	4.w,a6
	move.l	#0x8000000B,d7			| ACPU_LineF
	jsr	-108(a6)			| Alert
	bra.s	fpsp_fmt_error

| d0 bytes from a0 to a1. User and supervisor see the same memory here.
mem_read:
mem_write:
1:	move.b	(a0)+,(a1)+
	subq.l	#1,d0
	bne.s	1b
	rts
