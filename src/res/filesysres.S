| SPDX-License-Identifier: MPL-2.0
| FileSystem.resource for OpenKick: the file systems the ROM has.
| Written from the NDK headers, the autodocs and tests against the original (docs/resources.md).
	.text
	moveq	#-1,d0			| not a program
	rts
romtag:	.word	0x4AFC
	.long	romtag, end
	.byte	0x01, 40, 8, 80		| COLDSTART, version, NT_RESOURCE, priority
	.long	name, id, init
name:	.asciz	"FileSystem.resource"
id:	.asciz	"filesysres 40.100 (1.1.2027) OpenKick\r\n"
	.even

| An entry ends after fse_PatchFlags, or after the last field these flags name: so did the original's
SHORT = 26
SIZE = 32 + 5 * SHORT + 42
init:	movem.l	d2/a2-a3,-(sp)
	move.l	#SIZE,d0
	move.l	#0x10001,d1		| MEMF_PUBLIC, MEMF_CLEAR
	jsr	-198(a6)		| AllocMem()
	move.l	d0,d2
	jeq	9f
	move.l	d0,a2
	lea	id(pc),a3
	move.b	#8,8(a2)		| NT_RESOURCE
	lea	name(pc),a0
	move.l	a0,10(a2)
	move.l	a3,14(a2)		| fsr_Creator
	lea	18(a2),a0		| the list, empty
	lea	22(a2),a1
	move.l	a1,(a0)
	move.l	a0,26(a2)
	lea	32(a2),a1		| the entries: DOS\1 first, so DOS\5 will stand in front; UNI\1 is the last
	move.l	#0x444F5301,d1
	moveq	#4,d0
1:	move.l	d1,14(a1)
	move.l	#0x00280001,18(a1)	| the version of the file system in the ROM
	jbsr	add
	lea	SHORT(a1),a1
	addq.l	#1,d1
	dbra	d0,1b
	move.l	#0x554E4901,14(a1)	| the A3000UX
	moveq	#8,d0
	move.l	d0,22(a1)		| only fse_Handler
	move.l	#0x80000000,38(a1)
	move.l	a3,10(a1)
	move.l	26(a2),a0		| the last one now
	move.l	a1,(a0)
	move.l	a0,4(a1)
	lea	22(a2),a0
	move.l	a0,(a1)
	move.l	a1,26(a2)
	move.l	a2,a1
	jsr	-486(a6)		| AddResource()
9:	move.l	d2,d0
	movem.l	(sp)+,d2/a2-a3
	rts
| the entry a1 to the front of the list
add:	move.l	a3,10(a1)
	move.l	18(a2),a0
	move.l	a0,(a1)
	move.l	a1,4(a0)
	lea	18(a2),a0
	move.l	a0,4(a1)
	move.l	a1,(a0)
	rts
	.even
end:
