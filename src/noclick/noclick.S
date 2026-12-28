| SPDX-License-Identifier: MPL-2.0
| openkick.noclick: empty floppy drives are quiet. trackdisk.device looks for a new disk by moving the heads; with TDPF_NOCLICK (V37, devices/trackdisk.h) it moves
| them against the stop, which is silent. Some old drives do not notice a new disk then: left mouse button at the start, or CLICK in the boot list, or leave
| this module out. Before strap, so that the "insert disk" picture is quiet, too. docs/resources.md
	.text
	moveq	#-1,d0			| not a program
	rts
romtag:	.word	0x4AFC
	.long	romtag, end
	.byte	0x01, 40, 0, -58	| COLDSTART, version, no type, priority: just before the boot (-60)
	.long	name, id, init
name:	.asciz	"openkick.noclick"
id:	.asciz	"openkick.noclick 40.1 (1.1.2027)\r\n"
device:	.asciz	"trackdisk.device"
	.even
init:	btst	#6,0xBFE001
	jeq	9f
	movem.l	d2/a2,-(sp)
	jsr	-666(a6)		| CreateMsgPort()
	move.l	d0,d2
	jeq	8f
	move.l	d0,a0
	moveq	#56,d0			| struct IOExtTD
	jsr	-654(a6)		| CreateIORequest()
	tst.l	d0
	jeq	7f
	move.l	d0,a2
	moveq	#3,d0
1:	move.l	d0,-(sp)
	lea	device(pc),a0
	move.l	a2,a1
	moveq	#1,d1			| other drives than 3.5", too
	jsr	-444(a6)		| OpenDevice()
	tst.l	d0
	jne	2f
	move.l	24(a2),a0		| io_Unit
	bset	#0,53(a0)		| tdu_PubFlags, TDPB_NOCLICK
	move.l	a2,a1
	jsr	-450(a6)		| CloseDevice()
2:	move.l	(sp)+,d0
	dbra	d0,1b
	move.l	a2,a0
	jsr	-660(a6)		| DeleteIORequest()
7:	move.l	d2,a0
	jsr	-672(a6)		| DeleteMsgPort()
8:	movem.l	(sp)+,d2/a2
9:	moveq	#0,d0
	rts
	.even
end:
