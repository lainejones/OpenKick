| SPDX-License-Identifier: MPL-2.0
| made by tools/ftrcoef.py: do not edit

| P_SIN: largest error 2 ^ -37.1; the result is 2 ^ -1 too large
	.macro	P_SIN
	move.w	#0xa5e4,%d0
	mulu.w	%d5,%d0
	lsr.l	#7,%d0
	neg.l	%d0
	add.l	#0x99654ebd,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#6,%d0
	neg.l	%d0
	add.l	#0xa335dd64,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#5,%d2
	move.l	#0xa55de72b,%d0
	sub.l	%d2,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#3,%d2
	move.l	#0xc90fdaa2,%d0
	sub.l	%d2,%d0
	.endm

| P_COS: largest error 2 ^ -42.0; the result is 2 ^ 0 too large
	.macro	P_COS
	move.w	#0xd0f4,%d0
	mulu.w	%d5,%d0
	lsr.l	#8,%d0
	neg.l	%d0
	add.l	#0x787b1c64,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#6,%d0
	neg.l	%d0
	add.l	#0xaae9e0e2,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#6,%d0
	neg.l	%d0
	add.l	#0x81e0f83f,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#4,%d2
	move.l	#0x9de9e64e,%d0
	sub.l	%d2,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#1,%d2
	moveq	#0,%d0
	sub.l	%d2,%d0
	.endm

| P_ATAN: largest error 2 ^ -32.2; the result is 2 ^ 0 too large
	.macro	P_ATAN
	move.w	#0x8fa8,%d0
	mulu.w	%d5,%d0
	lsr.l	#6,%d0
	neg.l	%d0
	add.l	#0xccc8df6f,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#7,%d0
	neg.l	%d0
	add.l	#0xaaaaaa3b,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#7,%d2
	moveq	#0,%d0
	sub.l	%d2,%d0
	.endm

| P_SINH: largest error 2 ^ -44.2; the result is 2 ^ -1 too large
	.macro	P_SINH
	move.w	#0xb9fd,%d0
	mulu.w	%d5,%d0
	lsr.l	#8,%d0
	add.l	#0xd00c14a2,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#8,%d0
	add.l	#0x888888dd,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#6,%d2
	move.l	#0xaaaaaaab,%d0
	add.l	%d2,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#5,%d2
	move.l	#0x80000000,%d0
	add.l	%d2,%d0
	.endm

| P_EXP: largest error 2 ^ -36.5; the result is 2 ^ 0 too large
	.macro	P_EXP
	move.w	#0x9ef5,%d0
	mulu.w	%d5,%d0
	lsr.l	#7,%d0
	add.l	#0xe3568ef4,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#8,%d0
	add.l	#0x7afef856,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#6,%d2
	move.l	#0xb17217f8,%d0
	add.l	%d2,%d0
	.endm

| P_LOGP: largest error 2 ^ -36.4; the result is 2 ^ -1 too large
	.macro	P_LOGP
	move.w	#0xd42f,%d0
	mulu.w	%d5,%d0
	lsr.l	#4,%d0
	neg.l	%d0
	add.l	#0x7bbe5e8e,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#3,%d0
	neg.l	%d0
	add.l	#0x93bb1775,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#3,%d0
	neg.l	%d0
	add.l	#0xb8a9e9f5,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#4,%d0
	neg.l	%d0
	add.l	#0x7b1c2776,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#3,%d2
	move.l	#0xb8aa3b2e,%d0
	sub.l	%d2,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#4,%d2
	move.l	#0xb8aa3b29,%d0
	sub.l	%d2,%d0
	.endm

| P_LOGM: largest error 2 ^ -36.4; the result is 2 ^ -1 too large
	.macro	P_LOGM
	move.w	#0xd429,%d0
	mulu.w	%d5,%d0
	lsr.l	#4,%d0
	add.l	#0x7bbe5e8e,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#3,%d0
	add.l	#0x93bb1d3a,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#3,%d0
	add.l	#0xb8a9e9f5,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#4,%d0
	add.l	#0x7b1c2775,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#3,%d2
	move.l	#0xb8aa3b2e,%d0
	add.l	%d2,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#4,%d2
	move.l	#0xb8aa3b29,%d0
	add.l	%d2,%d0
	.endm

| P_POWP: largest error 2 ^ -37.4; the result is 2 ^ 0 too large
	.macro	P_POWP
	move.w	#0xd349,%d0
	mulu.w	%d5,%d0
	lsr.l	#4,%d0
	neg.l	%d0
	add.l	#0x7b3ecf28,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#3,%d0
	neg.l	%d0
	add.l	#0x93bb5fa4,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#3,%d0
	neg.l	%d0
	add.l	#0xb8aa37e9,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#4,%d2
	move.l	#0x7b1c2771,%d0
	sub.l	%d2,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#3,%d2
	move.l	#0xb8aa3b29,%d0
	sub.l	%d2,%d0
	.endm

