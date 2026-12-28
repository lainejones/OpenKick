/* SPDX-License-Identifier: MPL-2.0 */
/* The start of DiskSetup: no C library.  (libnix opens nothing for a program that defines DOSBase itself, and
   crashes before main().)  Takes the Workbench's message, calls main() and answers the message at the end. */
	.text
	.globl	_start
_start:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	4.w,a6
	suba.l	a1,a1
	jsr	-294(a6)		| FindTask
	move.l	d0,a3
	suba.l	a2,a2
	tst.l	172(a3)			| pr_CLI
	bne.s	1f
	lea	92(a3),a0		| pr_MsgPort
	jsr	-384(a6)		| WaitPort
	lea	92(a3),a0
	jsr	-372(a6)		| GetMsg
	move.l	d0,a2
	move.l	d0,_AmiPart_WBStartup
1:	jsr	_main
	move.l	d0,d2
	move.l	a2,d1
	beq.s	2f
	move.l	4.w,a6
	jsr	-132(a6)		| Forbid: the drawer must not be unloaded under us
	move.l	a2,a1
	jsr	-378(a6)		| ReplyMsg
2:	move.l	d2,d0
	movem.l	(sp)+,d2-d7/a2-a6
	rts
