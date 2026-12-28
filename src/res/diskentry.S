| SPDX-License-Identifier: MPL-2.0
| disk.resource for OpenKick: ROMTag, vectors and the three interrupts; the rest is in disk.c.
	.text
	moveq	#-1,d0			| not a program
	rts
romtag:	.word	0x4AFC
	.long	romtag, _k_end
	.byte	0x81, 40, 8, 70		| AUTOINIT and COLDSTART, version, NT_RESOURCE, priority: after cia.resource
	.long	_d_name, _d_id, init
	.globl	_d_name
	.globl	_d_id
_d_name: .asciz	"disk.resource"
_d_id:	.asciz	"disk 40.100 (1.1.2027) OpenKick\r\n"
	.even
init:	.long	148, vectors, 0, _d_init
vectors: .long	alloc, free, get, give, getid, readid, -1
| trackdisk.device counts on d1, a0 and a1 being as before
	.macro	call name
	movem.l	d1/a0-a1,-(sp)
	jbsr	\name
	movem.l	(sp)+,d1/a0-a1
	tst.l	d0
	rts
	.endm
alloc:	call	_d_alloc
free:	call	_d_free
get:	call	_d_get
give:	call	_d_give
getid:	call	_d_getid
readid:	call	_d_readid

| the interrupts of the one who has the disk; a1 = the resource. What exec gives (d1, a0 = the custom chips, a6) goes on to him
	.globl	_d_block
	.globl	_d_sync
	.globl	_d_index
_d_block:
	move.w	#0x0002,0xDFF09C
	move.l	34(a1),a1		| dr_Current, -1 before the first
	cmp.w	#-1,a1
	jeq	2f
	movem.l	20+14(a1),a1/a5		| dru_DiscBlock.is_Data, is_Code
	jmp	(a5)
_d_sync:
	move.w	#0x1000,0xDFF09C
	move.l	34(a1),a1
	cmp.w	#-1,a1
	jeq	2f
	movem.l	42+14(a1),a1/a5
	jmp	(a5)
_d_index:
	move.l	34(a1),a1
	cmp.w	#-1,a1
	jeq	2f
	movem.l	64+14(a1),a1/a5
	jmp	(a5)
2:	rts
