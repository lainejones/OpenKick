| SPDX-License-Identifier: MPL-2.0
| Just before strap (-60): what there is to boot from, on exec's debug serial port (RawPutChar; the A4000's
| TF4060 sends that to its Pi, /run/a314d/serial.log). A test aid, not part of a normal ROM:
| okrom.py build ... --add openkick.bootlist=out/bootlist.mod
| {dev: every exec device} {boot: DH0=ehide.device ...}: the nodes in expansion's MountList.

	.text
	moveq	#-1,d0
	rts

tag:	.word	0x4AFC
	.long	tag, end
	.byte	0x01, 1, 0, -58
	.long	name, name, init
name:	.asciz	"ok.bootlist"
exp:	.asciz	"expansion.library"
s1:	.asciz	"{dev:"
s2:	.asciz	"}\n{boot:"
s3:	.asciz	"}\n"
	.even

init:	movem.l	d2-d3/a2-a3/a5-a6,-(sp)
	move.l	4.w,a6
	jsr	-132(a6)			| Forbid
	lea	s1(pc),a2
	bsr	puts
	move.l	350(a6),a3			| DeviceList
1:	tst.l	(a3)
	beq.s	2f
	bsr	space
	move.l	10(a3),a2			| ln_Name
	bsr	puts
	move.l	(a3),a3
	bra.s	1b
2:	lea	s2(pc),a2
	bsr	puts
	lea	exp(pc),a1
	moveq	#0,d0
	jsr	-552(a6)			| OpenLibrary
	tst.l	d0
	beq.s	5f
	move.l	d0,a5
	move.l	74(a5),a3			| MountList
3:	tst.l	(a3)
	beq.s	4f
	bsr	space
	move.l	16(a3),d0			| bn_DeviceNode
	beq.s	31f
	move.l	d0,a2
	move.l	28(a2),d3			| dn_Startup
	move.l	40(a2),d0			| dn_Name
	bsr	bstr
	cmp.l	#0x400,d3
	bls.s	31f				| a unit number, not a FileSysStartupMsg
	moveq	#'=',d0
	bsr	put
	lsl.l	#2,d3
	move.l	d3,a2
	move.l	4(a2),d0			| fssm_Device
	bsr	bstr
31:	move.l	(a3),a3
	bra.s	3b
4:	move.l	a5,a1
	jsr	-414(a6)			| CloseLibrary
5:	lea	s3(pc),a2
	bsr	puts
	jsr	-138(a6)			| Permit
	movem.l	(sp)+,d2-d3/a2-a3/a5-a6
	moveq	#0,d0
	rts

space:	moveq	#' ',d0
put:	jmp	-516(a6)			| RawPutChar

puts:	move.l	a2,d0
	beq.s	9f
1:	moveq	#0,d0
	move.b	(a2)+,d0
	beq.s	9f
	bsr.s	put
	bra.s	1b
9:	rts

| d0 = BPTR to a BCPL string
bstr:	lsl.l	#2,d0
	beq.s	9b
	move.l	d0,a2
	moveq	#0,d2
	move.b	(a2)+,d2
	bra.s	2f
1:	moveq	#0,d0
	move.b	(a2)+,d0
	beq.s	2f
	bsr.s	put
2:	dbra	d2,1b
	rts
end:
