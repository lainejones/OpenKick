| SPDX-License-Identifier: MPL-2.0
| void cr_get(ULONG *r), cr_set(ULONG *r): r[0] = PCR (68060 only), r[1] = CACR. Called through ok_super.
	.text
	.globl	_cr_get, _cr_set
_cr_get:
	tst.l	8(a0)				| r[2]: is a 68060
	beq.s	1f
	.word	0x4E7A, 0x0808			| movec pcr,d0
	move.l	d0,(a0)
1:	.word	0x4E7A, 0x0002			| movec cacr,d0
	move.l	d0,4(a0)
	rts
_cr_set:
	tst.l	8(a0)
	beq.s	1f
	move.l	(a0),d0
	.word	0x4E7B, 0x0808
1:	.word	0xF4F8				| cpusha bc
	move.l	4(a0),d0
	.word	0x4E7B, 0x0002
	rts