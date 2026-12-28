| SPDX-License-Identifier: MPL-2.0
| logput.S - for hangs at the start of an image SoftKick loaded (docs/softkick.md, "When it stops"): exec's RawPutChar goes to SoftKick's log
| in chip RAM, which a keyboard reset leaves alone. `SoftKick LOG' shows it afterwards. Not part of a normal ROM.
| First module (120, before expansion.library): the redirection. Second (61, after graphics.library): 50 times a second the running task, its state and the top of
| the supervisor stack go to the end of the log: where it was when it stopped.
| okrom.py build ... --add openkick.logput=out/logput.mod --add openkick.trace=out/trace.mod
	.text
	moveq	#-1,d0
	rts
tagone:	.word	0x4AFC
	.long	tagone, endone
	.byte	0x01, 1, 0, 120
	.long	nameone, nameone, initone
nameone:	.asciz	"ok.logput"
	.even
initone:	movem.l	a2/a6,-(sp)
	move.l	4.w,a6
	bsr	find
	beq.s	9f
	lea	put(pc),a0
	move.l	a0,d0
	move.l	a6,a1
	move.w	#0xFDFC,a0
	jsr	-420(a6)			| SetFunction
9:	movem.l	(sp)+,a2/a6
	moveq	#0,d0
	rts
put:	movem.l	d0-d2/a0-a1,-(sp)
	move.l	d0,d2
	bsr	find
	beq.s	9f
	move.l	d0,a0
	move.l	4(a0),d1			| how many are in it
	cmp.l	#0x6F0,d1
	bcc.s	9f
	move.b	d2,8(a0,d1.l)
	addq.l	#1,4(a0)
9:	movem.l	(sp)+,d0-d2/a0-a1
	rts

| d0 = the log, or 0 (and Z). Trashes a0, d1
find:	move.l	#0x17E800,d0			| a 68030: here, quickly
	move.l	d0,a0
	cmp.l	#0x4F4B4C47,(a0)
	beq.s	3f
	lea	0xF80000,a0
	move.w	#0x3FFF,d1
1:	cmp.w	#0x4EF9,(a0)+
	bne.s	2f
	cmp.l	#0x4F4B534B,4(a0)		| "OKSK"
	bne.s	2f
	move.l	(a0),d0				| the restart code: 4 behind the start of the page
	add.l	#0x7FC,d0
3:	tst.l	d0
	rts
2:	dbf	d1,1b
	moveq	#0,d0
	rts
endone:
| a mark after expansion.library: boards and memory are there
tagthree:	.word	0x4AFC
	.long	tagthree, endthree
	.byte	0x01, 1, 0, 109
	.long	namethree, namethree, initthree
namethree:	.asciz	"ok.mark"
	.even
initthree:	bsr	find
	beq.s	9f
	move.l	d0,a0
	move.l	4(a0),d1
	move.b	#'E',8(a0,d1.l)
	addq.l	#1,4(a0)
9:	moveq	#0,d0
	rts
endthree:
tagtwo:	.word	0x4AFC
	.long	tagtwo, endtwo
	.byte	0x01, 1, 0, 61
	.long	nametwo, nametwo, inittwo
nametwo:	.asciz	"ok.where"
	.even
inittwo:	movem.l	a2/a6,-(sp)
	move.l	4.w,a6
	bsr	find
	beq.s	9f
	move.l	d0,a2
	moveq	#22,d0
	move.l	#0x10001,d1
	jsr	-198(a6)			| AllocMem
	tst.l	d0
	beq.s	9f
	move.l	d0,a1
	move.b	#2,8(a1)			| NT_INTERRUPT
	move.b	#-60,9(a1)
	lea	nametwo(pc),a0
	move.l	a0,10(a1)
	lea	0x700(a2),a2
	move.l	a2,14(a1)
	lea	tick(pc),a0
	move.l	a0,18(a1)
	moveq	#5,d0				| INTB_VERTB
	jsr	-168(a6)			| AddIntServer
9:	movem.l	(sp)+,a2/a6
	moveq	#0,d0
	rts
| a1 = where: count, task, its name (16), state and nest counts, usp, then 48 longs of the supervisor stack
tick:	move.l	a2,-(sp)
	move.l	4.w,a0
	addq.l	#1,(a1)+
	move.l	276(a0),d0			| ThisTask
	move.l	d0,(a1)+
	beq.s	1f
	move.l	d0,a2
	move.l	10(a2),a2
	move.l	(a2)+,(a1)
	move.l	(a2)+,4(a1)
	move.l	(a2)+,8(a1)
	move.l	(a2)+,12(a1)
1:	lea	16(a1),a1
	move.l	294(a0),(a1)+			| IDNestCnt, TDNestCnt, AttnFlags
	move	usp,a2
	move.l	a2,(a1)+
	lea	4(sp),a2
	moveq	#47,d0
2:	move.l	(a2)+,(a1)+
	dbf	d0,2b
	move.l	(sp)+,a2
	lea	0xDFF000,a0
	moveq	#0,d0
	rts
endtwo:
