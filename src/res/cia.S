| SPDX-License-Identifier: MPL-2.0
| ciaa.resource and ciab.resource for OpenKick: the interrupts of the two 8520s.
| Written from the NDK headers, the autodocs, the hardware manual and tests against the original (docs/resources.md).
|
| A chip has one interrupt register for its five causes, and reading it clears it. So the resource keeps two bytes: ABLE, the causes that are switched on,
| and WAITING, the causes that have come and were not served yet.
	.text
	moveq	#-1,d0			| not a program
	rts
romtag:	.word	0x4AFC
	.long	romtag, end
	.byte	0x01, 40, 8, 80		| COLDSTART, version, NT_RESOURCE, priority
	.long	tagname, id, init
tagname: .asciz	"cia.resource"
nameA:	.asciz	"ciaa.resource"
nameB:	.asciz	"ciab.resource"
id:	.asciz	"cia 40.100 (1.1.2027) OpenKick\r\n"
	.even
CHIP = 34				| the chip; the original has these at the same places
INTF = 38				| its bit in INTREQ
ABLE = 40
WAITING = 41
SERVER = 42				| struct Interrupt, in exec's chain
SLOTS = 64				| five times is_Data, is_Code, the struct Interrupt; the last is 0 when the cause is free
SYSBASE = 124				| the original keeps ExecBase here
SIZE = 136
ICR = 0xd00
IDNEST = 294
vectors: .word	-1, add-vectors, remove-vectors, able-vectors, set-vectors, -1
fields:	.word	0xE000, 8, 0x0800	| INITBYTE type
	.word	0xD000, 20, 40, 0xD000, 22, 100
	.word	0xC000, 24
	.long	id
	.word	0

init:	movem.l	d2-d3/a2-a3,-(sp)
	move.b	#3,0xBFE201		| the directions of the ports: ROM overlay and power light; the drives' and modems' lines out
	move.b	#0xFF,0xBFD100
	move.b	#0xFF,0xBFD300
	move.b	#0xC0,0xBFD200
	lea	0xBFE001,a3
	move.w	#0x0008,d2		| INTF_PORTS
	moveq	#3,d3
	lea	nameA(pc),a0
	jbsr	make
	lea	0xBFD000,a3
	move.w	#0x2000,d2		| INTF_EXTER
	moveq	#13,d3
	lea	nameB(pc),a0
	jbsr	make
	movem.l	(sp)+,d2-d3/a2-a3
	rts
make:	move.l	a0,-(sp)
	lea	vectors(pc),a0
	lea	fields(pc),a1
	sub.l	a2,a2
	move.l	#SIZE,d0
	moveq	#0,d1
	jsr	-84(a6)			| MakeLibrary()
	move.l	(sp)+,d1
	tst.l	d0
	jeq	1f
	move.l	d0,a2
	move.l	d1,10(a2)
	move.l	a3,CHIP(a2)
	move.l	a6,SYSBASE(a2)
	move.w	d2,INTF(a2)
	move.b	#0x7F,ICR(a3)		| nothing switched on; what has come stays: graphics.library counts on the alarm that has waited since power-on
	move.w	#0x0278,SERVER+8(a2)	| NT_INTERRUPT, priority 120
	move.l	d1,SERVER+10(a2)
	move.l	a2,SERVER+14(a2)
	lea	server(pc),a0
	move.l	a0,SERVER+18(a2)
	move.l	a2,a1
	jsr	-486(a6)		| AddResource()
	move.l	d3,d0
	lea	SERVER(a2),a1
	jsr	-168(a6)		| AddIntServer()
1:	rts

| The interrupt, a1 = the resource. Every cause that waits and is on: its code with a1 = is_Data, a5 = is_Code, a6 = ExecBase, 
| Once only: what the code asks for itself waits for the next interrupt (exec clears INTREQ after us). The original is the same; a loop here could be endless.
server:	movem.l	d2/a2-a3,-(sp)
	move.l	a1,a2
	move.l	CHIP(a2),a0
	move.w	sr,d0
	or.w	#0x0700,sr		| CIA-B's interrupts may ask about CIA-A
	move.b	ICR(a0),d1
	and.b	#0x1F,d1
	or.b	WAITING(a2),d1
	move.b	ABLE(a2),d2
	and.b	d1,d2
	eor.b	d2,d1
	move.b	d1,WAITING(a2)
	move.w	d0,sr
	tst.b	d2
	jeq	4f
	lea	SLOTS(a2),a3
2:	lsr.b	#1,d2
	jcc	3f
	move.l	8(a3),d0		| it may have been taken off the list a moment ago
	jeq	3f
	move.l	(a3),a1
	move.l	4(a3),a5
	move.l	4.w,a6
	jsr	(a5)
3:	lea	12(a3),a3
	tst.b	d2
	jne	2b
4:	movem.l	(sp)+,d2/a2-a3
	moveq	#0,d0			| the others in the chain may look, too
	rts

off:	move.w	#0x4000,0xDFF09A	| Disable()
	move.l	4.w,a0
	addq.b	#1,IDNEST(a0)
	rts
| a cause that is on and waits: ask for the interrupt. Then Enable(). Keeps d0
ask:	move.b	ABLE(a6),d1
	and.b	WAITING(a6),d1
	jeq	on
	move.w	INTF(a6),d1
	or.w	#0x8000,d1
	move.w	d1,0xDFF09C
on:	move.l	4.w,a0
	subq.b	#1,IDNEST(a0)
	jge	1f
	move.w	#0xC000,0xDFF09A
1:	tst.l	d0
	rts

| d0 = AddICRVector(d0 = cause, a1 = interrupt): 0, or who has it
add:	moveq	#5,d1
	and.l	#0xFFFF,d0
	cmp.w	d1,d0
	jcc	9f
	jbsr	off
	move.l	d2,-(sp)
	move.w	d0,d2
	mulu	#12,d0
	lea	SLOTS(a6,d0.w),a0
	move.l	8(a0),d0
	jne	1f
	move.l	14(a1),(a0)+
	move.l	18(a1),(a0)+
	move.l	a1,(a0)
	move.l	CHIP(a6),a0
	moveq	#0,d1
	bset	d2,d1
	or.b	d1,ABLE(a6)
	or.b	#0x80,d1
	move.b	d1,ICR(a0)
1:	move.l	(sp)+,d2
	jra	ask
9:	lea	SERVER(a6),a0		| there is no such cause: ours
	move.l	a0,d0
	rts
| RemICRVector(d0 = cause, a1 = interrupt)
remove:	moveq	#5,d1
	and.l	#0xFFFF,d0
	cmp.w	d1,d0
	jcc	9f
	jbsr	off
	moveq	#0,d1
	bset	d0,d1
	mulu	#12,d0
	clr.l	SLOTS+8(a6,d0.w)
	move.l	CHIP(a6),a0
	move.b	d1,ICR(a0)
	not.b	d1
	and.b	d1,ABLE(a6)
	jra	on
9:	rts
| d0 = AbleICR(d0 = mask, bit 7: switch on): what was on
able:	jbsr	off
	move.l	CHIP(a6),a0
	move.b	d0,d1
	moveq	#0,d0
	move.b	ABLE(a6),d0
	move.b	d1,ICR(a0)
	jpl	1f
	and.b	#0x1F,d1
	or.b	d1,ABLE(a6)
	jra	ask
1:	not.b	d1
	and.b	d1,ABLE(a6)
	jra	on
| d0 = SetICR(d0 = mask, bit 7: let it come): what waited
set:	jbsr	off
	move.l	CHIP(a6),a0
	move.b	d0,-(sp)
	move.b	ICR(a0),d1
	and.b	#0x1F,d1
	or.b	WAITING(a6),d1
	moveq	#0,d0
	move.b	d1,d0
	move.b	(sp)+,d1
	jpl	1f
	and.b	#0x1F,d1
	or.b	d0,d1
	jra	2f
1:	not.b	d1
	and.b	d0,d1
2:	move.b	d1,WAITING(a6)
	jra	ask
	.even
end:
