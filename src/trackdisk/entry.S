| SPDX-License-Identifier: MPL-2.0
| trackdisk.device for OpenKick: ROMTag, vectors and the interrupts; the rest is in trackdisk.c.
	.text
	moveq	#-1,d0			| not a program
	rts
romtag:	.word	0x4AFC
	.long	romtag, _k_end
	.byte	0x81, 40, 3, 20		| AUTOINIT and COLDSTART, version, NT_DEVICE, priority
	.long	_td_name, _td_id, init
	.globl	_td_name
	.globl	_td_id
_td_name: .asciz "trackdisk.device"
_td_id:	.asciz	"trackdisk 40.100 (1.1.2027) OpenKick\r\n"
	.even
init:	.long	DEVSIZE, vectors, 0, _td_init
vectors: .long	_td_open, _td_close, null, null, _td_begin, null, -1	| AbortIO does nothing, as in 3.1
null:	moveq	#0,d0
	rts

| the disk controller is done; a1 = the unit's task
	.globl	_td_block
	.globl	_td_index
	.globl	_td_none
_td_block:
	move.w	#0x4000,0xDFF024	| DSKLEN
	move.w	#0x0002,0xDFF09A	| INTENA
	move.l	#0x400,d0
	move.l	4.w,a6
	jmp	-324(a6)		| Signal()
| the index hole; a1 = the word for DSKLEN, 0: nothing to start
_td_index:
	move.w	(a1),d0
	jeq	_td_none
	clr.w	(a1)
	move.w	d0,0xDFF024
	move.w	d0,0xDFF024
_td_none:
	moveq	#0,d0
	rts

| the unit's task starts here, with the unit on its stack
	.globl	_td_start
	.globl	_td_task
_td_start:
	move.l	4(sp),-(sp)
	jbsr	_td_task
