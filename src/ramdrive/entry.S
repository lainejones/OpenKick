| SPDX-License-Identifier: MPL-2.0
| ramdrive.device: ROMTag, vectors, and the piece of code that lives in the unit's own memory over a reset. The rest is in ramdrive.c.
	.text
	moveq	#-1,d0				| not a program
	rts
romtag:	.word	0x4AFC
	.long	romtag, _d_end
	.byte	0x81, 40, 3, 25			| AUTOINIT and COLDSTART, version, NT_DEVICE, priority
	.long	_d_name, _d_id, init
	.globl	_d_name, _d_id
_d_name: .asciz	"ramdrive.device"
_d_id:	.asciz	"ramdrive 40.100 (1.1.2027) OpenKick\r\n"
	.globl	_d_expname, _d_dosname
_d_expname: .asciz "expansion.library"
_d_dosname: .asciz "dos.library"
	.even
init:	.long	DEVSIZE, vectors, 0, setup
vectors: .long	open, close, null, null, begin, null, kill0, kill, -1
DEVSIZE	= 96

	.globl	_d_null
_d_null:
null:	moveq	#0,d0
	rts
setup:	move.l	d0,-(sp)
	jsr	_d_init
	move.l	(sp)+,d0
	rts
open:	move.l	a6,-(sp)
	move.l	a1,-(sp)
	move.l	d0,-(sp)
	jsr	_d_open
	lea	12(sp),sp
	rts
close:	move.l	a6,-(sp)
	move.l	a1,-(sp)
	jsr	_d_close
	addq.l	#8,sp
	moveq	#0,d0
	rts
begin:	move.l	a6,-(sp)
	move.l	a1,-(sp)
	jsr	_d_begin
	addq.l	#8,sp
	rts
kill0:	moveq	#0,d0
kill:	move.l	a6,-(sp)
	move.l	d0,-(sp)
	jsr	_d_kill
	addq.l	#8,sp
	rts

| copied into the unit's memory (struct Unit, code). exec calls it after a reset, whatever Kickstart runs then: it looks for our driver and does nothing without it
	.globl	_d_stub, _d_stubend
_d_stub:
	move.l	a6,-(sp)
	move.l	4.w,a6
	lea	350(a6),a0			| DeviceList
	lea	8f(pc),a1
	jsr	-276(a6)			| FindName
	tst.l	d0
	beq	1f
	move.l	d0,a0
	cmp.l	#0x4f4b5244,36(a0)		| OKRD, struct Dev
	bne	1f
	move.l	40(a0),a1
	pea	_d_stub(pc)
	move.l	a0,-(sp)
	jsr	(a1)
	addq.l	#8,sp
1:	move.l	(sp)+,a6
	moveq	#0,d0
	rts
8:	.asciz	"ramdrive.device"
	.even
_d_stubend:
