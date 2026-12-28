| SPDX-License-Identifier: MPL-2.0
| gameport.device for OpenKick: ROMTag and vectors; the rest is in gameport.c.
| Written from the NDK headers, the autodocs, the hardware manual and tests against the original (docs/input.md).

	.text
#ifdef ALONE				/* a module of its own, for tests: goes before 3.1's by its version */
	moveq	#-1,d0
	rts
#define VERSION 41
#else
#define VERSION 40
#endif

	.globl	_g_romtag
_g_romtag:
	.word	0x4AFC
	.long	_g_romtag
	.long	_g_end
	.byte	0x81			| RTF_AUTOINIT, RTF_COLDSTART
	.byte	VERSION
	.byte	3			| NT_DEVICE
	.byte	60
	.long	_g_name
	.long	_g_id
	.long	inittab

	.globl	_g_name
	.globl	_g_id
_g_name:
	.asciz	"gameport.device"
_g_id:
	.asciz	"gameport 40.100 (1.1.2027) OpenKick\r\n"
	.even

inittab:
	.long	GPDSIZE			| struct Dev, see gameport.c
	.long	vectors
	.long	0
	.long	_g_init

vectors:
	.long	_g_open, _g_close, null, null		|  -6 .. -24
	.long	_g_beginio, _g_abortio			| -30 -36
	.long	-1

| interrupt server, a1 = device: the others in the chain are to be called as well, so Z has to be set
	.globl	_g_server
_g_server:
	bsr	_g_vblank
null:	moveq	#0,d0
	rts
