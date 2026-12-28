| SPDX-License-Identifier: MPL-2.0
| Just before strap: every node of expansion's MountList in full on the debug port: BootNode, DeviceNode, FileSysStartupMsg, environment. A test aid
	.text
	moveq	#-1,d0
	rts
tag:	.word	0x4AFC
	.long	tag, end
	.byte	0x01, 1, 0, -57
	.long	name, name, init
name:	.asciz	"ok.bootnode"
exp:	.asciz	"expansion.library"
	.even
init:	movem.l	d2-d7/a2-a6,-(sp)
	move.l	4.w,a6
	lea	exp(pc),a1
	moveq	#0,d0
	jsr	-552(a6)
	move.l	d0,a5
	move.l	74(a5),a3
1:	tst.l	(a3)
	beq	9f
	moveq	#10,d0
	bsr	put
	move.l	a3,a2
	moveq	#5,d3
	bsr	dump
	move.l	16(a3),d0
	beq	8f
	move.l	d0,a2
	moveq	#11,d3
	bsr	dump
	move.l	16(a3),a0
	move.l	28(a0),d0
	cmp.l	#0x400,d0
	bls	8f
	lsl.l	#2,d0
	move.l	d0,a2
	move.l	d0,a4
	moveq	#4,d3
	bsr	dump
	move.l	8(a4),d0
	lsl.l	#2,d0
	move.l	d0,a2
	moveq	#20,d3
	bsr	dump
8:	move.l	(a3),a3
	bra	1b
9:	moveq	#10,d0
	bsr	put
	movem.l	(sp)+,d2-d7/a2-a6
	moveq	#0,d0
	rts
dump:	moveq	#'/',d0
	bsr	put
2:	move.l	(a2)+,d4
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
	bne	2b
	rts
put:	movem.l	d0-d1/a0-a1,-(sp)
	jsr	-516(a6)
	movem.l	(sp)+,d0-d1/a0-a1
	rts
end:
