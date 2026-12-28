| SPDX-License-Identifier: MPL-2.0
| a library or device that does next to nothing, for tests/ldcmp.c. -DVER=n, -DNAME='"x.library"', -DTYPE=9 (library) or 3 (device), -DFAIL: its start says no, -DNEEDS='"y.library"': opens another one as it starts, 68 what came of it (72 the task that opened it last), -DSTAY: does not go at Expunge,
| -DQUICK: goes as soon as nobody uses it, -DTAGNAME, -DTAGVER, -DTAGTYPE: other values in the module's tag than in the library, -DBIG=n: n bytes more, -DNOTAG: no module at all, -DFLAGS=0 without the automatic start: the code is called
#ifndef TAGVER
#define TAGVER VER
#endif
#ifndef TAGTYPE
#define TAGTYPE TYPE
#endif
#ifndef TAGNAME
#define TAGNAME NAME
#endif
	.text
	moveq	#-1,d0
	rts
#ifndef NOTAG
tag:	.word	0x4AFC
	.long	tag,end
	.byte	FLAGS,TAGVER,TAGTYPE,0
	.long	tagname,id
#if FLAGS & 0x80
	.long	tab
tab:	.long	76,vec,0,init
#else
	.long	bare
bare:	moveq	#0,d0
	rts
#endif
vec:	.long	open,close,expunge,null,begin,abort,-1
name:	.asciz	NAME
tagname:	.asciz	TAGNAME
id:	.asciz	NAME " 1\r\n"
#ifdef NEEDS
needs:	.asciz	NEEDS
#endif
	.even
| in the base: 36 the segments, 40 the name of the task that started it, 60 how often Open, 62 Close, 64 Expunge was called
init:	movem.l	d2/a2/a5,-(sp)
	move.l	d0,a5
	move.l	a0,36(a5)
	move.b	#TYPE,8(a5)
	move.l	#name,10(a5)
	move.b	#6,14(a5)
	move.w	#VER,20(a5)
	move.w	#7,22(a5)
	move.l	#id,24(a5)
	move.l	276(a6),a0		| ThisTask
	move.l	10(a0),a0
	lea	40(a5),a2
	moveq	#18,d2
1:	move.b	(a0)+,(a2)+
	beq	2f
	dbra	d2,1b
2:
#ifdef NEEDS
	lea	needs,a1
	moveq	#0,d0
	jsr	-552(a6)
	move.l	d0,68(a5)
#endif
	move.l	a5,d0
#ifdef FAIL
	moveq	#0,d1
	move.w	16(a5),d1
	move.l	a5,a1
	sub.l	d1,a1
	moveq	#0,d0
	move.w	18(a5),d0
	add.l	d1,d0
	jsr	-210(a6)
	moveq	#0,d0
#endif
	movem.l	(sp)+,d2/a2/a5
	rts
open:	move.l	4.w,a0
	move.l	276(a0),a0
	move.l	a0,72(a6)
	addq.w	#1,60(a6)
	addq.w	#1,32(a6)
	bclr	#3,14(a6)
#if TYPE == 3
	move.l	a6,20(a1)
	clr.b	31(a1)
#endif
	move.l	a6,d0
	rts
close:	addq.w	#1,62(a6)
	subq.w	#1,32(a6)
	bne	null
#ifdef QUICK
	bra	expunge
#endif
	btst	#3,14(a6)
	bne	expunge
null:	moveq	#0,d0
	rts
expunge:
	addq.w	#1,64(a6)
#ifdef STAY
	bra	null
#endif
	tst.w	32(a6)
	beq	1f
	bset	#3,14(a6)
	bra	null
1:	movem.l	d2/a5/a6,-(sp)
	move.l	a6,a5
	move.l	4.w,a6
	move.l	36(a5),d2
	move.l	a5,a1
	jsr	-252(a6)
	moveq	#0,d1
	move.w	16(a5),d1
	move.l	a5,a1
	sub.l	d1,a1
	moveq	#0,d0
	move.w	18(a5),d0
	add.l	d1,d0
	jsr	-210(a6)
	move.l	d2,d0
	movem.l	(sp)+,d2/a5/a6
	rts
begin:	clr.b	31(a1)
	rts
abort:	moveq	#0,d0
	rts
	.even
#ifdef BIG
	.space	BIG,1
#endif
end:
#endif
