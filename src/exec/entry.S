| SPDX-License-Identifier: MPL-2.0
| exec.library for OpenKick: ROM header, start, CPU vectors, interrupts, task switches, supervisor mode, caches, copying. The rest is in exec.c.
| Written from the NDK headers and autodocs, the ROM Kernel Manuals, Motorola's manuals and from what 3.1 leaves in memory (docs/exec.md). Runs on every CPU from the 68000 on:
| instructions that a 68000 lacks are given as numbers and only reached on the CPUs that have them.
	.text

SysFlags = 292
IDNest	= 294
TDNest	= 295
Attn	= 296
This	= 276
Idle	= 280
Disp	= 284
Quantum	= 288
Elapsed	= 290
IntVects = 84
TaskReady = 406
CUSTOM	= 0xDFF000
INTENA	= 0xDFF09A
| private, behind struct ExecBase
XFpu	= 632				| .b: the task switch looks after the FPU
XFmt	= 633				| .b: 68010 or better, exception frames have a format word
XCpu	= 634				| .b: 0, 10, 20, 30, 40, 60

| struct Task
tc_Flags = 14
tc_State = 15
tc_IDNest = 16
tc_SigRecvd = 26
tc_SigExcept = 30
tc_ExceptData = 38
tc_ExceptCode = 42
tc_TrapData = 46
tc_TrapCode = 50
tc_SPReg = 54
tc_Switch = 66
tc_Launch = 70

	.globl	_x_rom, _start
_x_rom:	.word	0x1114, 0x4EF9			| 512 KB, JMP
	.long	_start
	.word	0, -1
	.word	40, 68				| Kickstart
	.word	40, 100				| exec
	.long	-1
	.asciz	"OpenKick ROM"
	.asciz	"MPL-2.0"
	.globl	_x_name, _x_id
_x_name: .asciz	"exec.library"
_x_id:	.asciz	"exec 40.100 (1.1.2027) OpenKick\r\n"
hookname: .asciz "alert.hook"
	.even
	.globl	_x_tag
_x_tag:	.word	0x4AFC
	.long	_x_tag
	.long	hook
	.byte	0x02, 40, 9, 105		| RTF_SINGLETASK, NT_LIBRARY
	.long	_x_name
	.long	_x_id
	.long	_x_init
hook:	.word	0x4AFC				| shows the alert from before the reset
	.long	hook
	.long	_x_end
	.byte	0x01, 40, 0, -55
	.long	hookname
	.long	hookname
	.long	_x_hook

	.org	0xD0
	reset
_start:	lea	0x400,sp
	lea	_x_rom(pc),a0			| the ROM's sum, and time for the boards to come out of the reset
	moveq	#0,d5
	moveq	#1,d2
	moveq	#-1,d1
1:	add.l	(a0)+,d5
	bcc.s	2f
	addq.l	#1,d5
2:	dbf	d1,1b
	dbf	d2,1b
	addq.l	#1,d5				| looked at here: the ROM at $F00000 uses d5 itself (TF4060)
	bne.w	badrom
	move.b	#0,0xDE0000			| Gary (A3000, A4000): nobody at an address is no bus error until expansion.library says so. Outlives a reset
	lea	_x_rom(pc),a0
	lea	3f(pc),a5
| a ROM at $F00000 (accelerators) goes first and comes back through a5. SoftKick knows these ten words
	lea	0xF00000,a1
	cmpa.l	a0,a1
	beq.s	3f
	cmpi.w	#0x1111,(a1)
	bne.s	3f
	jmp	2(a1)
3:	move.b	#3,0xBFE201			| OVL and LED are outputs,
	move.b	#2,0xBFE001			| both off: RAM at 0
	lea	CUSTOM,a4
	move.w	#0x7FFF,d0
	move.w	d0,0x9A(a4)
	move.w	d0,0x9C(a4)
	move.w	d0,0x96(a4)
	move.w	#0x0200,0x100(a4)
	move.w	#0,0x110(a4)
	move.w	#0x0444,0x180(a4)
	move.w	#0x0174,0x32(a4)		| 9600 baud, for RawPutChar()
	move.w	#0x2700,sr			| a ROM at $F00000 may have changed it
	suba.l	a0,a0
	move.l	(a0),d0
	.org	0x15E
	move.l	d0,(a0)				| the first write to chip RAM. Action Replay Mk III 3.17 takes over there after a reset and looks at the address behind it:
| $F80160, as in Kickstart 2.04, is a start; anywhere else is its button, and it waits in its menu (docs/exec.md). It may leave other registers
	lea	0x400,sp
	jsr	_x_start
| not reached
| an exception before there is an exec, or a ROM with a wrong sum: a colour, then again
	.globl	_x_early
_x_early:
#ifdef BUSDUMP
	bra.w	_x_busdump
#endif
	move.w	#0x0FF0,d0
	bra.s	1f
badrom:	move.w	#0x0F00,d0
1:	move.l	#0x60000,d1
2:	move.w	d0,CUSTOM+0x180
	subq.l	#1,d1
	bne.s	2b
	bra.w	again

| ColdReboot(): the documented code, on a long word: RESET takes the memory away, JMP (A0) is in the CPU already. SoftKick knows these ten words
	.globl	_x_coldreboot
_x_coldreboot:
	lea	again(pc),a5
	jmp	-30(a6)
	.balign	4
again:	lea	0x1000000,a0
	sub.l	-20(a0),a0
	move.l	4(a0),a0
	subq.l	#2,a0
	reset
	jmp	(a0)

| ULONG x_peek(APTR address): the word there, 0 if nobody answers. On an A4000 with a TF4060 $E00000 is a bus error
	.globl	_x_peek
_x_peek:
	move.l	4(sp),a0
	move.l	8.w,-(sp)
	move.l	#1f,8.w
	move.l	sp,a1
	moveq	#0,d0
	move.w	(a0),d0
	nop
1:	move.l	a1,sp
	move.l	(sp)+,8.w
	rts

| ULONG x_ram(ULONG *address, ULONG *other): does memory answer there, and is it not the same as at other? Both keep what they have. Nobody there may be a bus error
	.globl	_x_ram
_x_ram:
	movem.l	d2-d4/a2,-(sp)
	move.l	20(sp),a0
	move.l	24(sp),a2
	move.l	8.w,-(sp)
	move.l	#8f,8.w
	move.l	sp,a1
	move.l	(a2),d2
	moveq	#0,d0
	move.l	(a0),d3
	move.l	#0xA5F01E3C,d1
	moveq	#1,d4
1:	clr.l	(a2)
	move.l	d1,(a0)
	tst.l	(a2)
	bne.s	2f
	cmp.l	(a0),d1
	bne.s	2f
	not.l	d1
	dbra	d4,1b
	moveq	#1,d0
2:	move.l	d3,(a0)
	nop
8:	move.l	a1,sp
	move.l	d2,(a2)
	move.l	(sp)+,8.w
	movem.l	(sp)+,d2-d4/a2
	rts

| ULONG x_valid(APTR base): is that an ExecBase? Nobody may be at that address: a bus error means no
	.globl	_x_valid
_x_valid:
	move.l	4(sp),d0
	move.l	d0,d1
	beq.s	8f
	btst	#0,d0
	bne.s	8f
	move.l	8.w,-(sp)
	move.l	#7f,8.w
	move.l	sp,a1
	move.l	d0,a0
	not.l	d1
	cmp.l	38(a0),d1
	bne.s	7f
	lea	34(a0),a0
	moveq	#24,d1
	moveq	#0,d0
1:	add.w	(a0)+,d0
	dbf	d1,1b
	not.w	d0
	bne.s	7f
	moveq	#1,d0
	bra.s	6f
7:	moveq	#0,d0
6:	move.l	a1,sp
	move.l	(sp)+,8.w
	rts
8:	moveq	#0,d0
	rts

| x_cold(old): its ColdCapture, once; back with jmp (a5). Anything may happen to the registers
	.globl	_x_cold
_x_cold:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a6
	move.l	42(a6),d0
	clr.l	42(a6)
	move.l	d0,a0
	lea	1f(pc),a5
	jmp	(a0)
1:	movem.l	(sp)+,d2-d7/a2-a6
	rts

| ULONG x_cpu(): bits for AttnFlags, type in the upper half (0, 10, 20, 30, 40, 60); sets the caches and the 68040's transparent registers as 3.1 does.
| Vectors 4 and 11 are ours for the moment
	.globl	_x_cpu
_x_cpu:	movem.l	d2-d3/a2,-(sp)
	move.l	0x10.w,-(sp)
	move.l	0x2C.w,-(sp)
	move.l	sp,a1
	moveq	#0,d0
	lea	9f(pc),a0
	move.l	a0,0x10.w
	move.l	a0,0x2C.w
	moveq	#0,d1
	.word	0x4E7B, 0x1801			| movec d1,vbr: 68010
	move.l	#0x000A0001,d0
	.word	0x4E7A, 0x1002			| movec cacr,d1: 68020
	move.l	#0x00140003,d0
	move.l	#0x80008000,d1
	.word	0x4E7B, 0x1002
	.word	0x4E7A, 0x1002
	tst.w	d1
	bmi.s	4f				| only a 68040 or 68060 keeps this bit
	move.w	#0x2101,d1
	.word	0x4E7B, 0x1002
	.word	0x4E7A, 0x1002
	btst	#8,d1				| a data cache: 68030
	beq.s	2f
	move.l	#0x001E0007,d0
	move.w	#0x2808,d1
	.word	0x4E7B, 0x1002
	move.w	#0x2001,d1
	bra.s	3f
2:	moveq	#9,d1
3:	.word	0x4E7B, 0x1002
	bra.s	fpu
4:	moveq	#0,d1
	.word	0x4E7B, 0x1002
	.word	0xF4D8				| cinva bc
	move.l	#0x00FFC000,d1			| everything cached, written through
	.word	0x4E7B, 0x1004			| itt0
	.word	0x4E7B, 0x1005			| itt1
	.word	0x4E7B, 0x1007			| dtt1
	move.l	#0x0000C040,d1			| but the first 16 MB: not cached, in order
	.word	0x4E7B, 0x1006			| dtt0
	move.w	#0x8000,d1
	andi.l	#0xFFFF,d1
	.word	0x4E7B, 0x1002
	move.l	#0x0028000F,d0
	lea	5f(pc),a0
	move.l	a0,0x10.w
	.word	0x4E7A, 0x1808			| movec pcr,d1: 68060
	move.l	#0x003C000F,d0			| its FPU stays off, as with 3.1: ok060 or 68060.library look after it
	bra.s	9f
5:	move.l	a1,sp
fpu:	lea	9f(pc),a0
	move.l	a0,0x10.w
	move.l	a0,0x2C.w
	clr.l	-(sp)
	.word	0xF35F				| frestore (sp)+
	.word	0xF280, 0x0000			| fnop: now it is in use
	.word	0xF327				| fsave -(sp)
	moveq	#0x30,d1
	btst	#3,d0
	bne.s	7f
	cmpi.b	#0x38,1(sp)			| 68882; a 68881 has a shorter one
	beq.s	8f
	moveq	#0x10,d1
	bra.s	8f
7:	moveq	#0x40,d1
8:	or.w	d1,d0
	move.l	a1,sp
	clr.l	-(sp)
	.word	0xF35F
9:	move.l	a1,sp
	move.l	(sp)+,0x2C.w
	move.l	(sp)+,0x10.w
	movem.l	(sp)+,d2-d3/a2
	rts

| ---- exceptions
	.macro	VEC from, to
	.set	i, \from
	.rept	\to-\from+1
	bsr.s	trap
	.set	i, i+1
	.endr
	.endm
	.globl	_x_vec2, _x_vec25, _x_priv, _x_levels
_x_vec2:					| 2 to 24, two bytes each
	VEC	2, 24
	nop
trap:	move.l	d0,-(sp)			| which one: from the return address
	move.l	4(sp),d0
	sub.l	#_x_vec2+2,d0
	cmpi.w	#46,d0				| the second group lies behind this code
	blo.s	1f
	sub.w	#_x_vec25-trap+2,d0
1:	lsr.w	#1,d0
	addq.w	#2,d0
	move.l	d0,4(sp)
	move.l	(sp)+,d0
	bra.s	trapn
_x_vec25:
	VEC	25, 63				| 48 to 63 (FPU, MMU) too: what an exec from before the reset left there is not ours
trapn:	subq.l	#4,sp				| the number and the CPU's frame are on the stack; on with tc_TrapCode, all registers as they were
	movem.l	a0/a6,-(sp)
	move.l	4.w,a6				| from supervisor mode?
	tst.b	XFmt(a6)
	bne.s	1f
	cmpi.l	#3,12(sp)			| a 68000's bus and address errors: four words more in front
	bhi.s	1f
	btst	#5,24(sp)
	bra.s	2f
1:	btst	#5,16(sp)
2:	bne.s	3f
	move.l	This(a6),a0
	move.l	tc_TrapCode(a0),8(sp)
	movem.l	(sp)+,a0/a6
	rts
3:
#ifdef TRAPSHOW
	bra.w	trapshow
#endif
	move.l	304(a6),8(sp)			| TaskTrapCode
	movem.l	(sp)+,a0/a6
	rts

| the default for traps and exceptions: an alert, and a new start
	.globl	_x_guru
_x_guru:
	move.l	(sp)+,d7
	bset	#31,d7
	move.l	4.w,a6
	jmp	-108(a6)

| privilege violation: Supervisor() in user mode, or a real one
_x_priv:
	cmpi.l	#sup,2(sp)
	bne.s	1f
	move.l	#supret,2(sp)
	jmp	(a5)
| MOVE from SR in a program: a 68000 allows it, the others do not, and many old programs do it. Done here for it, as long as the task has no trap handler of its own (exec's or DOS's). Not with an index
1:	movem.l	d0-d7/a0-a7,-(sp)
	move.l	usp,a0
	move.l	a0,60(sp)
	move.l	4.w,a6
	move.l	This(a6),a0
	move.l	tc_TrapCode(a0),d0
	cmp.l	304(a6),d0			| TaskTrapCode
	beq.s	2f
	lea	_x_rom(pc),a0			| or DOS's, in this ROM
	sub.l	a0,d0
	cmpi.l	#0x80000,d0
	bcc.s	9f
2:	move.l	66(sp),a0			| the PC
	move.w	(a0)+,d0
	move.w	d0,d1
	andi.w	#0xFFC0,d1
	cmpi.w	#0x40C0,d1
	bne.s	9f
	moveq	#7,d1
	and.w	d0,d1
	lsr.w	#3,d0
	andi.w	#7,d0
	subq.w	#7,d0
	beq.s	7f				| an address
	lsl.w	#2,d1
	lea	32(sp,d1.w),a1			| An, in front of it by 32 Dn
	addq.w	#7,d0
	bne.s	3f
	move.w	64(sp),2-32(a1)
	bra.s	8f
3:	subq.w	#4,d0
	bne.s	4f
	subq.l	#2,(a1)				| -(An)
4:	move.l	(a1),a2
	addq.w	#1,d0
	bne.s	5f
	addq.l	#2,(a1)				| (An)+
5:	subq.w	#2,d0
	bmi.s	6f				| (An) and the two above
	bne.s	9f				| with an index
	adda.w	(a0)+,a2
	bra.s	6f
7:	move.w	(a0)+,a2
	subq.w	#1,d1
	bmi.s	6f				| a word
	bne.s	9f
	subq.l	#2,a0
	move.l	(a0)+,a2
6:	move.w	64(sp),(a2)
8:	move.l	a0,66(sp)
	move.l	60(sp),a0
	move.l	a0,usp
	movem.l	(sp)+,d0-d7/a0-a6
	addq.l	#4,sp
	rte
9:	movem.l	(sp)+,d0-d7/a0-a6
	addq.l	#4,sp
	pea	8.w
	bra.w	trapn

| Supervisor(a5)
	.globl	_x_supervisor
_x_supervisor:
sup:	ori.w	#0x2000,sr			| traps in user mode, and goes on at _x_priv
	subq.l	#8,sp				| in supervisor mode already: a frame as if we came from one
	tst.b	XFmt(a6)
	bne.s	1f
	addq.l	#2,sp
	move.l	#supret,2(sp)
	move.w	sr,(sp)
	jmp	(a5)
1:	clr.w	6(sp)
	move.l	#supret,2(sp)
	move.w	sr,(sp)
	jmp	(a5)
supret:	rts

| d0 = SuperState(): supervisor mode on the user stack. 0: was in it already
	.globl	_x_superstate, _x_userstate, _x_setsr, _x_getcc, _x_getcc10
_x_superstate:
	move.l	a5,a0
	lea	1f(pc),a5
	jmp	-30(a6)
1:	move.l	a0,a5
	moveq	#0,d0
	btst	#5,(sp)
	beq.s	2f
	rte
2:	addq.l	#6,sp
	tst.b	XFmt(a6)
	beq.s	3f
	addq.l	#2,sp
3:	move.l	sp,d0
	move.l	usp,a0
	move.l	a0,sp
	rts
_x_userstate:
	move.l	(sp)+,a0
	move.l	sp,usp
	move.l	d0,sp
	andi.w	#0xDFFF,sr
	jmp	(a0)

| d0 = SetSR(d0 new, d1 mask)
_x_setsr:
	move.l	a5,a0
	lea	1f(pc),a5
	jmp	-30(a6)
1:	move.l	a0,a5
	and.w	d1,d0
	not.w	d1
	and.w	(sp),d1
	or.w	d0,d1
	moveq	#0,d0
	move.w	(sp),d0
	move.w	d1,(sp)
	rte
_x_getcc:
	move.w	sr,d0
	rts
_x_getcc10:
	.word	0x42C0				| move ccr,d0
	rts

| ---- interrupts. A handler gets d1 = what is on and asks, a0 = custom chips, a1 = is_Data, a5 = is_Code, a6 = exec, and goes back to ExitIntr()
	.macro	ENTER
	movem.l	d0-d1/a0-a1/a5-a6,-(sp)
	lea	CUSTOM,a0
	move.l	4.w,a6
	move.w	0x1C(a0),d1
	btst	#14,d1
	beq.w	out
	and.w	0x1E(a0),d1
	.endm
	.macro	TRY bit
	btst	#\bit,d1
	bne.w	go\bit
	.endm
	.macro	GO bit
go\bit:	movem.l	IntVects+12*\bit(a6),a1/a5
	pea	-36(a6)
	jmp	(a5)
	.endm
level1:	ENTER
	TRY	0
	TRY	1
	TRY	2
	bra.w	out
	GO	0
	GO	1
	GO	2
level2:	ENTER
	TRY	3
	bra.w	out
	GO	3
level3:	ENTER
	TRY	6
	TRY	5
	TRY	4
	bra.w	out
	GO	6
	GO	4
go5:	tst.w	Elapsed(a6)			| a task's time: counted in pictures
	beq.s	1f
	subq.w	#1,Elapsed(a6)
	bne.s	2f
1:	ori.w	#0xC000,SysFlags(a6)		| over, and look who is next
2:	movem.l	IntVects+12*5(a6),a1/a5
	pea	-36(a6)
	jmp	(a5)
level4:	ENTER
	TRY	8
	TRY	10
	TRY	7
	TRY	9
	bra.w	out
	GO	8
	GO	10
	GO	7
	GO	9
level5:	ENTER
	TRY	12
	TRY	11
	bra.w	out
	GO	12
	GO	11
level6:	ENTER
	TRY	14
	TRY	13
	bra.w	out
	GO	14
	GO	13
level7:	movem.l	d0-d1/a0-a1/a5-a6,-(sp)
	lea	CUSTOM,a0
	move.l	4.w,a6
	movem.l	IntVects+12*15(a6),a1/a5
	pea	-36(a6)
	jmp	(a5)
_x_levels: .long level1, level2, level3, level4, level5, level6, level7

| the handler of the chains: PORTS, COPER, VERTB, EXTER, NMI. a1 = struct Chain (exec.c). Until one says that it was his (not Z)
	.globl	_x_chain, _x_soft, _x_exitintr
_x_chain:
	move.w	14(a1),-(sp)
	move.l	a2,-(sp)
	move.l	(a1),a2
1:	move.l	(a2),d0
	beq.s	2f
	movem.l	14(a2),a1/a5
	jsr	(a5)
	bne.s	2f
	move.l	(a2),a2
	bra.s	1b
2:	move.l	(sp)+,a2
	move.w	(sp)+,CUSTOM+0x9C
	rts

| software interrupts, the highest list first
_x_soft:
	move.w	#4,0x9C(a0)
1:	ori.w	#0x0700,sr
	lea	434+16*4(a6),a0
	moveq	#4,d0
2:	move.l	(a0),a1
	tst.l	(a1)
	bne.s	3f
	lea	-16(a0),a0
	dbf	d0,2b
	move.w	#0x2100,sr
	rts
3:	move.l	(a1),a5				| RemHead
	move.l	a5,(a0)
	move.l	a0,4(a5)
	move.b	#2,8(a1)			| NT_INTERRUPT: Cause() may put it back from now on
	move.w	#0x2100,sr
	movem.l	14(a1),a1/a5
	jsr	(a5)
	bra.s	1b

| ExitIntr(): back to the program, or to another task
_x_exitintr:
	move.l	4.w,a6				| a server or handler may use a5 and a6
	tst.w	SysFlags(a6)
	bpl.s	out
	btst	#5,24(sp)			| not out of another interrupt
	bne.s	out
	tst.b	TDNest(a6)
	bpl.s	out
	tst.b	IDNest(a6)
	bpl.s	out
	movem.l	(sp)+,d0-d1/a0-a1/a5
	move.l	(sp),-(sp)			| a6 comes last: Schedule() is called through the table
	move.l	-40(a6),4(sp)
	move.l	(sp)+,a6
	rts
out:	movem.l	(sp)+,d0-d1/a0-a1/a5-a6
	rte

| Schedule(): supervisor mode, the task's registers and the way back to it: does another one get the CPU?
	.globl	_x_schedule, _x_reschedule, _x_switch, _x_dispatch, _x_exception, _x_forbid, _x_permit, _x_disable, _x_enable
_x_schedule:
	btst	#5,(sp)
	beq.s	1f
	rte
1:	ori.w	#0x0700,sr
	movem.l	d0/a0-a1/a6,-(sp)
	move.l	4.w,a6
	andi.w	#0x7FFF,SysFlags(a6)
	move.l	This(a6),a1
	btst	#5,tc_Flags(a1)			| TB_EXCEPT
	bne.s	3f
	move.l	TaskReady(a6),a0
	tst.l	(a0)
	beq.s	8f				| nobody waits
	move.b	9(a0),d0
	cmp.b	9(a1),d0
	bgt.s	3f
	blt.s	8f
	btst	#6,SysFlags(a6)			| the same priority: when its time is over
	beq.s	8f
3:	move.b	9(a1),d0			| Enqueue
	move.l	TaskReady(a6),a0
4:	tst.l	(a0)
	beq.s	5f
	cmp.b	9(a0),d0
	bgt.s	5f
	blt.s	6f
	btst	#5,tc_Flags(a1)			| an exception: before the others with its priority
	bne.s	5f
6:	move.l	(a0),a0
	bra.s	4b
5:	move.l	a0,(a1)
	move.l	4(a0),d0
	move.l	a1,4(a0)
	move.l	d0,4(a1)
	move.l	d0,a0
	move.l	a1,(a0)
	move.b	#3,tc_State(a1)			| TS_READY
	move.l	12(sp),-(sp)			| Switch(), through the table, with all registers
	move.l	-52(a6),16(sp)
	move.l	(sp)+,a6
	movem.l	(sp)+,d0/a0-a1
	rts
8:	movem.l	(sp)+,d0/a0-a1/a6
	rte

| Permit() and the like: all registers stay as they are
_x_permit:
	subq.b	#1,TDNest(a6)
	bge.s	1f
	tst.b	IDNest(a6)
	bge.s	1f
	tst.w	SysFlags(a6)
	bmi.s	_x_reschedule
1:	rts
_x_forbid:
	addq.b	#1,TDNest(a6)
	rts
_x_disable:
	move.w	#0x4000,INTENA
	addq.b	#1,IDNest(a6)
	rts
_x_enable:
	subq.b	#1,IDNest(a6)
	bge.s	1f
	move.w	#0xC000,INTENA
1:	rts
_x_reschedule:
	move.l	a5,-(sp)
	move.l	-40(a6),a5			| Schedule()
	jsr	-30(a6)
	move.l	(sp)+,a5
	rts

| Switch(): supervisor mode, the task's registers, the way back on the stack. It goes on its stack: d0-d7/a0-a6 on top, SR, PC, with an FPU its state
_x_switch:
	ori.w	#0x0700,sr
	move.l	a5,-(sp)
	move.l	usp,a5
	movem.l	d0-d7/a0-a6,-(a5)
	move.l	(sp)+,13*4(a5)
	move.l	4.w,a6
	move.w	(sp)+,-(a5)
	move.l	(sp)+,-(a5)
	move.l	This(a6),a3
	tst.b	XFmt(a6)
	beq.s	5f
	moveq	#0,d1
	move.w	(sp)+,d1
	tst.b	XFpu(a6)
	beq.s	5f
	.word	0xF325				| fsave -(a5)
	tst.b	(a5)
	beq.s	5f				| not used
	.word	0xF225, 0xE0FF			| fmovem.x fp0-fp7,-(a5)
	.word	0xF225, 0xBC00			| fmovem.l fpcr/fpsr/fpiar,-(a5)
	andi.w	#0xF000,d1
	cmpi.w	#0x9000,d1			| in the middle of an FPU instruction: 12 bytes more
	bne.s	3f
	move.l	(sp)+,-(a5)
	move.l	(sp)+,-(a5)
	move.l	(sp)+,-(a5)
	bra.s	4f
3:	moveq	#0,d1
4:	move.w	d1,-(a5)
	move.w	#-1,-(a5)
5:	move.l	a5,tc_SPReg(a3)
	move.w	IDNest(a6),tc_IDNest(a3)
	move.w	#-1,IDNest(a6)
	btst	#6,tc_Flags(a3)			| TB_SWITCH
	beq.s	6f
	move.l	tc_Switch(a3),a5
	jsr	(a5)
6:	jmp	-60(a6)

| Dispatch(): the first task that is ready gets the CPU
_x_dispatch:
	move.l	4.w,a6
1:	ori.w	#0x0700,sr
	move.l	TaskReady(a6),a3
	move.l	(a3),d0
	bne.s	2f
	addq.l	#1,Idle(a6)
	move.w	#0xC000,INTENA			| the last one may have gone to sleep in Disable()
	stop	#0x2000
	bra.s	1b
2:	move.l	d0,a0				| RemHead
	lea	TaskReady(a6),a1
	move.l	a0,(a1)
	move.l	a1,4(a0)
	move.l	a3,This(a6)
	move.b	#2,tc_State(a3)			| TS_RUN
	addq.l	#1,Disp(a6)
	move.w	Quantum(a6),Elapsed(a6)
	andi.w	#0x3FFF,SysFlags(a6)
	move.w	tc_IDNest(a3),IDNest(a6)
	bmi.s	3f
	move.w	#0x4000,INTENA
	bra.s	4f
3:	move.w	#0xC000,INTENA
4:	tst.b	tc_Flags(a3)			| TB_LAUNCH
	bpl.s	5f
	move.l	tc_Launch(a3),a5
	jsr	(a5)
5:	move.l	tc_SPReg(a3),a5
	btst	#5,tc_Flags(a3)
	beq.s	restore
	jmp	-66(a6)
restore:					| a5 = what Switch() left
	tst.b	XFpu(a6)
	beq.s	3f
	moveq	#0,d1
	tst.b	(a5)
	beq.s	2f
	addq.l	#2,a5
	move.w	(a5)+,d1
	beq.s	1f
	move.l	(a5)+,-(sp)
	move.l	(a5)+,-(sp)
	move.l	(a5)+,-(sp)
1:	.word	0xF21D, 0x9C00			| fmovem.l (a5)+,fpcr/fpsr/fpiar
	.word	0xF21D, 0xD0FF			| fmovem.x (a5)+,fp0-fp7
2:	.word	0xF35D				| frestore (a5)+
	move.w	d1,-(sp)
	bra.s	5f
3:	tst.b	XFmt(a6)
	beq.s	5f
	clr.w	-(sp)
5:	move.l	(a5)+,-(sp)
	move.w	(a5)+,-(sp)
	lea	60(a5),a0
	move.l	a0,usp
	movem.l	(a5),d0-d7/a0-a6
	rte

| Exception(): a3 = the task, a5 = its frame. Its exception code runs below that in user mode: d0 = signals, a1 = tc_ExceptData. What it gives back is let through again
_x_exception:
	andi.b	#0xDF,tc_Flags(a3)
	move.l	tc_SigRecvd(a3),d0
	and.l	tc_SigExcept(a3),d0
	beq.s	restore
	eor.l	d0,tc_SigExcept(a3)
	eor.l	d0,tc_SigRecvd(a3)
	move.l	a5,a0
	move.w	IDNest(a6),-(a0)
	move.w	#-1,IDNest(a6)
	move.w	#0xC000,INTENA
	move.l	#1f,-(a0)
	move.l	a0,usp
	tst.b	XFmt(a6)
	beq.s	2f
	clr.w	-(sp)
2:	move.l	tc_ExceptCode(a3),-(sp)
	clr.w	-(sp)
	move.l	tc_ExceptData(a3),a1
	rte
1:	move.l	4.w,a6
	lea	3f(pc),a5
	jmp	-30(a6)
3:	addq.l	#6,sp
	tst.b	XFmt(a6)
	beq.s	4f
	addq.l	#2,sp
4:	ori.w	#0x0700,sr
	move.l	This(a6),a3
	or.l	d0,tc_SigExcept(a3)
	move.l	usp,a5
	move.w	(a5)+,IDNest(a6)
	bmi.s	_x_exception
	move.w	#0x4000,INTENA
	bra.s	_x_exception

| x_sleep(): the caller, with interrupts off, is on TaskWait: somebody else's turn. Its counters are right already
	.globl	_x_sleep, _x_gone, _x_go, _x_exit
_x_sleep:
	movem.l	a5-a6,-(sp)
	move.l	4.w,a6
	move.l	-52(a6),a5
	jsr	-30(a6)
	movem.l	(sp)+,a5-a6
	rts
| x_gone(): the caller does not exist any more
_x_gone:
	move.l	4.w,a6
	lea	1f(pc),a5
	jmp	-30(a6)
1:	move.l	54(a6),sp			| SysStkUpper
	clr.l	This(a6)
	tst.b	XFpu(a6)
	beq.s	2f
	clr.l	-(sp)
	.word	0xF35F				| frestore (sp)+
2:	move.w	#-1,IDNest(a6)
	jmp	-60(a6)
_x_exit:					| a task's code came back
	move.l	4.w,a6
	sub.l	a1,a1
	jmp	-288(a6)

| x_go(ssp, usp, pc): the first task
_x_go:	movem.l	4(sp),a0-a2
	move.l	a0,sp
	move.l	a1,usp
	move.w	#0,sr
	move.l	4.w,a6
	jmp	(a2)
| x_call(code): a capture vector
	.globl	_x_call
_x_call:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a0
	move.l	4.w,a6
	jsr	(a0)
	movem.l	(sp)+,d2-d7/a2-a6
	rts

| ---- caches
	.globl	_x_ccu0, _x_ccu20, _x_ccu40, _x_cce0, _x_cce20, _x_cce40, _x_cc0, _x_cc20, _x_cc40, _x_pre, _x_pre40, _x_post30, _x_post40, _x_null
_x_ccu0:
_x_cce0:
_x_null:
	rts
_x_ccu20:					| CacheClearU()
	move.l	a5,-(sp)
	lea	1f(pc),a5
	jsr	-30(a6)
	move.l	(sp)+,a5
	rts
1:	.word	0x4E7A, 0x0002
	ori.w	#0x0808,d0
	.word	0x4E7B, 0x0002
	rte
_x_ccu40:
	move.l	a5,-(sp)
	lea	2f(pc),a5
	jsr	-30(a6)
	move.l	(sp)+,a5
	rts
2:	nop
	.word	0xF4F8				| cpusha bc
	rte
_x_cce20:					| CacheClearE(a0, d0 length, d1 CACRF_ClearI | CACRF_ClearD)
	move.l	a5,-(sp)
	lea	1f(pc),a5
	jsr	-30(a6)
	move.l	(sp)+,a5
	rts
1:	andi.w	#0x0808,d1
	.word	0x4E7A, 0x0002
	or.w	d1,d0
	.word	0x4E7B, 0x0002
	rte
_x_cce40:					| up to 4 KB line by line, else all
	move.l	a5,-(sp)
	lea	2f(pc),a5
	jsr	-30(a6)
	move.l	(sp)+,a5
	rts
2:	nop
	cmpi.l	#4096,d0
	bhi.s	8f
	tst.l	d0
	beq.s	9f
	add.l	a0,d0
	subq.l	#1,d0
	exg	d0,a0				| the first and the last line
	andi.w	#0xFFF0,d0
	exg	d0,a0
	andi.w	#0xFFF0,d0
	btst	#3,d1				| instructions too?
	beq.s	5f
4:	.word	0xF4E8				| cpushl bc,(a0)
	lea	16(a0),a0
	cmp.l	a0,d0
	bcc.s	4b
	rte
5:	.word	0xF468				| cpushl dc,(a0)
	lea	16(a0),a0
	cmp.l	a0,d0
	bcc.s	5b
	rte
8:	btst	#3,d1
	beq.s	7f
	.word	0xF4F8
	rte
7:	.word	0xF478				| cpusha dc
9:	rte

| d0 = CacheControl(d0 bits, d1 mask), in the 68030's bits
_x_cc0:	moveq	#0,d0
	rts
_x_cc20:
	movem.l	d2-d3/a5,-(sp)
	lea	1f(pc),a5
	jsr	-30(a6)
	movem.l	(sp)+,d2-d3/a5
	rts
1:	ori.w	#0x0700,sr
	.word	0x4E7A, 0x3002			| movec cacr,d3
	and.l	d1,d0
	not.l	d1
	move.l	d3,d2
	and.l	d1,d2
	or.l	d0,d2
	ori.w	#0x0808,d2
	.word	0x4E7B, 0x2002
	move.l	d3,d0
	rte
_x_cc40:
	movem.l	d2-d4/a5,-(sp)
	lea	2f(pc),a5
	jsr	-30(a6)
	movem.l	(sp)+,d2-d4/a5
	rts
2:	ori.w	#0x0700,sr
	.word	0x4E7A, 0x2002			| movec cacr,d2: bit 15 instructions, 31 data
	moveq	#0,d3				| as the 68030 has them; write allocate and bursts mean nothing here
	btst	#15,d2
	beq.s	3f
	moveq	#1,d3				| CACRF_EnableI
3:	tst.l	d2
	bpl.s	4f
	ori.w	#0x0100,d3			| CACRF_EnableD
4:	move.l	d3,d4
	and.l	d1,d0
	not.l	d1
	and.l	d1,d4
	or.l	d0,d4				| what it is to be
	andi.l	#0x7FFF7FFF,d2			| the 68060's other bits stay
	bset	#15,d2
	btst	#0,d4
	bne.s	5f
	andi.l	#0xFF7F7FFF,d2			| and no branch cache of a 68060 without the code cache
5:	btst	#8,d4
	beq.s	6f
	bset	#31,d2
6:	nop
	.word	0xF4F8				| nothing may stay behind in a cache that goes off
	.word	0x4E7B, 0x2002
	move.l	d3,d0
	rte

| d0 = CachePreDMA(a0, &length a1, d0 flags): memory is where the program sees it. CachePostDMA(): what was read too early is forgotten
_x_pre40:
	move.l	a0,-(sp)
	bsr.s	1f
	move.l	(sp)+,d0
	rts
1:	move.l	(a1),d0
	move.w	#0x0800,d1			| data only
	bra.w	_x_cce40
_x_pre:	move.l	a0,d0
	rts
_x_post30:
	btst	#3,d0				| DMAF_ReadFromRAM: the CPU's copy is right
	bne.s	2f
	move.w	#0x0800,d1
	bra.w	_x_cce20
_x_post40:
	btst	#3,d0
	beq.s	1b
2:	rts

| ---- lists
	.globl	_x_insert, _x_addhead, _x_addtail, _x_remove, _x_remhead, _x_remtail, _x_enqueue, _x_findname
_x_insert:					| a0 list, a1 node, a2 pred
	move.l	a2,d0
	beq.s	_x_addhead
	move.l	(a2),d0
	beq.s	1f
	move.l	d0,a0
	movem.l	d0/a2,(a1)
	move.l	a1,4(a0)
	move.l	a1,(a2)
	rts
1:	move.l	a2,(a1)				| behind the list's own end: its last
	move.l	4(a2),a0
	move.l	a0,4(a1)
	move.l	a1,4(a2)
	move.l	a1,(a0)
	rts
_x_addhead:
	move.l	(a0),d0
	move.l	a1,(a0)
	movem.l	d0/a0,(a1)
	move.l	d0,a0
	move.l	a1,4(a0)
	rts
_x_addtail:
	addq.l	#4,a0
	move.l	4(a0),d0
	move.l	a1,4(a0)
	move.l	a0,(a1)
	move.l	d0,4(a1)
	move.l	d0,a0
	move.l	a1,(a0)
	rts
_x_remove:
	move.l	(a1)+,a0
	move.l	(a1),a1
	move.l	a0,(a1)
	move.l	a1,4(a0)
	rts
_x_remhead:
	move.l	(a0),a1
	move.l	(a1),d0
	beq.s	1f
	move.l	d0,(a0)
	exg	d0,a1
	move.l	a0,4(a1)
1:	rts
_x_remtail:
	move.l	8(a0),a1
	move.l	4(a1),d0
	beq.s	1f
	move.l	d0,8(a0)
	exg	d0,a1
	addq.l	#4,a0
	move.l	a0,(a1)
	subq.l	#4,a0				| a0 stays the list
	tst.l	d0
1:	rts
_x_enqueue:
	move.b	9(a1),d1
	move.l	(a0),d0
1:	move.l	d0,a0
	move.l	(a0),d0
	beq.s	2f
	cmp.b	9(a0),d1
	ble.s	1b
2:	move.l	4(a0),d0
	move.l	a1,4(a0)
	move.l	a0,(a1)
	move.l	d0,4(a1)
	move.l	d0,a0
	move.l	a1,(a0)
	rts
_x_findname:					| a0 = list, or a node to go on from; a1 = name; a0, a1 stay
	move.l	a2,-(sp)
	move.l	a0,a2
	move.l	a1,d1
	move.l	(a2),d0
	beq.s	9f
1:	move.l	d0,a2
	move.l	(a2),d0
	beq.s	9f
	tst.l	10(a2)
	beq.s	1b
	move.l	a3,-(sp)
	move.l	10(a2),a3
2:	cmpm.b	(a3)+,(a1)+
	bne.s	3f
	tst.b	-1(a3)
	bne.s	2b
	move.l	d1,a1
	move.l	a2,d0
	move.l	(sp)+,a3
	bra.s	9f
3:	move.l	(sp)+,a3
	move.l	d1,a1
	bra.s	1b
9:	move.l	(sp)+,a2
	rts

| ---- CopyMem(a0 from, a1 to, d0 length), CopyMemQuick(): long words
	.globl	_x_copymem, _x_copyquick
_x_copymem:
	moveq	#12,d1
	cmp.l	d1,d0
	bcs	bytes
	move.w	a0,d1
	btst	#0,d1
	beq.s	1f
	move.b	(a0)+,(a1)+
	subq.l	#1,d0
1:	move.w	a1,d1				| the target on an even address?
	btst	#0,d1
	bne.s	odd
	tst.b	XFmt(a6)			| a 68020 and better: on a long word, that is what counts in fast memory
	beq.s	3f
	btst	#1,d1
	beq.s	3f
	move.w	(a0)+,(a1)+
	subq.l	#2,d0
3:	move.w	d0,-(sp)
	bsr	longs
	move.w	(sp)+,d0
	andi.w	#3,d0
	bra	bytes2
odd:	move.l	d0,d1				| one is odd: a 68020 can do it, a 68000 byte by byte
	cmpi.b	#20,XCpu(a6)
	bcc.s	3b
bytes:	bra.s	5f
4:	move.b	(a0)+,(a1)+
5:	dbf	d0,4b
	sub.l	#0x10000,d0
	bcc.s	4b
	rts
6:	move.b	(a0)+,(a1)+
bytes2:	dbf	d0,6b
	rts
_x_copyquick:
longs:	moveq	#48,d1				| d0 = bytes, whole long words of it
	cmp.l	d1,d0
	bcs.s	5f
	movem.l	d2-d7/a2-a6,-(sp)
	cmpi.b	#40,XCpu(a6)
	bcc.s	7f
	moveq	#96,d1
	sub.l	d1,d0
	bcs.s	2f
1:	movem.l	(a0)+,d1-d7/a2-a6
	movem.l	d1-d7/a2-a6,(a1)
	movem.l	(a0)+,d1-d7/a2-a6
	movem.l	d1-d7/a2-a6,48(a1)
	lea	96(a1),a1
	sub.l	#96,d0
	bcc.s	1b
2:	add.l	#96,d0
	cmpi.w	#48,d0
	bcs.s	4f
	movem.l	(a0)+,d1-d7/a2-a6
	movem.l	d1-d7/a2-a6,(a1)
	lea	48(a1),a1
	sub.w	#48,d0
4:	movem.l	(sp)+,d2-d7/a2-a6
5:	lsr.w	#2,d0
	bra.s	3f
6:	move.l	(a0)+,(a1)+
3:	dbf	d0,6b
	rts
7:	moveq	#32,d1				| a 68040, 68060: its lines
	sub.l	d1,d0
8:	move.l	(a0)+,(a1)+
	move.l	(a0)+,(a1)+
	move.l	(a0)+,(a1)+
	move.l	(a0)+,(a1)+
	move.l	(a0)+,(a1)+
	move.l	(a0)+,(a1)+
	move.l	(a0)+,(a1)+
	move.l	(a0)+,(a1)+
	sub.l	d1,d0
	bcc.s	8b
	add.l	d1,d0
	bra.s	4b

| ---- calls that leave all registers as they are, around functions in C
	.macro	KEEP name, func
	.globl	\name
\name:	movem.l	d0-d1/a0-a1,-(sp)
	jsr	\func
	movem.l	(sp)+,d0-d1/a0-a1
	rts
	.endm
	KEEP	_x_obtain, _c_obtain
	KEEP	_x_obtainshared, _c_obtainshared
	KEEP	_x_release, _c_release
#ifdef BUSDUMP
| a test build (tests/busdump.py): instead of an alert, 16 registers, 32 long words of the stack and 8 of ExecBase go to COLOR00 as $nndd, slowly, for the A4000's Pi to read from the bus
	.globl	_x_alert, _x_busdump
_x_alert:
_x_busdump:
	movem.l	d0-d7/a0-a7,0x200
	move.w	#0x7FFF,CUSTOM+0x9A
	lea	0x240,a1
	move.l	sp,a0
	moveq	#31,d0
1:	move.l	(a0)+,(a1)+
	dbf	d0,1b
	move.l	4.w,a0
	move.l	a0,(a1)+
	move.l	276(a0),(a1)+			| ThisTask
	move.l	322(a0),(a1)+			| MemList
	move.l	300(a0),(a1)+			| ResModules
2:	lea	0x200,a0
	moveq	#0,d0
3:	move.b	(a0)+,d1
	move.w	d0,d2
	lsl.w	#8,d2
	move.b	d1,d2
	move.w	#16000,d3
4:	move.w	d2,CUSTOM+0x180
	tst.b	0xBFE001
	dbf	d3,4b
	addq.w	#1,d0
	cmpi.w	#208,d0
	bne.s	3b
	bra.s	2b
#else
	KEEP	_x_alert, _c_alert
#endif

| LONG x_int(code, data, arg): is_Code of a memory handler: a0 = arg, a1 = is_Data
	.globl	_x_int, _x_autoinit, _x_libcall, _x_seginit, _x_openlib, _x_opendev, _x_iocall
_x_int:	movem.l	d2-d7/a2-a6,-(sp)
	movem.l	48(sp),a1/a2/a3
	move.l	a1,a5
	move.l	a2,a1
	move.l	a3,a0
	move.l	4.w,a6
	jsr	(a5)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
| x_autoinit(code, lib, seglist): d0 = library, a0 = segments, a6 = exec
_x_autoinit:
	movem.l	d2-d7/a2-a6,-(sp)
	movem.l	48(sp),a1/a2/a3
	move.l	a2,d0
	move.l	a3,a0
	move.l	4.w,a6
	jsr	(a1)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
| x_seginit(code, seglist): a resident's rt_Init
_x_seginit:
	movem.l	d2-d7/a2-a6,-(sp)
	movem.l	48(sp),a1/a2
	move.l	a2,a0
	moveq	#0,d0
	move.l	4.w,a6
	jsr	(a1)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
| x_openlib(lib, version); x_libcall(lib, offset); x_opendev(io, unit, flags, dev); x_iocall(io, offset)
_x_openlib:
	move.l	a6,-(sp)
	move.l	8(sp),a6
	move.l	12(sp),d0
	jsr	-6(a6)
	move.l	(sp)+,a6
	rts
_x_libcall:
	move.l	a6,-(sp)
	move.l	8(sp),a6
	move.l	12(sp),d0
	jsr	(a6,d0.w)
	move.l	(sp)+,a6
	rts
_x_opendev:
	move.l	a6,-(sp)
	move.l	8(sp),a1
	movem.l	12(sp),d0-d1/a6
	jsr	-6(a6)
	move.l	(sp)+,a6
	rts
_x_iocall:
	move.l	a6,-(sp)
	move.l	8(sp),a1
	move.l	12(sp),d0
	move.l	20(a1),a6			| io_Device
	jsr	(a6,d0.w)
	move.l	(sp)+,a6
	rts

| StackSwap(a0): struct StackSwapStruct
	.globl	_x_stackswap
_x_stackswap:
	move.l	(sp)+,d1			| the way back goes along
	jsr	-120(a6)
	move.l	This(a6),a1
	move.l	58(a1),d0			| tc_SPLower
	move.l	(a0),58(a1)
	move.l	d0,(a0)
	move.l	62(a1),d0
	move.l	4(a0),62(a1)
	move.l	d0,4(a0)
	move.l	sp,d0
	move.l	8(a0),sp
	move.l	d0,8(a0)
	jsr	-126(a6)
	move.l	d1,-(sp)
	rts

| ---- C functions as 3.1's were written: d1, a0 and a1 come back as they were, the flags tell about d0. Nobody promises that, and programs count on it: tests/regcmp.c
	.macro	REGS names:vararg
	.irp	n, \names
_k_\n:	bsr.w	keep
	.long	_c_\n
	.endr
	.endm
	.balign	2
	REGS	setintvector, addintserver, remintserver, cause, allocabs, availmem, settaskpri, allocsignal, freesignal, alloctrap, freetrap, waitport, opendevice, doio, sendio, checkio, waitio, openresource, findresident, initsemaphore, attempt, attemptshared, createpool, createio, createport, oldopenlibrary, allocentry, findport
keep:	movem.l	d1/a0-a2,-(sp)
	move.l	16(sp),a2
	move.l	(a2),a2
	jsr	(a2)
	movem.l	(sp)+,d1/a0-a2
	addq.l	#4,sp
	tst.l	d0
	rts

| ---- the table: addresses (word distances to exec.c are beyond this assembler)
	.globl	_x_table, _x_tableend
	.macro	F names:vararg
	.irp	n, \names
	.long	\n
	.endr
	.endm
	.balign	2
_x_table:
	F	_x_open, _x_close, _x_null0, _x_null0
	F	_x_supervisor, _x_exitintr, _x_schedule, _x_reschedule, _x_switch, _x_dispatch, _x_exception
	F	_c_initcode, _c_initstruct, _c_makelibrary, _c_makefunctions, _k_findresident, _c_initresident, _x_alert, _x_null
	F	_x_disable, _x_enable, _x_forbid, _x_permit, _x_setsr, _x_superstate, _x_userstate
	F	_k_setintvector, _k_addintserver, _k_remintserver, _k_cause
	F	_x_allocate, _x_deallocate, _x_allocmem, _k_allocabs, _x_freemem, _k_availmem, _k_allocentry, _c_freeentry
	F	_x_insert, _x_addhead, _x_addtail, _x_remove, _x_remhead, _x_remtail, _x_enqueue, _x_findname
	F	_c_addtask, _c_remtask, _x_findtask, _k_settaskpri, _c_setsignal, _c_setexcept, _x_wait, _x_signal, _k_allocsignal, _k_freesignal, _k_alloctrap, _k_freetrap
	F	_c_addport, _x_remnode, _x_putmsg, _x_getmsg, _x_replymsg, _k_waitport, _k_findport
	F	_c_addlibrary, _c_remlibrary, _k_oldopenlibrary, _x_closelibrary, _c_setfunction, _c_sumlibrary
	F	_c_adddevice, _c_remlibrary, _k_opendevice, _c_closedevice, _k_doio, _k_sendio, _k_checkio, _k_waitio, _c_abortio
	F	_c_addresource, _x_remnode, _k_openresource
	F	_c_rawioinit, _c_rawmaygetchar, _c_rawputchar, _c_rawdofmt, _x_getcc, _c_typeofmem, _c_procure, _c_vacate, _x_openlibrary
	F	_k_initsemaphore, _x_fastobtain, _x_fastrelease, _k_attempt, _c_obtainlist, _c_releaselist, _c_findsemaphore, _c_addsemaphore, _x_remnode
	F	_c_sumkickdata, _c_addmemlist, _x_copymem, _x_copyquick, _x_ccu0, _x_cce0, _x_cc0
	F	_k_createio, _c_deleteio, _k_createport, _c_deleteport, _x_obtainshared, _x_allocvec, _x_freevec, _k_createpool, _c_deletepool, _x_allocpooled, _x_freepooled
	F	_k_attemptshared, _x_coldreboot, _x_stackswap
	F	_x_null0, _x_null0, _x_null0, _x_null0		| tree functions that never came
	F	_x_pre, _x_null, _c_addmemhandler, _c_remmemhandler, _c_quickvector
	F	_x_null, _x_null, _x_null, _c_taggedopen, _c_readgayle, _x_null
_x_tableend:
	.long	-1

_x_open:
	move.l	a6,d0
	addq.w	#1,32(a6)
	rts
_x_close:
	subq.w	#1,32(a6)
	.globl	_x_null0
_x_null0:
	moveq	#0,d0
	rts
	.globl	_x_findtask, _x_remnode
_x_findtask:					| d0 = FindTask(a1)
	move.l	a1,d0
	beq.s	1f
	jmp	_c_findtask
1:	move.l	This(a6),d0
	rts
_x_remnode:					| RemPort(), RemResource(), RemSemaphore(): a1
	addq.b	#1,TDNest(a6)
	jsr	-252(a6)
	jmp	-138(a6)

| for tests/busseq.py: the first fault in supervisor mode on the bus, for ever: $C0nn = words from the stack (d0-d7/a0-a6, a0, a6, 2 longs, frame), $C1nn = code around the PC
#ifdef TRAPSHOW
	.globl	freeshow
freeshow:					| the same for FreeMem() of nobody's memory: a1 what, d0 size, then the caller's stack; $C1nn = code around the caller
	move.w	#0x7fff,0xdff09a
	movem.l	d0-d7/a0-a6,-(sp)
	lea	0xdff180,a2
	move.l	60(sp),a3
	bra.s	4f
trapshow:
	movem.l	d0-d7/a0-a6,-(sp)
	move.w	#0x2700,sr
	lea	0xdff180,a2
	move.l	78(sp),a3
4:	move.l	sp,a0
	move.l	#0xC0000000,d1
	moveq	#95,d2
	bsr.s	6f
	lea	-64(a3),a0
	move.l	#0xC1000000,d1
	moveq	#47,d2
	bsr.s	6f
	bra.s	4b
6:	move.w	(a0)+,d1
	moveq	#5,d0
7:	move.l	d1,(a2)
	dbf	d0,7b
	add.l	#0x10000,d1
	dbf	d2,6b
	rts
#endif
