| SPDX-License-Identifier: MPL-2.0
| potgo.resource for OpenKick: who has which bits of the register POTGO.
| Written from the NDK headers, the autodocs and tests against the original (docs/resources.md).
	.text
	moveq	#-1,d0			| not a program
	rts
romtag:	.word	0x4AFC
	.long	romtag, end
	.byte	0x81, 40, 8, 100	| AUTOINIT and COLDSTART, version, NT_RESOURCE, priority
	.long	name, id, init
name:	.asciz	"potgo.resource"
id:	.asciz	"potgo 40.100 (1.1.2027) OpenKick\r\n"
	.even
init:	.long	42, vectors, fields, 0
SYSBASE = 34				| the original keeps ExecBase here, too
TAKEN = 38				| bits somebody has
VALUE = 40				| what was written last
vectors: .word	-1, alloc-vectors, free-vectors, write-vectors, -1
fields:	.word	0xE000, 8, 0x0800	| INITBYTE type
	.word	0xC000, 10
	.long	name
	.word	0xE000, 14, 0x0600	| LIBF_CHANGED, LIBF_SUMUSED
	.word	0xD000, 20, 40, 0xD000, 22, 100
	.word	0xC000, 24
	.long	id
	.word	0

| the three may be called in interrupts, so each keeps them out for a moment
off:	move.l	4.w,a0
	move.l	a0,SYSBASE(a6)
	move.w	#0x4000,0xDFF09A	| Disable()
	addq.b	#1,294(a0)
	rts
on:	subq.b	#1,294(a0)		| Enable()
	jge	1f
	move.w	#0xC000,0xDFF09A
1:	rts

| d0 = AllocPotBits(d0): those of the wanted bits that were free
alloc:	jbsr	off
	move.w	TAKEN(a6),d1
	not.w	d1
	and.w	d1,d0
	and.l	#0xFF01,d0		| there are no others
	or.w	d0,TAKEN(a6)
	jra	on
| FreePotBits(d0)
free:	jbsr	off
	not.w	d0
	and.w	d0,TAKEN(a6)
	jra	on
| WritePotgo(d0 = word, d1 = mask)
write:	jbsr	off
	and.w	d1,d0
	not.w	d1
	and.w	VALUE(a6),d1
	or.w	d1,d0
	move.w	d0,0xDFF034
	and.w	#0xFFFE,d0		| START is an order, not a state
	move.w	d0,VALUE(a6)
	jra	on
	.even
end:
