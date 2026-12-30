| SPDX-License-Identifier: MPL-2.0
| dos.library: from the registers of the vectors to the C functions, whose last argument is the library where they want it.
| In: d1.. as in the autodocs, a6 the library. Out: d0, always all 32 bits. The C code keeps d2-d7/a2-a6.

	.text

	.macro	glue name, regs, n, target
	.globl	_p_\name
_p_\name:
	.ifnb	\regs
	movem.l	\regs,-(sp)
	.endif
	jsr	_o_\target
	lea	\n(sp),sp
	rts
	.endm

| the same for those that want the library
	.macro	glub name, regs, n, target
	.globl	_p_\name
_p_\name:
	jbsr	base
	movem.l	\regs,-(sp)
	jsr	_o_\target
	lea	\n(sp),sp
	rts
	.endm

| a6 is the library, also for programs that call without it: 1.x never looked at it, 3.1 does not either, and there are games that have exec's there.
| Changes d0, and a0 when a6 was wrong; the caller gets his own a6 back
base:	move.l	a6,d0
	btst	#0,d0
	bne.s	1f
	cmp.l	#_libname,10(a6)
	bne.s	1f
	rts
1:	move.l	(sp),a0
	move.l	a6,(sp)
	pea	3f(pc)
	move.l	a0,-(sp)
	move.l	4.w,a0
	lea	378(a0),a0			| LibList
2:	move.l	(a0),a0
	move.l	a0,a6
	cmp.l	#_libname,10(a6)
	bne.s	2b
	rts
3:	move.l	(sp)+,a6
	rts

	.globl	_p_FilePart
_p_FilePart:				| as glue, with the flags
	move.l	d1,-(sp)
	jsr	_o_FilePart
	addq.l	#4,sp
	tst.l	d0
	rts
	glue	PathPart, d1, 4, PathPart
	glue	AddPart, d1-d3, 12, AddPart
	glue	SplitName, d1-d5, 20, SplitName
	glue	StrToLong, d1-d2, 8, StrToLong
	glue	FreeArgs, d1, 4, FreeArgs
	glub	Fault, d1-d4/a6, 20, Fault
	glue	CompareDates, d1-d2, 8, CompareDates
	glub	DateToStr, d1/a6, 8, DateToStr
	glub	StrToDate, d1/a6, 8, StrToDate
	glub	ReadArgs, d1-d3/a6, 16, ReadArgs
	glub	ReadItem, d1-d3/a6, 16, ReadItem

| the template comes first here, whatever the prototype says
	.globl	_p_FindArg
_p_FindArg:
	move.l	d1,-(sp)
	move.l	d2,-(sp)
	jsr	_o_FindArg
	addq.l	#8,sp
	rts

	.globl	_p_ParsePattern, _p_ParsePatternNoCase, _p_MatchPattern, _p_MatchPatternNoCase
_p_ParsePatternNoCase:
	jbsr	base
	moveq	#1,d0
	bra.s	1f
_p_ParsePattern:
	jbsr	base
	moveq	#0,d0
1:	move.l	a6,-(sp)
	move.l	d0,-(sp)
	movem.l	d1-d3,-(sp)
	jsr	_o_ParsePattern
	lea	20(sp),sp
	rts
_p_MatchPatternNoCase:
	moveq	#1,d0
	bra.s	1f
_p_MatchPattern:
	moveq	#0,d0
1:	move.l	d0,-(sp)
	movem.l	d1-d2,-(sp)
	jsr	_o_MatchPattern
	lea	12(sp),sp
	rts

| ---- match.c ----
	glub	MatchFirst, d1-d2/a6, 12, MatchFirst
	glub	MatchNext, d1/a6, 8, MatchNext
	glub	MatchEnd, d1/a6, 8, MatchEnd
	glub	StartNotify, d1/a6, 8, StartNotify
	glub	EndNotify, d1/a6, 8, EndNotify
	glue	LockRecords, d1-d2, 8, LockRecords
	glue	UnLockRecords, d1, 4, UnLockRecords

| ---- proc.c ----
	glub	FindCliProc, d1/a6, 8, FindCliProc
	glub	MaxCli, a6, 4, MaxCli
	glub	AllocDosObject, d1-d2/a6, 12, AllocDosObject
	glue	FreeDosObject, d1-d2, 8, FreeDosObject
	glub	AddSegment, d1-d3/a6, 16, AddSegment
	glub	FindSegment, d1-d3/a6, 16, FindSegment
	glub	RemSegment, d1/a6, 8, RemSegment
	glub	LockDosList, d1/a6, 8, LockDosList
	glub	AttemptLockDosList, d1/a6, 8, AttemptLockDosList
	glub	UnLockDosList, d1/a6, 8, UnLockDosList
	glue	NextDosEntry, d1-d2, 8, NextDosEntry
	glub	FindDosEntry, d1-d3/a6, 16, FindDosEntry
	glue	MakeDosEntry, d1-d2, 8, MakeDosEntry
	glue	FreeDosEntry, d1, 4, FreeDosEntry
	glub	AddDosEntry, d1/a6, 8, AddDosEntry
	glub	RemDosEntry, d1/a6, 8, RemDosEntry
	glue	SendPkt, d1-d3, 12, SendPkt
	glue	ReplyPkt, d1-d3, 12, ReplyPkt
	glub	DateStamp, d1/a6, 8, DateStamp
	glub	Delay, d1/a6, 8, Delay

	.globl	_p_WaitPkt, _p_DoPkt, _p_AbortPkt
_p_WaitPkt:
	jmp	_o_WaitPkt
_p_AbortPkt:				| never did anything
	rts
_p_DoPkt:				| the five arguments stay on the stack, C gets their address
	movem.l	d3-d7,-(sp)
	move.l	sp,a0
	movem.l	d1-d2/a0,-(sp)
	jsr	_o_DoPkt
	lea	32(sp),sp
	rts

	.macro	setname name, which
	.globl	_p_Set\name, _p_Get\name
_p_Set\name:
	pea	\which
	move.l	d1,-(sp)
	jsr	_o_SetName
	addq.l	#8,sp
	rts
_p_Get\name:
	jbsr	base
	move.l	a6,-(sp)
	pea	\which
	movem.l	d1-d2,-(sp)
	jsr	_o_GetName
	lea	16(sp),sp
	rts
	.endm
	setname	CurrentDirName, 0
	setname	ProgramName, 1
	setname	Prompt, 2

	.globl	_p_LockRecord, _p_UnLockRecord
_p_LockRecord:
	lsl.l	#2,d1
	movem.l	d1-d5,-(sp)
	jsr	_o_LockRecord
	lea	20(sp),sp
	rts
_p_UnLockRecord:
	lsl.l	#2,d1
	movem.l	d1-d3,-(sp)
	jsr	_o_UnLockRecord
	lea	12(sp),sp
	rts

| ---- fields of struct Process ----
	.equ	ThisTask, 276
	.macro	field name, off			| gives it
	.globl	_p_\name
_p_\name:
	move.l	4.w,a0
	move.l	ThisTask(a0),a0
	move.l	\off(a0),d0
	rts
	.endm
	.macro	change name, off		| sets it, gives the old one
	.globl	_p_\name
_p_\name:
	move.l	4.w,a0
	move.l	ThisTask(a0),a0
	move.l	\off(a0),d0
	move.l	d1,\off(a0)
	rts
	.endm
	field	IoErr, 148
	change	SetIoErr, 148
	change	CurrentDir, 152
	field	Input, 156
	change	SelectInput, 156
	field	Output, 160
	change	SelectOutput, 160
	field	GetConsoleTask, 164
	change	SetConsoleTask, 164
	field	GetFileSysTask, 168
	change	SetFileSysTask, 168
	field	GetProgramDir, 188
	change	SetProgramDir, 188
	field	GetArgStr, 204
	change	SetArgStr, 204

	.globl	_p_Cli, _p_CheckSignal
_p_Cli:
	move.l	4.w,a0
	move.l	ThisTask(a0),a0
	move.l	172(a0),d0
	lsl.l	#2,d0
	rts
_p_CheckSignal:				| the ones of the mask that were set; they are cleared
	move.l	a6,-(sp)
	move.l	d1,-(sp)
	moveq	#0,d0
	move.l	4.w,a6
	jsr	-306(a6)		| SetSignal()
	and.l	(sp)+,d0
	move.l	(sp)+,a6
	rts

| ---- file.c and buffer.c ----
	glub	Lock, d1-d2/a6, 12, Lock
	glub	CreateDir, d1/a6, 8, CreateDir
	glub	DeleteFile, d1/a6, 8, DeleteFile
	glub	SetComment, d1-d2/a6, 12, SetComment
	glub	Rename, d1-d2/a6, 12, Rename
	glub	MakeLink, d1-d3/a6, 16, MakeLink
	glub	Inhibit, d1-d2/a6, 12, Inhibit
	glub	AddBuffers, d1-d2/a6, 12, AddBuffers
	glub	Relabel, d1-d2/a6, 12, Relabel
	glub	Format, d1-d3/a6, 16, Format
	glub	IsFileSystem, d1/a6, 8, IsFileSystem
	glue	UnLock, d1, 4, UnLock
	glub	DupLock, d1/a6, 8, DupLock
	glub	Examine, d1-d2/a6, 12, Examine
	glub	ExNext, d1-d2/a6, 12, ExNext
	glub	Info, d1-d2/a6, 12, Info
	glub	ParentDir, d1/a6, 8, ParentDir
	glue	SameLock, d1-d2, 8, SameLock
	glue	SameDevice, d1-d2, 8, SameDevice
	glub	NameFromLock, d1-d3/a6, 16, NameFromLock
	glub	Open, d1-d2/a6, 12, Open
	glub	OpenFromLock, d1/a6, 8, OpenFromLock
	glue	ChangeMode, d1-d3, 12, ChangeMode
	glue	ReadLink, d1-d5, 20, ReadLink
	glub	ExAll, d1-d5/a6, 24, ExAll
	glue	ExAllEnd, d1-d5, 20, ExAllEnd

	glub	SetVar, d1-d4/a6, 20, SetVar
	glub	GetVar, d1-d4/a6, 20, GetVar
	glub	DeleteVar, d1-d2/a6, 12, DeleteVar
	glue	FindVar, d1-d2, 8, FindVar
	glub	AssignLock, d1-d2/a6, 12, AssignLock
	glub	AssignLate, d1-d2/a6, 12, AssignLate
	glub	AssignPath, d1-d2/a6, 12, AssignPath
	glub	AssignAdd, d1-d2/a6, 12, AssignAdd
	glub	RemAssignList, d1-d2/a6, 12, RemAssignList
	glub	GetDeviceProc, d1-d2/a6, 12, GetDeviceProc
	glub	FreeDeviceProc, d1/a6, 8, FreeDeviceProc
	glub	DeviceProc, d1/a6, 8, DeviceProc
	glub	GetText, d1/a6, 8, GetText
	glub	ErrorReport, d1-d4/a6, 20, ErrorReport

| ---- load.c ----
	glub	LoadSeg, d1-d3/a6, 16, LoadSeg
	glub	NewLoadSeg, d1-d2/a6, 12, NewLoadSeg
	glub	UnLoadSeg, d1/a6, 8, UnLoadSeg
	glue	InternalLoadSeg, d0/a0-a2/a6, 20, InternalLoadSeg
	glue	InternalUnLoadSeg, d1/a1/a6, 12, InternalUnLoadSeg

	.globl	_callread, _callalloc, _callfree	| (function, its arguments): the caller's may use any register
_callread:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a0
	movem.l	52(sp),d1-d3/a6
	bra.s	1f
_callalloc:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a0
	movem.l	52(sp),d0-d1
	bra.s	2f
_callfree:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a0
	move.l	52(sp),a1
	move.l	56(sp),d0
2:	move.l	4.w,a6
1:	jsr	(a0)
	movem.l	(sp)+,d2-d7/a2-a6
	rts

| ---- run.c ----
	glub	CreateNewProc, d1/a6, 8, CreateNewProc
	glub	CreateProc, d1-d4/a6, 20, CreateProc
	glub	RunCommand, d1-d4/a6, 20, RunCommand
	glub	SystemTagList, d1-d2/a6, 12, SystemTagList
	glub	Execute, d1-d3/a6, 16, Execute
	glue	CliInit, a0/a6, 8, CliInit
	glue	CliInitNewcli, a0/a6, 8, CliInitNewcli
	glue	CliInitRun, a0/a6, 8, CliInitRun

	.globl	_p_Exit
_p_Exit:				| back to whoever started this program, from any depth
	move.l	d1,d0
	move.l	4.w,a0
	move.l	ThisTask(a0),a0
	move.l	176(a0),sp		| pr_ReturnAddr: there lies the size of the stack, below it the return address
	subq.l	#4,sp
	rts

| runon(code, lower, size, args, n, dos): a program on a stack of its own. The registers are those that BCPL programs want, besides d0 and a0
	.globl	_runon
_runon:
	movem.l	d2-d7/a2-a6,-(sp)
	lea	-12(sp),sp		| struct StackSwapStruct
	movem.l	60(sp),a3-a4		| code, lower
	movem.l	68(sp),d2/d3/d4/a5	| size, args, n, dos
	move.l	a4,(sp)
	lea	(a4,d2.l),a2
	move.l	a2,4(sp)
	move.l	sp,-(a2)
	move.l	d2,-(a2)
	move.l	a2,8(sp)
	move.l	sp,a0
	move.l	4.w,a6
	jsr	-732(a6)		| StackSwap()
	move.l	ThisTask(a6),a0
	move.l	sp,176(a0)
	move.l	58(a0),a1		| tc_SPLower: a stack of BCPL grows upwards from there
	move.l	d4,d0
	move.l	a3,d1
	move.l	d3,a0
	move.l	a3,a4
	subq.l	#4,d1
	move.l	d1,a3
	move.l	d1,d7
	lsr.l	#2,d1			| the BPTR of the segment
	movem.l	42(a5),a2/a5/a6
	jsr	(a4)
	move.l	d0,d2
	move.l	4(sp),a0
	move.l	4.w,a6
	jsr	-732(a6)
	move.l	d2,d0
	lea	12(sp),sp
	movem.l	(sp)+,d2-d7/a2-a6
	rts

| the first and the last steps of a process
	.globl	_noseg
	.balign	4
_noseg:	.long	0,2,0
	.globl	_bcplkid, _bcpljsr, _bcplrts, _filefunc, _bufin, _bufout
_bcplkid:				| a process in BCPL begins: d1 the packet, a1 its stack, a2 the global vector
	lea	-12(sp),sp
	move.l	sp,a0
	bsr.w	dosbase
	move.l	a6,-(sp)
	move.l	a0,-(sp)
	jsr	_o_bcpl
	addq.l	#8,sp
	move.l	d0,a4
	move.l	(sp)+,d1
	move.l	(sp)+,a1
	move.l	(sp)+,a2
	lea	_bcpljsr(pc),a5
	lea	_bcplrts(pc),a6
	sub.l	a0,a0
	moveq	#12,d0
	jsr	(a5)
	moveq	#0,d0
	rts
_bcpljsr:				| calls a4, d0 bytes further up on its stack. Programs also call 16 and 18 bytes behind it
	move.l	a1,-12(a1,d0.l)
	add.l	d0,a1
	move.l	(sp)+,a3
	movem.l	a3/a4,-8(a1)
	bra.s	2f
	bra.s	3f			| +16: d1 = d1 * d2
	movem.l	d0/d3/a2/a6,-(sp)	| +18: d1 = d1 / d2, d2 the rest
	move.w	#-150,a2
1:	bsr.w	dosbase
	move.l	62(a6),a6		| dl_UtilityBase
	move.l	d1,d0
	move.l	d2,d1
	beq.s	5f
	jsr	(a6,a2.w)
4:	move.l	d1,d2
	move.l	d0,d1
	movem.l	(sp)+,d0/d3/a2/a6
	rts
5:	cmp.w	#-138,a2		| n / 0 is 0, the rest n
	beq.s	6f
	move.l	d0,d1
6:	moveq	#0,d0
	bra.s	4b
2:	movem.l	d1-d4,(a1)
	jmp	(a4)
3:	movem.l	d0/d3/a2/a6,-(sp)
	move.w	#-138,a2
	bra.s	1b
| the entries of the kernel: the number is where the call came from
	.globl	_kernelstubs, _kernelseg, _lvocall, _lvodos, _bcplstop
	.balign	4
_kernelstubs:
	.rept	185
	bsr.w	1f
	.endr
1:	move.l	(sp)+,d0
	sub.l	#_kernelstubs+4,d0
	lsr.l	#2,d0
	sub.w	#34,d0			| KERNEL_LOW
	cmp.w	#17,d0
	beq.s	3f
	cmp.w	#18,d0
	beq.s	4f
	cmp.w	#3,d0
	blt.s	5f
	cmp.w	#5,d0
	ble.s	6f
5:	movem.l	d2-d7/a1/a2/a5/a6,-(sp)
	bsr.w	dosbase
	ext.l	d0
	move.l	a6,-(sp)
	move.l	a2,-(sp)
	move.l	a1,-(sp)
	move.l	d0,-(sp)
	jsr	_o_kernel
	lea	16(sp),sp
	move.l	d0,d1
	movem.l	(sp)+,d2-d7/a1/a2/a5/a6
2:	sub.l	a0,a0
	jmp	(a6)
3:	move.l	-12(a1),d1		| level(): the stack of who called
	jmp	(a6)
4:	move.l	d1,a1			| longjump(level, label)
	move.l	-4(a1),a4
	sub.l	a0,a0
	move.l	d2,-(sp)
	rts
6:	move.w	d0,d3			| 3 to 5: product, quotient, rest
	cmp.w	#3,d3
	bne.s	7f
	jsr	16(a5)
	jmp	(a6)
7:	jsr	18(a5)
	cmp.w	#4,d3
	beq.s	8f
	move.l	d2,d1
8:	jmp	(a6)
	.balign	4
_kernelseg:				| looks like a segment in BCPL without any globals; it stands for ours
	.long	0,2,150
_lvocall:				| (base, offset, d0, d1, a0, a1, a2)
	movem.l	d2-d7/a2-a6,-(sp)
	movem.l	48(sp),d2/d3
	movem.l	56(sp),d0/d1/a0/a1/a2
	move.l	d2,a6
	jsr	(a6,d3.w)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
_lvodos:				| (offset, d1 to d4, dos)
	movem.l	d2-d5/a6,-(sp)
	movem.l	24(sp),d0-d4/a6
	jsr	(a6,d0.w)
	movem.l	(sp)+,d2-d5/a6
	rts
_bcplstop:
	move.l	4(sp),d1
	bra.w	_p_Exit
_bcplrts:
	movem.l	-12(a1),a1/a3
	move.l	-4(a1),a4
	jmp	(a3)
_filefunc:				| what 3.1 has in a file handle, see bufset in dos.h: not called
	moveq	#-1,d0
_bufin:	rts
_bufout:
	rts

	.globl	_kidstart, _kidend, _callexit
_kidstart:
	bsr.w	dosbase
	move.l	a6,-(sp)
	move.l	4.w,a0
	move.l	ThisTask(a0),-(sp)
	jsr	_o_begin
	addq.l	#8,sp
	move.l	d0,-(sp)		| rts goes there
	move.l	4.w,a0
	move.l	ThisTask(a0),a0
	move.l	204(a0),d0		| pr_Arguments
	move.l	d0,a0
	beq.s	2f
1:	tst.b	(a0)+
	bne.s	1b
	subq.l	#1,a0
	exg	d0,a0
	sub.l	a0,d0
2:	moveq	#0,d1
	sub.l	a1,a1
	sub.l	a6,a6
	rts
_kidend:
	move.l	d0,d2
	bsr.w	dosbase
	move.l	a6,-(sp)
	move.l	d2,-(sp)
	jsr	_o_finish		| does not come back
dosbase:				| in a6
	move.l	4.w,a6
	move.l	ThisTask(a6),a6
	move.l	256(a6),a6		| OWN in run.c
	rts
_callexit:				| (code, d0, d1)
	move.l	4(sp),a0
	movem.l	8(sp),d0-d1
	movem.l	d2-d7/a2-a6,-(sp)
	jsr	(a0)
	movem.l	(sp)+,d2-d7/a2-a6
	rts

| tc_TrapCode of a process: the number of the trap is on the supervisor stack, behind it the frame
	.globl	_trapcode
_trapcode:
	move.l	d0,-(sp)
	move.l	a0,-(sp)
	move.l	4.w,a0
	btst	#0,297(a0)		| AFB_68010: the frame begins with the status register
	bne.s	1f
	move.l	8(sp),d0
	subq.l	#4,d0			| 2 and 3 on the 68000: eight bytes in front of it
	bcc.s	1f
	move.w	20(sp),d0
	bra.s	2f
1:	move.w	12(sp),d0
2:	btst	#13,d0
	beq.s	3f
	move.l	304(a0),-(sp)		| it was not the program but the system: exec's own way, SysBase->TaskTrapCode
	move.l	4(sp),a0
	move.l	8(sp),d0
	move.l	(sp),8(sp)
	addq.l	#8,sp
	rts
3:	move.l	8(sp),d2		| the program ends here, so its registers are free
	move.l	54(a0),sp		| SysStkUpper: whatever the frame looked like
	btst	#0,297(a0)
	beq.s	4f
	clr.w	-(sp)
4:	pea	crashed(pc)
	clr.w	-(sp)
	rte
crashed:				| the program's stack may be the reason
	move.l	4.w,a6
	move.l	ThisTask(a6),a3
	move.l	62(a3),sp		| tc_SPUpper
	move.l	#8000,d0
	moveq	#1,d1
	jsr	-198(a6)		| AllocMem()
	tst.l	d0
	beq.s	1f
	jsr	-120(a6)		| Disable(), keeps d0
	move.l	d0,58(a3)
	add.l	#8000,d0
	move.l	d0,62(a3)
	move.l	d0,sp
	jsr	-126(a6)
1:	move.l	d2,-(sp)
	jsr	_o_crashed

	.macro	file name, regs, n		| the first one is a file handle
	.globl	_p_\name
_p_\name:
	lsl.l	#2,d1
	movem.l	\regs,-(sp)
	jsr	_o_\name
	lea	\n(sp),sp
	rts
	.endm
	.macro	filb name, regs, n		| and it wants the library
	.globl	_p_\name
_p_\name:
	jbsr	base
	lsl.l	#2,d1
	movem.l	\regs,-(sp)
	jsr	_o_\name
	lea	\n(sp),sp
	rts
	.endm
	filb	Read, d1-d3/a6, 16
	filb	Write, d1-d3/a6, 16
	file	WaitForChar, d1-d2, 8
	file	SetMode, d1-d2, 8
	file	IsInteractive, d1, 4
	file	SetFileSize, d1-d3, 12
	filb	DupLockFromFH, d1/a6, 8
	filb	ParentOfFH, d1/a6, 8
	filb	ExamineFH, d1-d2/a6, 12
	filb	NameFromFH, d1-d3/a6, 16
	filb	UnGetC, d1-d2/a6, 12
	filb	FGets, d1-d3/a6, 16
	filb	FRead, d1-d4/a6, 20
	filb	FPuts, d1-d2/a6, 12
	filb	FWrite, d1-d4/a6, 20
	filb	Flush, d1/a6, 8
	filb	Seek, d1-d3/a6, 16
	filb	Close, d1/a6, 8
	filb	SetVBuf, d1-d4/a6, 20
	filb	VFPrintf, d1-d3/a6, 16
	filb	VFWritef, d1-d3/a6, 16

	.macro	setany name, type
	.globl	_p_\name
_p_\name:
	jbsr	base
	move.l	a6,-(sp)
	pea	\type
	movem.l	d1-d2,-(sp)
	jsr	_o_SetAny
	lea	16(sp),sp
	rts
	.endm
	setany	SetProtection, 21
	setany	SetFileDate, 34
	setany	SetOwner, 1036

| the ones that write to Output(): in the order that the call with a file wants
	.globl	_p_PrintFault, _p_PutStr, _p_WriteChars, _p_VPrintf
_p_PrintFault:
	jbsr	base
	movem.l	d1-d2/a6,-(sp)
	jsr	_o_PrintFault
	lea	12(sp),sp
	rts
output:					| Output() as an address in d0
	move.l	4.w,a0
	move.l	ThisTask(a0),a0
	move.l	160(a0),d0
	lsl.l	#2,d0
	rts
_p_PutStr:
	jbsr	base
	bsr.s	output
	move.l	a6,-(sp)
	move.l	d1,-(sp)
	move.l	d0,-(sp)
	jsr	_o_FPuts
	lea	12(sp),sp
	rts
_p_WriteChars:
	jbsr	base
	bsr.s	output
	move.l	a6,-(sp)
	move.l	d2,-(sp)
	pea	1.w
	move.l	d1,-(sp)
	move.l	d0,-(sp)
	jsr	_o_FWrite
	lea	20(sp),sp
	rts
_p_VPrintf:
	jbsr	base
	bsr.s	output
	movem.l	d1-d2/a6,-(sp)
	move.l	d0,-(sp)
	jsr	_o_VFPrintf
	lea	16(sp),sp
	rts

	.globl	_fmtput				| for RawDoFmt(): the character d0 to the struct Fmt a3
_fmtput:
	move.l	(a3),a0
	move.b	d0,(a0)+
	move.l	a0,(a3)
	cmp.l	4(a3),a0
	bcs.s	1f
	move.l	a3,-(sp)
	jsr	_fmtfull
	addq.l	#4,sp
1:	rts

| one character, as long as the buffer has it, or has room for it: then no C
	.globl	_p_FGetC, _p_FPutC
_p_FGetC:
	lsl.l	#2,d1
	move.l	d1,a0
	beq.s	1f			| no file at all: a Shell without an input
	move.l	32(a0),d0		| fh_Func3
	cmp.l	_bufset+12,d0		| writing?
	beq.s	1f
	move.l	16(a0),d0		| fh_Pos
	bmi.s	1f
	cmp.l	20(a0),d0		| fh_End
	bge.s	1f
	addq.l	#1,16(a0)
	move.l	12(a0),a1		| fh_Buf
	add.l	a1,a1
	add.l	a1,a1
	add.l	d0,a1
	moveq	#0,d0
	move.b	(a1),d0
	rts
1:	jbsr	base
	movem.l	d1/a6,-(sp)
	jsr	_o_FGetC
	addq.l	#8,sp
	tst.l	d0			| the flags, as in 3.1
	rts
_p_FPutC:
	lsl.l	#2,d1
	move.l	d1,a0
	beq.s	1f
	move.l	32(a0),d0
	cmp.l	_bufset+12,d0
	bne.s	1f
	tst.l	4(a0)			| fh_Port: a console wants its lines at once
	bne.s	1f
	btst	#2,3(a0)		| BUF_NONE
	bne.s	1f
	move.l	16(a0),d0
	cmp.l	20(a0),d0
	bge.s	1f
	addq.l	#1,16(a0)
	move.l	12(a0),a1
	add.l	a1,a1
	add.l	a1,a1
	move.b	d2,(a1,d0.l)
	move.l	d2,d0
	rts
1:	jbsr	base
	movem.l	d1-d2/a6,-(sp)
	jsr	_o_FPutC
	lea	12(sp),sp
	rts
