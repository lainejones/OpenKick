| SPDX-License-Identifier: MPL-2.0
| dos.library in the ROM: the tag, the table of the calls. rt_Init is jumped to by the start block of a disk or by strap, see start.c
	.text

	moveq	#-1,d0			| not a program
	rts

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_k_end
	.byte	0			| not started at reset
	.byte	40			| version
	.byte	9			| NT_LIBRARY
	.byte	-120
	.long	_libname
	.long	_libid
	.long	_o_start

	.globl	_libname, _libid, _vectors
_libname:	.asciz	"dos.library"
_libid:	.asciz	"dos 40.100 (1.1.2027) OpenKick\r\n"
	.even
null:	moveq	#0,d0
	rts
open:	move.l	a6,d0
	addq.w	#1,32(a6)
	rts
close:	subq.w	#1,32(a6)
	moveq	#0,d0
	rts

| the calls of 1.x: programs of that time also take the result from d1, where BCPL has it. 3.1 still does that
	.macro	old name
old_\name:
	jbsr	_p_\name
	move.l	d0,d1
	rts
	.endm
	old	Open
	old	Close
	old	Read
	old	Write
	old	Input
	old	Output
	old	Seek
	old	DeleteFile
	old	Rename
	old	Lock
	old	UnLock
	old	DupLock
	old	Examine
	old	ExNext
	old	Info
	old	CreateDir
	old	CurrentDir
	old	IoErr
	old	CreateProc
	old	LoadSeg
	old	UnLoadSeg
	old	DeviceProc
	old	SetComment
	old	SetProtection
	old	DateStamp
	old	Delay
	old	WaitForChar
	old	ParentDir
	old	IsInteractive
	old	Execute

_vectors:
	.long	open, close, null, null
	.long	old_Open, old_Close, old_Read, old_Write, old_Input, old_Output		| -30
	.long	old_Seek, old_DeleteFile, old_Rename, old_Lock, old_UnLock, old_DupLock		| -66
	.long	old_Examine, old_ExNext, old_Info, old_CreateDir, old_CurrentDir, old_IoErr		| -102
	.long	old_CreateProc, _p_Exit, old_LoadSeg, old_UnLoadSeg, null, null		| -138
	.long	old_DeviceProc, old_SetComment, old_SetProtection, old_DateStamp, old_Delay, old_WaitForChar		| -174
	.long	old_ParentDir, old_IsInteractive, old_Execute, _p_AllocDosObject, _p_FreeDosObject, _p_DoPkt		| -210
	.long	_p_SendPkt, _p_WaitPkt, _p_ReplyPkt, _p_AbortPkt, _p_LockRecord, _p_LockRecords		| -246
	.long	_p_UnLockRecord, _p_UnLockRecords, _p_SelectInput, _p_SelectOutput, _p_FGetC, _p_FPutC		| -282
	.long	_p_UnGetC, _p_FRead, _p_FWrite, _p_FGets, _p_FPuts, _p_VFWritef		| -318
	.long	_p_VFPrintf, _p_Flush, _p_SetVBuf, _p_DupLockFromFH, _p_OpenFromLock, _p_ParentOfFH		| -354
	.long	_p_ExamineFH, _p_SetFileDate, _p_NameFromLock, _p_NameFromFH, _p_SplitName, _p_SameLock		| -390
	.long	_p_SetMode, _p_ExAll, _p_ReadLink, _p_MakeLink, _p_ChangeMode, _p_SetFileSize		| -426
	.long	_p_SetIoErr, _p_Fault, _p_PrintFault, _p_ErrorReport, null, _p_Cli		| -462
	.long	_p_CreateNewProc, _p_RunCommand, _p_GetConsoleTask, _p_SetConsoleTask, _p_GetFileSysTask, _p_SetFileSysTask		| -498
	.long	_p_GetArgStr, _p_SetArgStr, _p_FindCliProc, _p_MaxCli, _p_SetCurrentDirName, _p_GetCurrentDirName		| -534
	.long	_p_SetProgramName, _p_GetProgramName, _p_SetPrompt, _p_GetPrompt, _p_SetProgramDir, _p_GetProgramDir		| -570
	.long	_p_SystemTagList, _p_AssignLock, _p_AssignLate, _p_AssignPath, _p_AssignAdd, _p_RemAssignList		| -606
	.long	_p_GetDeviceProc, _p_FreeDeviceProc, _p_LockDosList, _p_UnLockDosList, _p_AttemptLockDosList, _p_RemDosEntry		| -642
	.long	_p_AddDosEntry, _p_FindDosEntry, _p_NextDosEntry, _p_MakeDosEntry, _p_FreeDosEntry, _p_IsFileSystem		| -678
	.long	_p_Format, _p_Relabel, _p_Inhibit, _p_AddBuffers, _p_CompareDates, _p_DateToStr		| -714
	.long	_p_StrToDate, _p_InternalLoadSeg, _p_InternalUnLoadSeg, _p_NewLoadSeg, _p_AddSegment, _p_FindSegment		| -750
	.long	_p_RemSegment, _p_CheckSignal, _p_ReadArgs, _p_FindArg, _p_ReadItem, _p_StrToLong		| -786
	.long	_p_MatchFirst, _p_MatchNext, _p_MatchEnd, _p_ParsePattern, _p_MatchPattern, null		| -822
	.long	_p_FreeArgs, null, _p_FilePart, _p_PathPart, _p_AddPart, _p_StartNotify		| -858
	.long	_p_EndNotify, _p_SetVar, _p_GetVar, _p_DeleteVar, _p_FindVar, _p_CliInit		| -894
	.long	_p_CliInitNewcli, _p_CliInitRun, _p_WriteChars, _p_PutStr, _p_VPrintf, null		| -930
	.long	_p_ParsePatternNoCase, _p_MatchPatternNoCase, _p_GetText, _p_SameDevice, _p_ExAllEnd, _p_SetOwner		| -966
	.long	null, null, null, null, null, null		| -1002
	.long	null, null		| -1038
	.long	-1
