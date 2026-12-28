| SPDX-License-Identifier: MPL-2.0
| Motorola's own test programs for the 68060SP (third_party/m68060sp, unchanged), with somewhere to print to
	.text
	.globl	_itest, _ftest, _ftest_unimp, _ftest_enabled
_itest:	lea	itop+128(pc),a0
	bra.s	1f
_ftest:	lea	ftop+128(pc),a0
	bra.s	1f
_ftest_unimp:
	lea	ftop+128+8,a0
	bra.s	1f
_ftest_enabled:
	lea	ftop+128+16,a0
1:	movem.l	d2-d7/a2-a6,-(sp)
	jsr	(a0)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
str:	movem.l	d0-d7/a0-a6,-(sp)
	move.l	64(sp),-(sp)
	jsr	_put_string
	addq.l	#4,sp
	movem.l	(sp)+,d0-d7/a0-a6
	rts
num:	movem.l	d0-d7/a0-a6,-(sp)
	move.l	64(sp),-(sp)
	jsr	_put_number
	addq.l	#4,sp
	movem.l	(sp)+,d0-d7/a0-a6
	rts
	.balign	4
itop:	.long	str-itop, num-itop
	.space	120
	.incbin	"out/itest.bin"
	.balign	4
ftop:	.long	str-ftop, num-ftop
	.space	120
	.incbin	"out/ftest.bin"
	.balign	4

| ---- the stack frame of a trap at `code': vector number, or 0. a0 = code, a1 = where d0-d7 come from and go to
	.globl	_runop
_runop:	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a0
	move.l	52(sp),a1
	move.l	a1,_regs
	move.l	sp,_back
	movem.l	(a1),d0-d7
	jsr	(a0)
	move.w	ccr,-(sp)			| before anything changes them
	move.l	_regs,a1
	movem.l	d0-d7,(a1)
	clr.w	32(a1)
	move.w	(sp)+,34(a1)
	moveq	#0,d0
	movem.l	(sp)+,d2-d7/a2-a6
	rts
	.globl	_optrap				| tc_TrapCode: vector on the stack
_optrap: move.l	(sp)+,_optrapno
	move.l	2(sp),_trappc
	move.l	#1f,2(sp)
	tst.l	_hasfpu
	beq.s	2f
	move.l	a0,_savea0
	move.l	sp,a0
	clr.l	-(sp)				| forget the FPU's exception
	clr.l	-(sp)
	clr.l	-(sp)
	.word	0xF35F
	move.l	a0,sp
	move.l	_savea0,a0
2:	rte
1:	move.l	_back,sp
	move.l	_optrapno,d0
	movem.l	(sp)+,d2-d7/a2-a6
	rts

| ---- void tracerun(code, regs): like runop, with the CPU's trace mode on from here to there. tc_TrapCode = _tracetrap notes the PCs
	.globl	_tracerun, _tracetrap
_tracerun:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a3
	move.l	52(sp),a1
	move.l	a1,_regs
	move.l	4.w,a6
	lea	1f(pc),a5
	jsr	-30(a6)				| Supervisor
	movem.l	(a1),d0-d7
	jsr	(a3)
	nop
_traceend:
	move.l	_regs,a1
	movem.l	d0-d7,(a1)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
1:	or.w	#0x8000,(sp)
	rte
_tracetrap:
	addq.l	#4,sp
	movem.l	d0/a0,-(sp)
	move.l	_ntrace,d0
	cmp.l	#63,d0
	bcc.s	2f
	lea	_tracepc,a0
	move.l	8+2(sp),(a0,d0.l*4)
	addq.l	#1,_ntrace
2:	cmp.l	#_traceend,8+2(sp)
	bne.s	3f
	and.w	#0x7FFF,8(sp)
3:	movem.l	(sp)+,d0/a0
	rte
	.data
	.globl	_trappc, _hasfpu, _ntrace, _tracepc
_trappc: .long	0
_hasfpu: .long	0
_savea0: .long	0
_ntrace: .long	0
_tracepc: .space 256
_regs:	.long	0
_back:	.long	0
_optrapno: .long 0
