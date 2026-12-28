| SPDX-License-Identifier: MPL-2.0
| Shell for OpenKick: the two segments that dos.library starts, the ROMTag, the entries of the built-in commands. The rest is in shell.c and commands.c.
| Written from the NDK headers, the autodocs, "Writing a UserShell" (Amiga Mail II-65) and tests against the original.
	.text

| "CLI": dos.library starts it the BCPL way: a hunk with its length and, at the end, the table of the globals it sets (1 is the start).
| The start packet would be there already, as a BPTR in d1; the first Shell after a boot has none.
	.balign	4
cliseg:	.long	0			| next segment
hunk:	.long	(hunkend-hunk)/4
	move.l	d1,d0
	lsl.l	#2,d0
	movem.l	a0/a1/a6,-(sp)
	pea	1.w
	move.l	d0,-(sp)
	jsr	_k_shell		| (packet, first)
	addq.l	#8,sp
	movem.l	(sp)+,a0/a1/a6		| a1 is the caller's BCPL stack frame
	jmp	(a6)
	.balign	4
	.long	0
	.long	1,4
	.long	0x85,4
	.long	0x86
hunkend:

| "shell" and "BootShell": an ordinary process
shseg:	.long	0
	clr.l	-(sp)
	clr.l	-(sp)
	jsr	_k_shell
	addq.l	#8,sp
	rts
	.balign	4

| rt_Init: where dos.library looks for the two
segs:	.long	cliseg
	.long	shseg

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_k_end
	.byte	0			| not started at reset: dos.library finds it by name
	.byte	40			| version
	.byte	0
	.byte	-122
	.long	name
	.long	id
	.long	segs

name:	.asciz	"shell"
id:	.asciz	"shell 40.100 (1.1.2027) OpenKick\r\n"

| The built-in commands are segments of their own in the resident list: next segment, then code. bsr says which one it was.
	.balign	4
NSEG = 26
	.globl	_k_segs
_k_segs:
	.rept	NSEG
	.long	0
	bsr.w	command
	.endr
command:				| d0: length, a0: arguments
	move.l	(sp)+,d1
	sub.l	#_k_segs+8,d1
	lsr.l	#3,d1
	move.l	a0,-(sp)
	move.l	d1,-(sp)
	jsr	_k_command		| (number, arguments)
	addq.l	#8,sp
	rts

| gcc's 32 bit helpers
	.globl	___mulsi3
___mulsi3:
	move.w	4(sp),d0
	mulu.w	10(sp),d0
	move.w	6(sp),d1
	mulu.w	8(sp),d1
	add.w	d1,d0
	swap	d0
	clr.w	d0
	move.w	6(sp),d1
	mulu.w	10(sp),d1
	add.l	d1,d0
	rts

| UWORD k_digit(ULONG *n): the last decimal digit, which n loses
	.globl	_k_digit
_k_digit:
	move.l	4(sp),a0
	moveq	#0,d0
	move.w	(a0),d0
	divu.w	#10,d0
	move.w	d0,(a0)
	move.w	2(a0),d0		| remainder:low word
	divu.w	#10,d0
	move.w	d0,2(a0)
	clr.w	d0
	swap	d0
	rts
