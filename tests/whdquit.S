| SPDX-License-Identifier: MPL-2.0
| whdquit: the smallest "game" for WHDLoad, which leaves by itself: takes the machine over, colours for three seconds with the display, the blitter and a copper list of its own, then back to the system.
| With -DMARKS it writes $C3nnC3nn to COLOR00 for a while on entry (01) and before it leaves (02), to be seen on the processor's bus (busseq.py).
| For the way back on a machine that nobody sits at: WHDLoad whdquit.slave
	.text
base:	moveq	#-1,%d0
	rts
	.ascii	"WHDLOADS"
	.word	4,0			| version, flags
	.long	0x80000,0		| memory, ExecInstall
	.word	game-base,0,0		| GameLoader, CurrentDir, DontCache
	.byte	0,0x59			| debug key, exit key (F10)
	.even
game:	move.l	%a0,%a5
	lea	0xdff000,%a6
	move.w	#0x7fff,%d0
	move.w	%d0,0x9a(%a6)
	move.w	%d0,0x9c(%a6)
	move.w	%d0,0x96(%a6)
#ifdef MARKS
	move.l	#0xc301c301,%d1
	bsr	mark
#endif
	lea	0x1000,%a0		| a picture of one plane
	move.w	#9999,%d1
1:	move.l	#0xf0f00f0f,(%a0)+
	dbf	%d1,1b
	lea	list(%pc),%a0
	lea	0x400,%a1
	moveq	#(listend-list)/2-1,%d1
2:	move.w	(%a0)+,(%a1)+
	dbf	%d1,2b
	move.l	#0x400,0x80(%a6)
	move.w	%d0,0x88(%a6)
	move.w	#0x83c0,0x96(%a6)	| copper, planes, blitter
	move.w	#150,%d2		| three seconds
3:	bsr	frame
	move.w	%d2,%d1
	lsl.w	#4,%d1
	move.w	%d1,0x182(%a6)
	move.l	#0x09f00000,0x40(%a6)	| a copy, still running when it leaves
	moveq	#-1,%d1
	move.l	%d1,0x44(%a6)
	move.l	#0x1000,0x50(%a6)
	move.l	#0x20000,0x54(%a6)
	clr.l	0x64(%a6)
	move.w	#(200<<6)+20,0x58(%a6)
	dbf	%d2,3b
#ifdef MARKS
	move.l	#0xc302c302,%d1
	bsr	mark
#endif
	pea	-1			| TDREASON_OK
	jmp	4(%a5)			| resload_Abort
#ifdef MARKS
mark:	move.l	#400000,%d3
5:	move.l	%d1,0x180(%a6)
	subq.l	#1,%d3
	bne.s	5b
	rts
#endif
frame:	move.l	4(%a6),%d1
	and.l	#0x1ff00,%d1
	cmp.l	#0x12000,%d1
	beq.s	frame
4:	move.l	4(%a6),%d1
	and.l	#0x1ff00,%d1
	cmp.l	#0x12000,%d1
	bne.s	4b
	rts
list:	.word	0x100,0x1200,0x102,0,0x104,0,0x108,0,0x10a,0,0x8e,0x2c81,0x90,0x2cc1,0x92,0x38,0x94,0xd0,0xe0,0,0xe2,0x1000,0x180,0x004,0x9001,0xfffe,0x180,0x060,0xffff,0xfffe
listend:
