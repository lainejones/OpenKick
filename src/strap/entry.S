| SPDX-License-Identifier: MPL-2.0
| romboot, bootmenu and strap: ROMTags and the calls into boot code. The rest is in strap.c, menu.c and screen.c
	.text
	moveq	#-1,d0				| not a program
	rts
tag1:	.word	0x4AFC
	.long	tag1, 1f
	.byte	0x01, 40, 0, -40		| COLDSTART: before the boot menu, which shows the drives
	.long	name1, name1, _s_romboot
1:
tag3:	.word	0x4AFC
	.long	tag3, 1f
	.byte	0x01, 40, 0, -50
	.long	name3, name3, _s_menu
1:
tag2:	.word	0x4AFC
	.long	tag2, _s_end
	.byte	0x01, 40, 0, -60		| the last one: starts the system from a disk
	.long	name2, id2, _s_strap
name1:	.asciz	"romboot"
name2:	.asciz	"strap"
name3:	.asciz	"bootmenu"
id2:	.asciz	"strap 40.100 (1.1.2027) OpenKick\r\n"
	.even

| void s_point(code, configdev, node, expansion, exec): the boot code of a board. In a2 the node, in a0 the code, on the stack the ConfigDev: what 3.1 gives
	.globl	_s_point
_s_point:
	movem.l	d2-d7/a2-a6,-(sp)
	movem.l	48(sp),a0-a2/a5-a6		| code, ConfigDev, node, bases
	move.l	a1,-(sp)
	move.l	a2,a1
	move.l	a2,a3
	jsr	(a0)
	addq.l	#4,sp
	movem.l	(sp)+,d2-d7/a2-a6
	rts

| APTR s_block(block, request, expansion, exec): the boot block. d0 = 0: a0 is where to go on
	.globl	_s_block
_s_block:
	movem.l	d2-d7/a2-a6,-(sp)
	movem.l	48(sp),a0/a1/a5/a6
	jsr	12(a0)
	tst.l	d0
	beq	1f
	sub.l	a0,a0
1:	move.l	a0,d0
	movem.l	(sp)+,d2-d7/a2-a6
	rts

| void s_go(address, exec)
	.globl	_s_go
_s_go:	move.l	4(sp),a0
	move.l	8(sp),a6
	move.l	276(a6),a1			| ThisTask: all of its stack again
	move.l	62(a1),d0
	moveq	#-20,d1
	add.l	d1,d0
	move.l	d0,sp
	jmp	(a0)

| is it a 68060? Only there movec from PCR is an instruction. For a CPU of which exec says 68040; in supervisor mode, a5 is kept by Supervisor()
	.globl	_s_is060
_s_is060:
	movem.l	a5/a6,-(sp)
	move.l	4.w,a6
	lea	2f(pc),a5
	jsr	-30(a6)
	movem.l	(sp)+,a5/a6
	rts
2:	or.w	#0x700,sr
	.word	0x4e7a, 0x9801			| movec vbr,a1
	move.l	16(a1),a0			| illegal instruction
	lea	3f(pc),a5
	move.l	a5,16(a1)
	move.l	sp,a5
	moveq	#0,d0
	.word	0x4e7a, 0x1808			| movec pcr,d1
	moveq	#1,d0
3:	move.l	a5,sp
	move.l	a0,16(a1)
	rte

| void s_init(code, object, flags): a0 the object, d0 the flags (graphics/gfxnodes.h)
	.globl	_s_init
_s_init:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a1
	move.l	52(sp),a0
	move.l	56(sp),d0
	move.l	4.w,a6
	jsr	(a1)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
