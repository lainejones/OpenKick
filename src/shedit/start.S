| SPDX-License-Identifier: MPL-2.0
| L:Shell-Edit: started as a command it only gives 20 back; the Shell looks for the mark and calls what is behind it, LONG edit(struct EditCall *)
	.text
	moveq	#20,d0
	rts
	.long	0x53484544
	jmp	_ed_call
