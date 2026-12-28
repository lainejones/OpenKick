| SPDX-License-Identifier: MPL-2.0
| ramlib: ROMTag and the vectors of exec.library that it takes over. The rest is in ramlib.c.
| RTF_AFTERDOS: dos.library starts it when LIBS: and DEVS: exist, before openkick.boot (-110) and the Startup-Sequence.
	.text
	moveq	#-1,d0				| not a program
	rts

	.globl	_romtag
_romtag:
	.word	0x4AFC
	.long	_romtag
	.long	_r_end
	.byte	0x04				| RTF_AFTERDOS
	.byte	40				| version
	.byte	0				| NT_UNKNOWN
	.byte	-100				| priority
	.long	_r_name
	.long	id
	.long	_r_init

	.globl	_r_name
_r_name: .asciz	"ramlib"
id:	.asciz	"ramlib 40.100 (1.1.2027) OpenKick\r\n"
	.even

| struct Library *OpenLibrary(a1 name, d0 version)
	.globl	_v_openlib, _v_opendev, _v_closelib, _v_closedev, _v_remlib, _v_remdev, _r_oldlib, _r_olddev
_v_openlib:
	move.l	d0,-(sp)
	move.l	a1,-(sp)
	jsr	_r_openlib
	addq.l	#8,sp
	tst.l	d0
	rts

| BYTE OpenDevice(a0 name, d0 unit, a1 io, d1 flags)
_v_opendev:
	move.l	d1,-(sp)
	move.l	a1,-(sp)
	move.l	d0,-(sp)
	move.l	a0,-(sp)
	jsr	_r_opendev
	lea	16(sp),sp
	rts

| what these give back is a list of segments, for dos.library. No library, no device: nothing to do
_v_closelib:
	moveq	#4,d0
	bra	1f
_v_remlib:
	moveq	#12,d0
	bra	1f
_v_remdev:
	moveq	#16,d0
1:	move.l	a1,d1
	beq	9f
2:	move.l	564(a6),a0			| ex_RamLibPrivate, struct R
	move.l	(a0,d0.w),a0
	jsr	(a0)
	tst.l	d0
	beq	9f
	move.l	d0,-(sp)
	jsr	_r_unload
	move.l	(sp)+,d0
	rts
9:	moveq	#0,d0
	rts
_v_closedev:
	move.l	a1,d1
	beq	9b
	move.l	20(a1),d1			| io_Device: 0 or -1, not open
	beq	9b
	addq.l	#1,d1
	beq	9b
	moveq	#8,d0
	bra	2b

| exec's own: r_oldlib(f, name, version), r_olddev(f, name, unit, io, flags)
_r_oldlib:
	move.l	a6,-(sp)
	move.l	8(sp),a0
	move.l	12(sp),a1
	move.l	16(sp),d0
	move.l	4.w,a6
	jsr	(a0)
	move.l	(sp)+,a6
	rts
_r_olddev:
	movem.l	a2/a6,-(sp)
	move.l	12(sp),a2
	move.l	16(sp),a0
	move.l	20(sp),d0
	move.l	24(sp),a1
	move.l	28(sp),d1
	move.l	4.w,a6
	jsr	(a2)
	movem.l	(sp)+,a2/a6
	rts

| ULONG r_expunge(struct Library *l)
	.globl	_r_expunge
_r_expunge:
	move.l	a6,-(sp)
	move.l	8(sp),a6
	jsr	-18(a6)
	move.l	(sp)+,a6
	rts

| the memory handler: a0 struct MemHandlerData, d0 the answer
	.globl	_r_handler
_r_handler:
	move.l	a0,-(sp)
	jsr	_r_flush
	addq.l	#4,sp
	rts
