| SPDX-License-Identifier: MPL-2.0
| card.resource: ROMTag, vectors, interrupts. The rest is in card.c, docs/card.md
	.text
	moveq	#-1,d0				| not a program
	rts
romtag:	.word	0x4AFC
	.long	romtag, _k_end
	.byte	0x81, 40, 8, 48			| AUTOINIT and COLDSTART, version, NT_RESOURCE, priority
	.long	_r_name, id, init
	.globl	_r_name
_r_name: .asciz	"card.resource"
id:	.asciz	"cardres 40.100 (1.1.2027) OpenKick\r\n"
	.even
init:	.long	BASESIZE, vectors, 0, _r_init
vectors: .long	_r_own, _r_release, _r_map, _r_begin, _r_begin, _r_status, _r_resetremove, _r_misc, _r_speed, _r_voltage
	.long	_r_reset, _r_tuple, _r_device, _r_xip, _r_force, _r_count, null, null, null, null, -1
BASESIZE = 1840					| struct Base in card.c, with its task's stack
null:	moveq	#0,d0
	rts

	.globl	_r_server, _r_call, _r_tasks
| interrupt server for both levels: a1 = base. Others look for themselves, so always "not mine"
_r_server:
	movem.l	d2/a2/a6,-(sp)
	move.l	a1,a6
	jsr	_r_interrupt
	movem.l	(sp)+,d2/a2/a6
	moveq	#0,d0
	rts
| ULONG r_call(struct Interrupt *, ULONG d0): somebody's function, as exec calls interrupts: a1 = data, a5 = code, a6 = exec
_r_call:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	11*4+4(sp),a0
	move.l	11*4+8(sp),d0
	move.l	14(a0),a1
	move.l	18(a0),a5
	move.l	4.w,a6
	jsr	(a5)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
_r_tasks:					| the task starts: its base is in tc_UserData
	move.l	4.w,a0
	move.l	276(a0),a0
	move.l	88(a0),a6
	jmp	_r_task
