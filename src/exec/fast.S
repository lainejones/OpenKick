| SPDX-License-Identifier: MPL-2.0
| exec.library: the calls everything goes through all the time, for speed. What is rare goes on in exec.c
	.text
SysFlags = 292
IDNest	= 294
TDNest	= 295
This	= 276
MemList	= 322
TaskReady = 406
TaskWait = 420
INTENA	= 0xDFF09A
tc_Pri	= 9
tc_State = 15
tc_SigWait = 22
tc_SigRecvd = 26
tc_SigExcept = 30
TS_RUN	= 2
TS_READY = 3
TS_WAIT	= 4

	.macro	DISABLE
	move.w	#0x4000,INTENA
	addq.b	#1,IDNest(a6)
	.endm
	.macro	ENABLE
	subq.b	#1,IDNest(a6)
	bge.s	9f
	move.w	#0xC000,INTENA
9:
	.endm

| ---- memory. MemHeader: attributes 14, first 16, lower 20, upper 24, free 28; MemChunk: next 0, bytes 4

| d0 = Allocate(a0 header, d0 size)
	.globl	_x_allocate, _x_deallocate, _x_allocmem, _x_freemem
_x_allocate:
	addq.l	#7,d0
	andi.w	#0xFFF8,d0
	tst.l	d0				| all 32 bits: 65536 is not nothing
	beq.s	none
	cmp.l	28(a0),d0
	bhi.s	none
	movem.l	d2/a2-a3,-(sp)
	bsr.s	take
	movem.l	(sp)+,d2/a2-a3
	rts
none:	moveq	#0,d0
	rts
| d0 = bytes (a multiple of 8, not 0) out of a0; the way back with d0 = address or 0, and the flags. d1, a0, a6 stay; uses d2, a1-a3
take:	lea	16(a0),a1
1:	move.l	(a1),d2				| two at a time, the registers change places
	beq.s	4f
	move.l	d2,a2
	cmp.l	4(a2),d0
	bls.s	3f
	move.l	(a2),d2
	beq.s	4f
	move.l	d2,a1
	cmp.l	4(a1),d0
	bhi.s	1b
	exg	a1,a2				| a2 = the piece, a1 = the one before
3:	move.l	a2,d2
	btst	#0,d2
	bne.s	5f
	cmp.l	20(a0),d2
	bcs.s	5f
	cmp.l	24(a0),d2
	bcc.s	5f
	sub.l	d0,28(a0)
	move.l	4(a2),d2
	sub.l	d0,d2
	beq.s	6f
	lea	0(a2,d0.l),a3
	move.l	a3,(a1)
	move.l	(a2),(a3)+
	move.l	d2,(a3)
	move.l	a2,d0
	rts
6:	move.l	(a2),(a1)
	move.l	a2,d0
	rts
4:	moveq	#0,d0
	rts
5:	move.l	d7,-(sp)			| the list is broken: AN_MemoryInsane, dead end
	move.l	#0x8100000C,d7
	jsr	-108(a6)
	move.l	(sp)+,d7
	moveq	#0,d0
	rts

| Deallocate(a0 header, a1 memory, d0 size)
_x_deallocate:
	tst.l	d0
	beq.s	7f
	movem.l	d2/a2-a3,-(sp)
	bsr.s	give
	movem.l	(sp)+,d2/a2-a3
7:	rts
| uses d0-d2, a1-a3
give:	move.l	a1,d1
	moveq	#7,d2
	and.l	d1,d2
	sub.l	d2,d1				| d1 = start
	add.l	d2,d0
	addq.l	#7,d0
	andi.w	#0xFFF8,d0			| d0 = bytes
	lea	16(a0),a1
1:	move.l	(a1),d2				| the pieces on both sides
	beq.s	2f
	cmp.l	d1,d2
	bcc.s	3f
	move.l	d2,a2
	move.l	(a2),d2
	beq.s	4f
	cmp.l	d1,d2
	bcc.s	4f
	move.l	d2,a1
	bra.s	1b
4:	move.l	a2,a1
3:
2:	move.l	d1,a2				| a1 = before (or the head), d2 = behind (or 0), a2 = this
	lea	0(a2,d0.l),a3			| its end
	tst.l	d2
	beq.s	5f
	cmp.l	d2,a3
	bhi.s	twice
5:	lea	16(a0),a3
	cmp.l	a3,a1
	beq.s	6f				| none before
	move.l	a1,d1
	add.l	4(a1),d1
	cmp.l	a2,d1
	bhi.s	twice
	bne.s	6f
	add.l	d0,28(a0)
	add.l	d0,4(a1)			| joins the one before
	add.l	d0,d1
	cmp.l	d1,d2
	bne.s	7f
	move.l	d2,a2				| and the one behind joins, too
	move.l	4(a2),d0
	add.l	d0,4(a1)
	move.l	(a2),(a1)
