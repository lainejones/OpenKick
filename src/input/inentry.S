| SPDX-License-Identifier: MPL-2.0
| input.device for OpenKick: ROMTag, vectors and what C cannot say; the rest is in input.c.
| Written from the NDK headers, the autodocs and tests against the original (docs/input.md).

	.text
#ifdef ALONE				/* a module of its own, for tests: goes before 3.1's by its version */
	moveq	#-1,d0
	rts
#define VERSION 41
#else
#define VERSION 40
#endif

	.globl	_i_romtag
_i_romtag:
	.word	0x4AFC
	.long	_i_romtag
	.long	_i_end
	.byte	0x81			| RTF_AUTOINIT, RTF_COLDSTART
	.byte	VERSION
	.byte	3			| NT_DEVICE
	.byte	40
	.long	_i_name
	.long	_i_id
	.long	inittab

	.globl	_i_name
	.globl	_i_id
	.globl	_i_kbd
	.globl	_i_gp
	.globl	_i_tim
_i_name:
	.asciz	"input.device"
_i_id:
	.asciz	"input 40.100 (1.1.2027) OpenKick\r\n"
_i_kbd:
	.asciz	"keyboard.device"
_i_gp:
	.asciz	"gameport.device"
_i_tim:
	.asciz	"timer.device"
	.even

inittab:
	.long	INDSIZE			| struct Dev, see input.c
	.long	vectors
	.long	0
	.long	_i_init

vectors:
	.long	_i_open, _i_close, null, null		|  -6 .. -24
	.long	_i_beginio, _i_abortio, _i_peek		| -30 -36 -42
	.long	-1

null:	moveq	#0,d0
	rts

| the task's first instruction: exec has no place for an argument, so the device comes from the task: tc_UserData
	.globl	_i_task
_i_task:
	move.l	4.w,a6
	move.l	276(a6),a0		| ThisTask
	move.l	88(a0),-(sp)
	bsr	_i_main			| never comes back

| struct InputEvent *i_call(a0 = events, a1 = struct Interrupt *): a handler; whatever registers it spoils
	.globl	_i_call
_i_call:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	18(a1),a2		| is_Code
	move.l	14(a1),a1		| is_Data
	move.l	4.w,a6
	jsr	(a2)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
