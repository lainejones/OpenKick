| SPDX-License-Identifier: MPL-2.0
| idecycle (pri -58, before diskretry): restarts LIMIT times without booting. Per start "{N nnnn ok}"; if ehide.device has no partition: "{N nnnn MISS}" and the drive's registers
| as found, with the master selected, after a write of 55 AA, 1 s later, after a soft reset. Then restart. After LIMIT starts it boots. Left mouse button: boots.
CELL	= 16
	.text
	moveq	#-1,d0
	rts
tag:	.word	0x4AFC
	.long	tag, end
	.byte	0x01, 1, 0, -58
	.long	name, name, init
name:	.asciz	"ok.idecycle"
drv:	.asciz	"ehide.device"
exp:	.asciz	"expansion.library"
tok:	.asciz	" ok}\n"
tms:	.asciz	" MISS}\n"
	.even
init:	movem.l	d2-d7/a2-a6,-(sp)
	move.l	4.w,a6
	btst	#6,0xBFE001
	beq	out
	lea	exp(pc),a1
	moveq	#0,d0
	jsr	-552(a6)
	tst.l	d0
	beq	out
	move.l	d0,a5
	moveq	#0,d5
	jsr	-132(a6)
	move.l	74(a5),a3
1:	tst.l	(a3)
	beq.s	3f
	move.l	16(a3),d0
	beq.s	2f
	move.l	d0,a0
	move.l	28(a0),d0
	cmp.l	#0x400,d0
	bls.s	2f
	lsl.l	#2,d0
	move.l	d0,a0
	move.l	4(a0),d0
	lsl.l	#2,d0
	beq.s	2f
	move.l	d0,a0
	addq.l	#1,a0
	lea	drv(pc),a1
4:	move.b	(a1)+,d0
	beq.s	5f
	cmp.b	(a0)+,d0
	beq.s	4b
	bra.s	2f
5:	moveq	#1,d5
2:	move.l	(a3),a3
	bra.s	1b
3:	jsr	-138(a6)
	move.l	62(a6),d0
	lsr.l	#1,d0
	add.l	#0x4000,d0
	and.w	#0xFFF0,d0
	move.l	d0,a1
	moveq	#CELL,d0
	jsr	-204(a6)			| AllocAbs
	move.l	d0,a4
	tst.l	d0
	beq	out
	cmp.l	#0x49446379,(a4)
	beq.s	1f
	move.l	#0x49446379,(a4)
	clr.l	4(a4)
1:	cmp.l	#LIMIT,4(a4)
	bhs	free
	addq.l	#1,4(a4)
	moveq	#'{',d0
	bsr	put
	moveq	#'N',d0
	bsr	put
	moveq	#' ',d0
	bsr	put
	move.b	6(a4),d2
	bsr	hexb
	move.b	7(a4),d2
	bsr	hexb
	lea	tok(pc),a2
	tst.l	d5
	bne	9f
	lea	tms(pc),a2
	bsr	puts
	lea	0xE94000,a3
	moveq	#'0',d6				| as found
	bsr	regs
	move.b	#0xA0,0x18(a3)
	bsr	pause
	moveq	#'1',d6				| master selected
	bsr	regs
	move.b	#0x55,0x10(a3)
	move.b	#0xAA,0x14(a3)
	moveq	#'2',d6				| CL CH should be 55 AA
	bsr	regs
	moveq	#9,d7
1:	bsr	pause
	dbra	d7,1b
	moveq	#'3',d6				| later
	bsr	regs
	move.b	#0xB0,0x18(a3)
	bsr	pause
	moveq	#'4',d6				| slave selected
	bsr	regs
	move.b	#0xA0,0x18(a3)
	move.b	#0x06,0x1018(a3)		| soft reset
	bsr	pause
	move.b	#0x02,0x1018(a3)
	moveq	#'5',d6				| just after
	bsr	regs
	moveq	#19,d7
1:	bsr	pause
	dbra	d7,1b
	moveq	#'6',d6				| 2 s after
	bsr	regs
#ifdef PASS
	bra	out				| leave the restart to openkick.diskretry
#endif
	bra.s	8f
9:	bsr	puts
8:	jsr	-636(a6)
	jsr	-726(a6)			| ColdReboot
free:	move.l	a4,a1
	moveq	#CELL,d0
	jsr	-210(a6)
out:	movem.l	(sp)+,d2-d7/a2-a6
	moveq	#0,d0
	rts
pause:	move.l	#70000,d1			| about 0.1 s
1:	tst.b	0xBFE001
	subq.l	#1,d1
	bne.s	1b
	rts
regs:	moveq	#'{',d0				| {M0 ER SC SN CL CH DH ST alt}
	bsr.s	put
	moveq	#'M',d0
	bsr.s	put
	move.b	d6,d0
	bsr.s	put
	move.l	a3,a2
	moveq	#6,d3
1:	addq.l	#4,a2
	bsr.s	byte
	dbra	d3,1b
	lea	0x1018(a3),a2
	bsr.s	byte
	moveq	#'}',d0
	bsr.s	put
	moveq	#10,d0
	bra.s	put
byte:	moveq	#' ',d0
	bsr.s	put
	move.b	(a2),d2
hexb:	moveq	#0,d0
	move.b	d2,d0
	lsr.b	#4,d0
	bsr.s	hex
	moveq	#15,d0
	and.b	d2,d0
hex:	add.b	#'0',d0
	cmp.b	#'9',d0
	bls.s	put
	addq.b	#7,d0
put:	jmp	-516(a6)
puts:	moveq	#0,d0
	move.b	(a2)+,d0
	beq.s	1f
	bsr.s	put
	bra.s	puts
1:	rts
end:
