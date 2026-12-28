| SPDX-License-Identifier: MPL-2.0
| console.device for OpenKick: ROMTag and vectors; the rest is in console.c.
| Written from the NDK headers, the autodocs and tests against the original (docs/console.md).

	.text

	moveq	#-1,d0			| not a program
	rts

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_c_end
	.byte	0x81			| RTF_AUTOINIT, RTF_COLDSTART
	.byte	40			| version
	.byte	3			| NT_DEVICE
	.byte	5			| priority: after Intuition
	.long	_c_name
	.long	_c_id
	.long	inittab

	.globl	_c_name
	.globl	_c_id
_c_name:
	.asciz	"console.device"
_c_id:
	.asciz	"console 40.100 (1.1.2027) OpenKick\r\n"
	.even

inittab:
	.long	DEVSIZE			| struct Dev, see console.c
	.long	vectors
	.long	0
	.long	_c_init

vectors:
	.long	_c_open, _c_close, null, null		|  -6 .. -24
	.long	_c_beginio, _c_abortio			| -30 -36
	.long	CDInputHandler, _c_rawkeyconvert	| -42 -48
	.long	_c_getsnip, _c_setsnip			| -54 -60
	.long	_c_addhook, _c_remhook			| -66 -72
	.long	-1

null:	moveq	#0,d0
	rts

| the handler in input.device's list: events a0, data (the device) a1. Also the documented vector, with the same registers
	.globl	_c_handler
_c_handler:
CDInputHandler:
	move.l	a0,-(sp)
	jsr	_c_input
	move.l	(sp)+,d0
	rts

| the same above Intuition, for marking only
	.globl	_c_above
_c_above:
	move.l	a0,-(sp)
	jsr	_c_follow
	move.l	(sp)+,d0
	rts

| void c_callhook(a0 = hook, a1 = message, a2 = unit)
	.globl	_c_callhook
_c_callhook:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	8(a0),a3		| h_Entry
	jsr	(a3)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
