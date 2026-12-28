| SPDX-License-Identifier: MPL-2.0
| okmod.library: a library with nothing in it, for the test of openkick.boot
	.text
	moveq	#-1,d0
	rts
_tag:	.word	0x4AFC
	.long	_tag, end
	.byte	0x80, 1, 9, 0
	.long	name, id, tab
name:	.asciz	"okmod.library"
id:	.asciz	"okmod.library 1.2 (22.12.2026)\r\n"
	.even
tab:	.long	34, vec, 0, init
vec:	.long	open, close, null, null, -1
init:	move.l	d0,a0
	move.w	#1,20(a0)			| lib_Version
	move.w	#2,22(a0)
	move.b	#9,8(a0)
	move.l	#name,10(a0)
	move.l	#id,24(a0)
	rts
open:	addq.w	#1,32(a6)
	move.l	a6,d0
	rts
close:	subq.w	#1,32(a6)
null:	moveq	#0,d0
	rts
end:
