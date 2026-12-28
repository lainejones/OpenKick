| SPDX-License-Identifier: MPL-2.0
| battclock.resource, or with MEM battmem.resource, for OpenKick: ROMTag and vectors; the rest is in batt.c.
#ifdef MEM
#define NAME "battmem.resource"
#define ID "battmem 40.100 (1.1.2027) OpenKick\r\n"
#define PRI 69
#define INIT _m_init
#else
#define NAME "battclock.resource"
#define ID "battclock 40.100 (1.1.2027) OpenKick\r\n"
#define PRI 70
#define INIT _c_init
#endif
	.text
	moveq	#-1,d0			| not a program
	rts
romtag:	.word	0x4AFC
	.long	romtag, _k_end
	.byte	0x81, 40, 8, PRI	| AUTOINIT and COLDSTART, version, NT_RESOURCE, priority
	.long	_b_name, _b_id, init
	.globl	_b_name
	.globl	_b_id
_b_name: .asciz	NAME
_b_id:	.asciz	ID
	.even
init:	.long	BATTSIZE, vectors, 0, INIT
#ifdef MEM
vectors: .long	_m_ObtainBattSemaphore, _m_ReleaseBattSemaphore, _m_ReadBattMem, _m_WriteBattMem, -1
#else
vectors: .long	_c_ResetBattClock, _c_ReadBattClock, _c_WriteBattClock, null, null, null, -1
null:	moveq	#0,d0
	rts
#endif
