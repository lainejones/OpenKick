| SPDX-License-Identifier: MPL-2.0
| carddisk.device: ROMTag and vectors. The rest is in carddisk.c, docs/card.md
	.text
	moveq	#-1,d0				| not a program
	rts
romtag:	.word	0x4AFC
	.long	romtag, _k_end
	.byte	0x81, 40, 3, 15			| AUTOINIT and COLDSTART, version, NT_DEVICE, priority
	.long	_k_name, id, init
	.globl	_k_name
_k_name: .asciz	"carddisk.device"
id:	.asciz	"carddisk 40.100 (1.1.2027) OpenKick\r\n"
	.even
init:	.long	BASESIZE, vectors, 0, _k_init
vectors: .long	_k_open, _k_close, null, null, _k_begin, _k_abort, -1
BASESIZE = 1400					| struct Base in carddisk.c, with its task's stack
null:	moveq	#0,d0
	rts

	.globl	_k_in, _k_out, _k_changed, _k_tasks
| card.resource's calls, a1 = base: a card for us, it has gone, its pins have changed (d0 back: dealt with)
_k_in:	move.l	a1,-(sp)
	jsr	_k_inserted
	addq.l	#4,sp
	rts
_k_out:	move.l	a1,-(sp)
	jsr	_k_removed
	addq.l	#4,sp
_k_changed:
	rts
_k_tasks:					| the task starts: its base is in tc_UserData
	move.l	4.w,a0
	move.l	276(a0),a0
	move.l	88(a0),a6
	jmp	_k_task