| P_POWM: largest error 2 ^ -37.4; the result is 2 ^ 0 too large
	.macro	P_POWM
	move.w	#0xd349,%d0
	mulu.w	%d5,%d0
	lsr.l	#4,%d0
	add.l	#0x7b3ecf28,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#3,%d0
	add.l	#0x93bb5fa4,%d0
	swap	%d0
	mulu.w	%d5,%d0
	lsr.l	#3,%d0
	add.l	#0xb8aa37e9,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#4,%d2
	move.l	#0x7b1c2771,%d0
	add.l	%d2,%d0
	MULH	%d0,%d4,%d2,%d3
	lsr.l	#3,%d2
	move.l	#0xb8aa3b29,%d0
	add.l	%d2,%d0
	.endm

	.macro	TABLES
t_exp:					| 2 ^ (i / 32 - 1)
	.long	0x80000000, 0x82cd8699, 0x85aac368, 0x88980e81
	.long	0x8b95c1e4, 0x8ea4398b, 0x91c3d374, 0x94f4efa9
	.long	0x9837f052, 0x9b8d39ba, 0x9ef53261, 0xa2704303
	.long	0xa5fed6aa, 0xa9a15ab5, 0xad583eea, 0xb123f582
	.long	0xb504f334, 0xb8fbaf47, 0xbd08a39f, 0xc12c4cca
	.long	0xc5672a11, 0xc9b9bd86, 0xce248c15, 0xd2a81d92
	.long	0xd744fccb, 0xdbfbb798, 0xe0ccdeec, 0xe5b906e7
	.long	0xeac0c6e8, 0xefe4b99c, 0xf5257d15, 0xfa83b2db
t_atan:					| atan(i / 8)
	.long	0x00000000, 0x1fd5ba9b, 0x3eb6ebf2, 0x5bd86508, 0x76b19c16, 0x8f005d5f, 0xa4bc7d19, 0xb8053e2c, 0xc90fdaa2
t_log:					| for a mantissa from (32 + i) / 64: 1 - log2(c / 128) in 48 bits, c near 128 / mantissa
	.long	0x00000000, 0x00000100
	.long	0x00000000, 0x00000100
	.long	0x1c7b528b, 0x70f200ed
	.long	0x25f3c65a, 0xb7fc00e7
	.long	0x31513015, 0x7f7a00e0
	.long	0x3b5845a7, 0xc88400da
	.long	0x43ea1201, 0x12cd00d5
	.long	0x4e77a385, 0x567e00cf
	.long	0x577f73c7, 0xbab800ca
	.long	0x60c13643, 0x047f00c5
	.long	0x6854bc50, 0xa60700c1
	.long	0x7206770b, 0x518000bc
	.long	0x79f7d7f9, 0x4e2b00b8
	.long	0x8215ea5c, 0xd3e500b4
	.long	0x8a62b07f, 0x345800b0
	.long	0x92e05023, 0x1df500ac
	.long	0x995ff71b, 0x877300a9
	.long	0xa238b516, 0x041300a5
	.long	0xa8ff9718, 0x10a600a2
	.long	0xafe6e713, 0x93ef009f
	.long	0xb6efe153, 0xc7e3009c
	.long	0xbe1bd491, 0x3f400099
	.long	0xc56c2367, 0x9b4d0096
	.long	0xca6143a4, 0x96270094
	.long	0xd1f17a56, 0x21fb0091
	.long	0xd9aa2c3b, 0x0ea4008e
	.long	0xdee74ee6, 0x4b0c008c
	.long	0xe437bdbf, 0x5254008a
	.long	0x00000000, 0x00000080
	.long	0x00000000, 0x00000080
	.long	0x00000000, 0x00000080
	.long	0x00000000, 0x00000080
t_root:					| 256 sqrt((64 + i) / 256)
	.byte	128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143
	.byte	144, 144, 145, 146, 147, 148, 149, 150, 151, 151, 152, 153, 154, 155, 156, 156
	.byte	157, 158, 159, 160, 160, 161, 162, 163, 164, 164, 165, 166, 167, 167, 168, 169
	.byte	170, 170, 171, 172, 173, 173, 174, 175, 176, 176, 177, 178, 179, 179, 180, 181
	.byte	181, 182, 183, 183, 184, 185, 186, 186, 187, 188, 188, 189, 190, 190, 191, 192
	.byte	192, 193, 194, 194, 195, 196, 196, 197, 198, 198, 199, 200, 200, 201, 201, 202
	.byte	203, 203, 204, 205, 205, 206, 206, 207, 208, 208, 209, 210, 210, 211, 211, 212
	.byte	213, 213, 214, 214, 215, 216, 216, 217, 217, 218, 219, 219, 220, 220, 221, 221
	.byte	222, 223, 223, 224, 224, 225, 225, 226, 227, 227, 228, 228, 229, 229, 230, 230
	.byte	231, 232, 232, 233, 233, 234, 234, 235, 235, 236, 237, 237, 238, 238, 239, 239
	.byte	240, 240, 241, 241, 242, 242, 243, 243, 244, 244, 245, 246, 246, 247, 247, 248
	.byte	248, 249, 249, 250, 250, 251, 251, 252, 252, 253, 253, 254, 254, 255, 255, 255
t_2pi:	.long	0, 0			| 2 / pi, after 64 zeros
	.long	0xa2f9836e, 0x4e441529, 0xfc2757d1, 0xf534ddc0, 0xdb629599
	.endm
	.macro	MOREPI				| for exponents up to 128
	.long	0x3c439041
	.endm
