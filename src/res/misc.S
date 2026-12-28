| SPDX-License-Identifier: MPL-2.0
| misc.resource for OpenKick: who has the serial and the parallel port.
| Written from the NDK headers, the autodocs and tests against the original (docs/resources.md).
	.text
	moveq	#-1,d0			| not a program
	rts
romtag:	.word	0x4AFC
	.long	romtag, end
	.byte	0x81, 40, 8, 70		| AUTOINIT and COLDSTART, version, NT_RESOURCE, priority
	.long	name, id, init
name:	.asciz	"misc.resource"
id:	.asciz	"misc 40.100 (1.1.2027) OpenKick\r\n"
	.even
init:	.long	50, vectors, fields, 0
vectors: .word	-1, alloc-vectors, free-vectors, -1
fields:	.word	0xE000, 8, 0x0800	| INITBYTE type
	.word	0xC000, 10
	.long	name
	.word	0xE000, 14, 0x0600	| LIBF_CHANGED, LIBF_SUMUSED
	.word	0xD000, 20, 40, 0xD000, 22, 100
	.word	0xC000, 24
	.long	id
	.word	0

| owner = AllocMiscResource(d0 = unit, a1 = name): 0 = it is yours
alloc:	moveq	#4,d1
	cmp.l	d1,d0
	jcc	9f
	lsl.w	#2,d0
	lea	34(a6,d0.w),a0
	move.l	a6,-(sp)
	move.l	4.w,a6
	addq.b	#1,295(a6)		| Forbid()
	move.l	(a0),d0
	jne	1f
	move.l	a1,(a0)
1:	jsr	-138(a6)		| Permit(), keeps the registers
	move.l	(sp)+,a6
	tst.l	d0
	rts
9:	lea	name(pc),a0		| no such unit: somebody else's
	move.l	a0,d0
	rts
| FreeMiscResource(d0 = unit)
free:	moveq	#4,d1
	cmp.l	d1,d0
	jcc	1f
	lsl.w	#2,d0
	clr.l	34(a6,d0.w)
1:	rts
	.even
end:
