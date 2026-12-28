| SPDX-License-Identifier: MPL-2.0
| openkick.diskretry: the TF4060's IDE driver (ehide.device, in the card's firmware) sometimes misses the disk after
| a warm start. Then there is nothing to boot from, and the machine waits at the insert-disk picture until
| somebody switches it off. This module runs just before strap: driver there, but no partition on it ->
| restart, at most RETRIES times in a row. See docs/diskretry.md.
| Left mouse button held: does nothing. What it does is told on exec's debug serial port.

RETRIES	= 4
CELL	= 16				| "OKdr", tries: in the middle of chip memory, which a reset leaves alone
					| (exec clears the low vectors; tried). AllocAbs says that it is free.
WAITS	= 2				| looks at the driver before the restart, 0.5 s apart (for the log)

	.text
	moveq	#-1,d0				| not a program
	rts

tag:	.word	0x4AFC
	.long	tag, end
	.byte	0x01, 40, 0, -59		| RTF_COLDSTART, version, NT_UNKNOWN, after everything but strap (-60)
	.long	name, id, init
name:	.asciz	"openkick.diskretry"
id:	.asciz	"openkick.diskretry 40.2 (1.1.2027)\r\n"
#ifdef TEST
drv:	.asciz	"gameport.device"		| always there and never has a partition
#else
drv:	.asciz	"ehide.device"
#endif
exp:	.asciz	"expansion.library"
t1:	.asciz	"OpenKick: no disk on "
t2:	.asciz	", open:"
t3:	.asciz	"\nOpenKick: restart "
t4:	.asciz	"\nOpenKick: giving up\n"
	.even

init:	movem.l	d2-d5/a2-a6,-(sp)
	move.l	4.w,a6
	btst	#6,0xBFE001
	beq	out
	lea	350(a6),a0			| DeviceList
	lea	drv(pc),a1
	jsr	-132(a6)			| Forbid
	jsr	-276(a6)			| FindName
	move.l	d0,d4
	jsr	-138(a6)			| Permit
	tst.l	d4
	beq	out

	lea	exp(pc),a1
	moveq	#0,d0
	jsr	-552(a6)			| OpenLibrary
	tst.l	d0
	beq	out
	move.l	d0,a5
	moveq	#0,d5				| set: a partition on the driver
	jsr	-132(a6)
	move.l	74(a5),a3			| MountList
1:	tst.l	(a3)
	beq.s	3f
	move.l	16(a3),d0			| bn_DeviceNode
	beq.s	2f
	move.l	d0,a0
	move.l	28(a0),d0			| dn_Startup
	cmp.l	#0x400,d0
	bls.s	2f				| a number, not a FileSysStartupMsg
	lsl.l	#2,d0
	move.l	d0,a0
	move.l	4(a0),d0			| fssm_Device
	lsl.l	#2,d0
	beq.s	2f
	move.l	d0,a0
	addq.l	#1,a0				| past the length
	lea	drv(pc),a1
4:	move.b	(a1)+,d0
	beq.s	5f				| the whole name is the same
	cmp.b	(a0)+,d0
	beq.s	4b
	bra.s	2f
5:	moveq	#1,d5
2:	move.l	(a3),a3
	bra.s	1b
3:	jsr	-138(a6)
	move.l	a5,a1
	jsr	-414(a6)			| CloseLibrary
	move.l	62(a6),d0			| MaxLocMem
	lsr.l	#1,d0
	add.l	#0x1000,d0
	and.w	#0xFFF0,d0
	move.l	d0,a1
	moveq	#CELL,d0
	jsr	-204(a6)			| AllocAbs
	move.l	d0,a4
	tst.l	d0
	beq	out				| nowhere to count: no restarts
	tst.l	d5
	beq.s	nodisk
	clr.l	(a4)
	bra	done

nodisk:	lea	t1(pc),a2
	bsr	puts
	lea	drv(pc),a2
	bsr	puts
	lea	t2(pc),a2
	bsr	puts
	lea	-84(sp),sp			| struct MsgPort (34), struct IOStdReq at 36 (48)
	move.l	sp,a0
	moveq	#20,d0
1:	clr.l	(a0)+
	dbra	d0,1b
	sub.l	a1,a1
	jsr	-294(a6)			| FindTask
	move.b	#4,8(sp)			| NT_MSGPORT
	move.b	#4,15(sp)			| SIGB_SINGLE
	move.l	d0,16(sp)
	lea	20(sp),a0
	move.l	a0,8(a0)
	addq.l	#4,a0
	move.l	a0,-4(a0)
	move.b	#5,36+8(sp)			| NT_MESSAGE
	move.l	sp,36+14(sp)
	move.w	#48,36+18(sp)
	moveq	#WAITS-1,d3
2:	moveq	#' ',d0
	bsr	put
	lea	drv(pc),a0
	lea	36(sp),a1
	moveq	#0,d0
	moveq	#0,d1
	jsr	-444(a6)			| OpenDevice
	move.b	d0,d2
	bne.s	3f
	lea	36(sp),a1
	jsr	-450(a6)			| CloseDevice
3:	moveq	#0,d0				| the error as two hex digits, 00 = the unit opens now
	move.b	d2,d0
	lsr.b	#4,d0
	bsr	hex
	moveq	#15,d0
	and.b	d2,d0
	bsr	hex
	tst.b	d2
	beq.s	5f
	move.l	#350000,d1			| CIA reads: about half a second
4:	tst.b	0xBFE001
	subq.l	#1,d1
	bne.s	4b
	dbra	d3,2b
5:	lea	84(sp),sp

	cmp.l	#0x4F4B6472,(a4)		| "OKdr"
	beq.s	6f
	move.l	#0x4F4B6472,(a4)
	clr.l	4(a4)
6:	cmp.l	#RETRIES,4(a4)
	bhs.s	giveup
	addq.l	#1,4(a4)
	lea	t3(pc),a2
	bsr.s	puts
	move.l	4(a4),d0
	bsr.s	hex
	moveq	#10,d0
	bsr.s	put
	jsr	-636(a6)			| CacheClearU
	jsr	-726(a6)			| ColdReboot, does not come back

giveup:	clr.l	(a4)
	lea	t4(pc),a2
	bsr.s	puts
done:	move.l	a4,a1
	moveq	#CELL,d0
	jsr	-210(a6)			| FreeMem
out:	movem.l	(sp)+,d2-d5/a2-a6
	moveq	#0,d0
	rts

hex:	add.b	#'0',d0
	cmp.b	#'9',d0
	bls.s	put
	addq.b	#7,d0
put:	jmp	-516(a6)			| RawPutChar

puts:	moveq	#0,d0
	move.b	(a2)+,d0
	beq.s	1f
	bsr.s	put
	bra.s	puts
1:	rts
end:
