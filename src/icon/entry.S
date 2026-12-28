| SPDX-License-Identifier: MPL-2.0
| icon.library for OpenKick: ROMTag and vectors; the rest is in icon.c.
| Written from the NDK headers, the autodocs and tests against the original (docs/icon.md).

	.text

	moveq	#-1,d0			| not a program
	rts

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_i_end
	.byte	0x80			| RTF_AUTOINIT: made when somebody opens it, it needs dos
	.byte	40			| version
	.byte	9			| NT_LIBRARY
	.byte	-120			| priority
	.long	_i_name
	.long	i_id
	.long	inittab

_i_name:
	.asciz	"icon.library"
i_id:
	.asciz	"icon 40.100 (1.1.2027) OpenKick\r\n"
	.even

inittab:
	.long	52			| struct IconBase, see icon.c
	.long	vectors
	.long	0
	.long	_i_init

vectors:
	.long	_i_open, _i_close, null, null		|  -6 .. -24
	.long	null, null				| -30 -36 private (Get/PutWBObject)
	.long	_i_GetIcon				| -42 private since 2.0
	.long	_i_PutIcon				| -48 the same
	.long	_i_FreeFreeList				| -54
	.long	null, null				| -60 -66 private (Free/AllocWBObject)
	.long	_i_AddFreeList				| -72
	.long	_i_GetDiskObject			| -78
	.long	_i_PutDiskObject			| -84
	.long	_i_FreeDiskObject			| -90
	.long	_i_FindToolType				| -96
	.long	_i_MatchToolValue			| -102
	.long	_i_BumpRevision				| -108
	.long	_i_FreeAlloc				| -114
	.long	_i_GetDefDiskObject			| -120
	.long	_i_PutDefDiskObject			| -126
	.long	_i_GetDiskObjectNew			| -132
	.long	_i_DeleteDiskObject			| -138
	.long	-1

null:	moveq	#0,d0
	rts
