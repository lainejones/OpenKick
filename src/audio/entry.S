| SPDX-License-Identifier: MPL-2.0
| audio.device for OpenKick: ROMTag and vectors; the rest is in audio.c.
| Written from the NDK headers, the autodocs and tests against the original (docs/audio.md).

	.text

	moveq	#-1,d0			| not a program
	rts

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_a_end
	.byte	0x80			| RTF_AUTOINIT: made when somebody opens it
	.byte	40			| version
	.byte	3			| NT_DEVICE
	.byte	-120			| priority
	.long	a_name
	.long	a_id
	.long	inittab

a_name:
	.asciz	"audio.device"
a_id:
	.asciz	"audio 40.100 (1.1.2027) OpenKick\r\n"
	.even

inittab:
	.long	DEVSIZE			| struct Dev, see audio.c
	.long	vectors
	.long	0
	.long	_a_init

	.globl	_a_name
	.globl	_a_id
	.set	_a_name,a_name
	.set	_a_id,a_id

vectors:
	.long	_a_open, _a_close, null, null		|  -6 .. -24
	.long	_a_beginio				| -30
	.long	_a_abortio				| -36
	.long	-1

null:	moveq	#0,d0
	rts
