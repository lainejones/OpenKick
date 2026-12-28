| SPDX-License-Identifier: MPL-2.0
| graphics.library: a layer's lock. a5 = layer; no register changes, only the result of the attempt
	.text
	.even
	.globl	_g_LockLayerRom, _g_UnlockLayerRom, _g_AttemptLockLayerRom
	lock = 72
_g_LockLayerRom:
	movem.l	%d0-%d1/%a0-%a1/%a6,-(%sp)
	lea	lock(%a5),%a0
	move.l	4.w,%a6
	jsr	-564(%a6)		| ObtainSemaphore
	movem.l	(%sp)+,%d0-%d1/%a0-%a1/%a6
	rts
_g_UnlockLayerRom:
	movem.l	%d0-%d1/%a0-%a1/%a6,-(%sp)
	lea	lock(%a5),%a0
	move.l	4.w,%a6
	jsr	-570(%a6)		| ReleaseSemaphore
	movem.l	(%sp)+,%d0-%d1/%a0-%a1/%a6
	rts
_g_AttemptLockLayerRom:
	movem.l	%d1/%a0-%a1/%a6,-(%sp)
	lea	lock(%a5),%a0
	move.l	4.w,%a6
	jsr	-576(%a6)		| AttemptSemaphore
	movem.l	(%sp)+,%d1/%a0-%a1/%a6
	rts
