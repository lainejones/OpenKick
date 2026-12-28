| SPDX-License-Identifier: MPL-2.0
| Just before strap: boot nodes of two boards that do not exist, priority 9 and 8, with a DiagArea in RAM. Their boot code tells its registers; the first gives back, the second stays. A test aid for strap
	.text
	moveq	#-1,d0
	rts
tag:	.word	0x4AFC
	.long	tag, end
	.byte	0x01, 1, 0, -56
	.long	name, name, init
name:	.asciz	"ok.bootpoint"
exp:	.asciz	"expansion.library"
	.even
init:	movem.l	d2-d7/a2-a6,-(sp)
	move.l	4.w,a6
	lea	exp(pc),a1
	moveq	#0,d0
	jsr	-552(a6)
	move.l	d0,a5
	move.l	#256,d0
	move.l	#0x10001,d1
	jsr	-198(a6)
	move.l	d0,a4				| 0 ConfigDev, 68 DiagArea and code, 128 the same for the second
	bsr	board
	moveq	#9,d0
	bsr	node
	lea	128(a4),a4
	bsr	board
	moveq	#8,d0
	bsr	node
	movem.l	(sp)+,d2-d7/a2-a6
	moveq	#0,d0
	rts
board:	lea	68(a4),a0
	move.l	a0,28(a4)			| cd_Rom.er_Reserved0c: the DiagArea
	move.l	#0x00e90000,32(a4)		| cd_BoardAddr
	move.b	#0xd1,16(a4)			| er_Type: with a ROM
	move.l	#0x90000040,(a0)+		| DAC_WORDWIDE, DAC_CONFIGTIME; size
	move.l	#0x0000000e,(a0)+		| no DiagPoint; BootPoint at 14
	clr.l	(a0)+
	clr.w	(a0)+
	move.w	#0x4ef9,(a0)+
	lea	told(pc),a1
	move.l	a1,(a0)
	rts
node:	lea	100(a4),a1			| BootNode 20 bytes
	move.b	#16,8(a1)
	move.b	d0,9(a1)
	move.l	a4,10(a1)
	lea	fake(pc),a0
	move.l	a0,16(a1)
	lea	74(a5),a0
	jmp	-270(a6)			| Enqueue
told:	movem.l	d0-d7/a0-a7,-(sp)
	move.l	4.w,a6
	moveq	#10,d0
	bsr	put
	move.l	sp,a2
	moveq	#20,d3
	bsr	dump
	lea	exp(pc),a1
	moveq	#0,d0
	jsr	-552(a6)
	move.l	d0,a0
	move.l	74(a0),a2
	moveq	#5,d3
	move.l	a0,a4
	bsr	dump
	lea	34(a4),a2
	moveq	#1,d3
	bsr	dump
	moveq	#10,d0
	bsr	put
	move.l	40(sp),a0			| a2
	movem.l	(sp)+,d0-d7/a0-a7
	addq.l	#1,0x3fc.w
	btst	#0,0x3ff.w
	beq	1f
	moveq	#0,d0
	rts
1:	move.l	4.w,a6
	lea	word(pc),a2
2:	move.b	(a2)+,d0
	beq	3f
	bsr	put
	bra	2b
3:	bra	3b
word:	.asciz	"{started sp of a board\n"
	.even
dump:	move.l	(a2)+,d4
	moveq	#7,d5
	moveq	#' ',d0
	bsr	put
3:	rol.l	#4,d4
	moveq	#15,d0
	and.w	d4,d0
	cmp.w	#10,d0
	blt	4f
	add.w	#39,d0
4:	add.w	#48,d0
	bsr	put
	dbf	d5,3b
	subq.w	#1,d3
	bne	dump
	rts
put:	movem.l	d0-d1/a0-a1,-(sp)
	jsr	-516(a6)
	movem.l	(sp)+,d0-d1/a0-a1
	rts
	.even
	.long	0,0
fake:	.long	0,0,0,0,0,600,10,0,0,-1
	.long	0
end:
