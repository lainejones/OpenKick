| SPDX-License-Identifier: MPL-2.0
| keyboard.device for OpenKick: ROMTag and vectors; the rest is in keyboard.c.
| Written from the NDK headers, the autodocs, the hardware manual and tests against the original (docs/input.md).

	.text
#ifdef ALONE				/* a module of its own, for tests: goes before 3.1's by its version */
	moveq	#-1,d0
	rts
#define VERSION 41
#else
#define VERSION 40
#endif

	.globl	_k_romtag
_k_romtag:
	.word	0x4AFC
	.long	_k_romtag
	.long	_k_end
	.byte	0x81			| RTF_AUTOINIT, RTF_COLDSTART
	.byte	VERSION
	.byte	3			| NT_DEVICE
	.byte	45
	.long	_k_name
	.long	_k_id
	.long	inittab

	.globl	_k_name
	.globl	_k_id
_k_name:
	.asciz	"keyboard.device"
_k_id:
	.asciz	"keyboard 40.100 (1.1.2027) OpenKick\r\n"
	.even

inittab:
	.long	KBDSIZE			| struct Dev, see keyboard.c
	.long	vectors
	.long	0
	.long	_k_init

vectors:
	.long	_k_open, _k_close, null, null		|  -6 .. -24
	.long	_k_beginio, _k_abortio			| -30 -36
	.long	-1

null:	moveq	#0,d0
	rts
