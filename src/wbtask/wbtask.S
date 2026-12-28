| SPDX-License-Identifier: MPL-2.0
| workbench.task: nothing starts it by itself. LoadWB of Workbench 1.2 and 1.3 looks for this name and gives what is 40 bytes behind the tag to CreateProc() as a
| segment list; it does not look at rt_Init (seen in Copperline). So: tag at a multiple of four, 40 bytes behind it the next segment (none), then the
| code. That process brings up the Workbench as today's LoadWB does, and ends. tests/oldloadwb.py, docs/workbench.md
	.text
	moveq	#-1,d0			| not a program
	rts
romtag:	.word	0x4AFC
	.long	romtag, end
	.byte	0, 40, 1, -120		| never by itself, version, NT_TASK, priority
	.long	name, id, seg
	.org	romtag+40
seg:	.long	0			| no more segments
	movem.l	a2/a6,-(sp)
	move.l	4.w,a6
	move.l	276(a6),a2		| LoadWB of 1.2 and 1.3 sends a message and waits until it is answered, that of 1.0 and 1.1 none
	move.l	a2,a1
	moveq	#-20,d0
	jsr	-300(a6)		| SetTaskPri(): whoever started us goes first, so the message is there afterwards
	ext.w	d0
	ext.l	d0
	move.l	a2,a1
	jsr	-300(a6)
	lea	92(a2),a0		| pr_MsgPort
	jsr	-372(a6)		| GetMsg()
	move.l	d0,a2
	lea	lib(pc),a1
	moveq	#37,d0
	jsr	-552(a6)		| OpenLibrary()
	tst.l	d0
	jeq	9f
	move.l	d0,a6
	moveq	#0,d0			| no flags, no search path
	moveq	#0,d1
	jsr	-42(a6)			| StartWorkbench()
	move.l	a6,a1
	move.l	4.w,a6
	jsr	-414(a6)		| CloseLibrary()
9:	move.l	4.w,a6
	move.l	a2,d0
	jeq	8f
	move.l	a2,a1
	jsr	-378(a6)		| ReplyMsg()
8:	moveq	#0,d0
	movem.l	(sp)+,a2/a6
	rts
name:	.asciz	"workbench.task"
id:	.asciz	"workbench.task 40.1 (1.1.2027)\r\n"
lib:	.asciz	"workbench.library"
	.even
end:
