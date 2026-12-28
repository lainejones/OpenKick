| SPDX-License-Identifier: MPL-2.0
| start of shprobe: no startup code of any compiler in between
	.text
	.globl _start
_start:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	a0,-(sp)
	move.l	d0,-(sp)
	move.l	4.w,a6
	move.l	a6,_SysBase
	lea	name,a1
	moveq	#36,d0
	jsr	-552(a6)
	move.l	d0,_DOSBase
	jsr	_probe
	addq.l	#8,sp
	move.l	d0,-(sp)
	move.l	4.w,a6
	move.l	_DOSBase,a1
	jsr	-414(a6)
	move.l	(sp)+,d0
	movem.l	(sp)+,d2-d7/a2-a6
	rts
name:	.asciz	"dos.library"
	.even
	.globl _strlen
_strlen:
	move.l	4(sp),a0
	moveq	#-1,d0
1:	addq.l	#1,d0
	tst.b	(a0)+
	jne	1b
	rts
	.data
	.globl _SysBase, _DOSBase
_SysBase:	.long 0
_DOSBase:	.long 0