7:	rts
6:	add.l	d0,28(a0)
	move.l	a2,(a1)
	lea	0(a2,d0.l),a3
	cmp.l	d2,a3
	bne.s	8f
	add.l	4(a3),d0
	move.l	(a3),d2
8:	move.l	d2,(a2)+
	move.l	d0,(a2)
	rts
twice:	move.l	d7,-(sp)			| AN_FreeTwice, dead end
	move.l	#0x81000009,d7
	jsr	-108(a6)
	move.l	(sp)+,d7
	rts

| d0 = AllocMem(d0 size, d1 requirements)
_x_allocmem:
	tst.l	d0
	beq	9f
	movem.l	d2-d4/a2-a3,-(sp)
	addq.b	#1,TDNest(a6)
	move.l	d0,d3
	addq.l	#7,d0
	andi.w	#0xFFF8,d0
	tst.l	d0
	beq.s	5f
	btst	#18,d1				| MEMF_REVERSE
	bne.s	5f
	move.l	d0,d4
	move.l	MemList(a6),a0
	bra.s	3f
1:	move.w	14(a0),d2
	not.w	d2
	and.w	d1,d2
	bne.s	2f
	cmp.l	28(a0),d4
	bhi.s	2f
	move.l	d4,d0
	bsr	take
	bne.s	6f
2:	move.l	(a0),a0
3:	tst.l	(a0)
	bne.s	1b
5:	move.l	d3,d0				| none: exec.c asks the memory handlers
	movem.l	(sp)+,d2-d4/a2-a3
	subq.b	#1,TDNest(a6)
	jmp	_c_allocmem
6:	jsr	-138(a6)			| Permit(); keeps all registers
	btst	#16,d1				| MEMF_CLEAR
	beq.s	8f
	move.l	d0,a0
	moveq	#0,d2
	lsr.l	#3,d4
	bcc	7f
7:	move.w	d4,d1
	lsr.l	#3,d4				| 64 bytes a time, and the rest before that
	andi.w	#7,d1
	bra.s	11f
10:	move.l	d2,(a0)+
	move.l	d2,(a0)+
11:	dbf	d1,10b
	bra.s	13f
12:	.rept	16
	move.l	d2,(a0)+
	.endr
13:	subq.l	#1,d4
	bcc.s	12b
8:	movem.l	(sp)+,d2-d4/a2-a3
	move.l	d0,a1				| as in 3.1; and the flags: programs branch right behind AllocMem()
	tst.l	d0
9:	rts

| FreeMem(a1 memory, d0 size)
_x_freemem:
	tst.l	d0
	beq.s	9b
	addq.b	#1,TDNest(a6)
	move.l	a1,d1
	move.l	MemList(a6),a0
	bra.s	2f
1:	cmp.l	20(a0),d1
	bcs.s	3f
	cmp.l	24(a0),d1
	bcs.s	4f
3:	move.l	(a0),a0
2:	tst.l	(a0)
	bne.s	1b
	subq.b	#1,TDNest(a6)			| nobody's memory: exec.c's alert
#ifdef TRAPSHOW
	jmp	freeshow
#endif
	jmp	_c_freemem
4:	movem.l	d2/a1-a3,-(sp)			| a1 stays, too
	bsr	give
	movem.l	(sp)+,d2/a1-a3
	jmp	-138(a6)

| ---- signals and messages

| Signal(a1 task, d0 signals)
	.globl	_x_signal, _x_putmsg, _x_getmsg, _x_replymsg, _x_wait
_x_signal:
	DISABLE
signal2:					| here with interrupts off already
	or.l	d0,tc_SigRecvd(a1)
	move.l	tc_SigExcept(a1),d1
	and.l	d0,d1
	bne	8f
	cmpi.b	#TS_WAIT,tc_State(a1)
	bne.s	7f
	and.l	tc_SigWait(a1),d0
	beq.s	7f
	move.l	4(a1),d1			| Remove()
	move.l	(a1),a0
	move.l	d1,4(a0)
	move.l	a0,d0
	move.l	d1,a0
	move.l	d0,(a0)
	move.b	#TS_READY,tc_State(a1)
	move.b	tc_Pri(a1),d1			| Enqueue() in TaskReady
	move.l	TaskReady(a6),d0
1:	move.l	d0,a0
	move.l	(a0),d0
	beq.s	2f
	cmp.b	tc_Pri(a0),d1
	ble.s	1b
2:	move.l	4(a0),d0
	move.l	a1,4(a0)
	move.l	a0,(a1)
	move.l	d0,4(a1)
	move.l	d0,a0
	move.l	a1,(a0)
	move.l	This(a6),d0
	beq.s	3f
	move.l	d0,a0
	cmp.b	tc_Pri(a0),d1
	bgt.s	3f
	cmpi.b	#TS_RUN,tc_State(a0)
	beq.s	7f
3:	bset	#7,SysFlags(a6)			| before the one that runs: Permit() looks at the flag
	ENABLE
	addq.b	#1,TDNest(a6)
	jmp	-138(a6)
7:	ENABLE
	rts
8:	ENABLE					| an exception
	jmp	_c_signal

| ReplyMsg(a1 message), PutMsg(a0 port, a1 message)
_x_replymsg:
	move.l	14(a1),d0
	beq.s	1f
	move.l	d0,a0
	moveq	#7,d0				| NT_REPLYMSG
	bra.s	put
1:	move.b	#6,8(a1)			| NT_FREEMSG
	rts
_x_putmsg:
	moveq	#5,d0				| NT_MESSAGE
put:	DISABLE
	move.b	d0,8(a1)
	move.l	28(a0),d1			| AddTail()
	move.l	a1,28(a0)
	move.l	d1,4(a1)
	exg	d1,a0
	move.l	a1,(a0)
	move.l	d1,a0
	lea	24(a0),a0
	move.l	a0,(a1)
	move.l	16-24(a0),d1			| mp_SigTask
	beq.s	7b
	move.l	d1,a1
	moveq	#3,d1
	and.b	14-24(a0),d1			| PA_SIGNAL?
	bne.s	2f
	moveq	#0,d0
	move.b	15-24(a0),d1
	bset	d1,d0
	bra	signal2
2:	subq.b	#2,d1
	bgt.s	4f
	beq.s	3f				| PA_IGNORE
	ENABLE
	jmp	-180(a6)			| PA_SOFTINT: Cause()
4:	move.l	a1,d1				| 3, in no include file: a function, called at once with a1 = the port. The CD32's cdfs.library does it
	lea	-24(a0),a1
	move.l	d1,a0
	jsr	(a0)
3:	ENABLE
	rts

| d0 = GetMsg(a0 port)
_x_getmsg:
	DISABLE
	move.l	20(a0),a1
	move.l	(a1),d0
	beq.s	1f
	move.l	d0,20(a0)
	lea	20(a0),a0
	exg	d0,a0
	move.l	d0,4(a0)
	move.l	a1,d0
1:	ENABLE
	rts

| d0 = Wait(d0 signals)
_x_wait:
	DISABLE
	move.l	This(a6),a1
	move.l	tc_SigRecvd(a1),d1
	and.l	d0,d1
	bne.s	2f
	movem.l	d2-d3,-(sp)
	move.l	d0,d2
	move.b	IDNest(a6),d3
1:	move.l	d2,tc_SigWait(a1)
	move.b	#TS_WAIT,tc_State(a1)
	move.l	TaskWait+8(a6),d1		| AddTail()
	move.l	a1,TaskWait+8(a6)
	lea	TaskWait+4(a6),a0
	move.l	a0,(a1)
	move.l	d1,4(a1)
	move.l	d1,a0
	move.l	a1,(a0)
	st	IDNest(a6)			| it sleeps without our Disable(), and wakes up without it
	jsr	_x_sleep
	move.w	#0x4000,INTENA
	move.b	d3,IDNest(a6)
	move.l	This(a6),a1
	move.l	tc_SigRecvd(a1),d1
	and.l	d2,d1
	beq.s	1b
	move.l	d2,d0
	movem.l	(sp)+,d2-d3
2:	not.l	d0
	and.l	d0,tc_SigRecvd(a1)
	move.l	d1,d0
	ENABLE
	rts

| ---- semaphores: nest 14, owner 40, queue 44. All registers stay; what has to wait or to wake somebody goes on in entry.S and exec.c
	.globl	_x_fastobtain, _x_fastrelease
_x_fastobtain:					| ObtainSemaphore(a0)
	addq.b	#1,TDNest(a6)
	addq.w	#1,44(a0)
	bne.s	1f
	move.l	This(a6),40(a0)			| it was free
	move.w	#1,14(a0)
	jmp	-138(a6)
1:	move.l	d0,-(sp)
	move.l	This(a6),d0
	cmp.l	40(a0),d0
	bne.s	2f
	addq.w	#1,14(a0)
	move.l	(sp)+,d0
	jmp	-138(a6)
2:	move.l	(sp)+,d0
	subq.w	#1,44(a0)
	subq.b	#1,TDNest(a6)
	bra	_x_obtain
_x_fastrelease:					| ReleaseSemaphore(a0)
	addq.b	#1,TDNest(a6)
	cmpi.w	#1,14(a0)
	beq.s	1f
	blt.s	2f
	subq.w	#1,14(a0)
	subq.w	#1,44(a0)
	jmp	-138(a6)
1:	tst.w	44(a0)
	bne.s	2f				| somebody waits
	clr.w	14(a0)
	clr.l	40(a0)
	subq.w	#1,44(a0)
	jmp	-138(a6)
2:	subq.b	#1,TDNest(a6)
	bra	_x_release

| ---- on top of AllocMem() and FreeMem()
	.globl	_x_allocvec, _x_freevec, _x_openlibrary, _x_closelibrary, _x_allocpooled, _x_freepooled
_x_allocvec:					| the size (with itself) stands in front
	tst.l	d0
	beq.s	1f
	addq.l	#4,d0
	move.l	d0,-(sp)
	jsr	-198(a6)
	tst.l	d0
	beq.s	2f
	move.l	d0,a0
	move.l	(sp)+,(a0)+
	move.l	a0,d0
1:	rts
2:	addq.l	#4,sp
	rts
_x_freevec:
	move.l	a1,d0
	beq.s	1b
	move.l	-(a1),d0
	jmp	-210(a6)

_x_openlibrary:					| a1 = name, d0 = version
	move.l	d2,-(sp)
	move.l	d0,d2
	addq.b	#1,TDNest(a6)
	lea	378(a6),a0
1:	jsr	-276(a6)			| FindName()
	tst.l	d0
	beq.s	3f
	move.l	d0,a0
	cmp.w	20(a0),d2			| too old: the next one of that name
	bhi.s	1b
	move.l	a6,-(sp)
	move.l	a0,a6
	move.l	d2,d0
	jsr	-6(a6)
	move.l	(sp)+,a6
3:	move.l	(sp)+,d2
	jmp	-138(a6)
_x_closelibrary:
	move.l	a1,d0
	beq.s	1f
	addq.b	#1,TDNest(a6)
	move.l	a6,-(sp)
	move.l	d0,a6
	jsr	-12(a6)
	move.l	(sp)+,a6
	jmp	-138(a6)
1:	rts

| pools: struct Pool in exec.c: puddles 0 (MemHeaders), requirements 24, size 28, limit 32. The puddle in front is tried here, the rest is exec.c's
_x_allocpooled:					| a0 = pool, d0 = size
	move.l	a0,d1
	beq.s	4f
	move.l	d0,d1
	beq.s	4f
	addq.l	#7,d1
	andi.w	#0xFFF8,d1
	beq.s	3f
	cmp.l	32(a0),d1
	bhi.s	3f
	btst	#0,24+1(a0)			| MEMF_CLEAR
	bne.s	3f
	move.l	(a0),a1
	tst.l	(a1)
	beq.s	3f
	cmp.l	28(a1),d1
	bhi.s	3f
	movem.l	d0/d2/a0/a2-a3,-(sp)
	move.l	a1,a0
	move.l	d1,d0
	bsr	take
	beq.s	2f
	movem.l	(sp)+,d1-d2/a0/a2-a3
	rts
2:	movem.l	(sp)+,d0/d2/a0/a2-a3
3:	jmp	_c_allocpooled
4:	moveq	#0,d0
	rts
_x_freepooled:					| a0 = pool, a1 = memory, d0 = size
	move.l	a0,d1
	beq.s	4b
	move.l	d2,-(sp)
	move.l	d0,d1
	beq.s	8f
	addq.l	#7,d1
	andi.w	#0xFFF8,d1
	beq.s	8f
	cmp.l	32(a0),d1
	bhi.s	8f
	move.l	a1,d2
	beq.s	8f
	move.l	a0,-(sp)
	move.l	(a0),a0
	tst.l	(a0)
	beq.s	7f
	cmp.l	20(a0),d2
	bcs.s	7f
	cmp.l	24(a0),d2
	bcc.s	7f
	move.l	28(a0),d2			| empty after this: exec.c decides whether it goes
	add.l	d1,d2
	addi.l	#32,d2
	add.l	a0,d2
	cmp.l	24(a0),d2
	bcc.s	7f
6:	addq.l	#4,sp
	movem.l	a2-a3,-(sp)
	move.l	d1,d0
	bsr	give
	movem.l	(sp)+,a2-a3
	move.l	(sp)+,d2
	rts
7:	move.l	(a0),d2				| the only puddle stays, empty or not. d2 = the end of the list for it
	beq.s	9f
	sub.l	(sp),d2
	subq.l	#4,d2
	bne.s	9f
	move.l	(sp),d2
	cmp.l	4(a0),d2
	bne.s	9f
	move.l	a1,d2
	cmp.l	20(a0),d2
	bcs.s	9f
	cmp.l	24(a0),d2
	bcs.s	6b
9:	move.l	(sp)+,a0
8:	move.l	(sp)+,d2
	jmp	_c_freepooled
