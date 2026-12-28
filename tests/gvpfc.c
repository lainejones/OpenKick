/* SPDX-License-Identifier: MPL-2.0 */
/* gvpfc: which kind of access does a GVP A530 show from RAM at $F80000? Reads one ROM long as data and as program, user and supervisor (MOVES), while
 * the same long in the copy at $980000 is changed for a moment. Run it with GvpCpuCtrl FASTROM on. */
#include <exec/types.h>
#include <proto/exec.h>
#include <stdio.h>
ULONG r[10];
extern void fc(void);
__asm__(
"	.text\n	.even\n	.globl _fc\n_fc:\n	movem.l d2/a2,-(sp)\n"
"	lea _r,a0\n	lea 0xFC0000,a1\n	lea 0x9C0000,a2\n"
"	movec cacr,d2\n	move.l d2,-(sp)\n	move.l #0x0808,d0\n	movec d0,cacr\n"      /* both caches off and empty */
"	moveq #1,d0\n	bsr 1f\n	moveq #2,d0\n	bsr 1f\n	moveq #5,d0\n	bsr 1f\n	moveq #6,d0\n	bsr 1f\n"
"	move.l (sp)+,d2\n	or.l #0x0808,d2\n	movec d2,cacr\n	movem.l (sp)+,d2/a2\n	rte\n"
"1:	movec d0,sfc\n	moves.l (a1),d1\n	move.l d1,(a0)+\n	not.l (a2)\n	nop\n	moves.l (a1),d1\n	move.l d1,(a0)+\n	not.l (a2)\n	nop\n	rts\n");
int main(void)
{
    static const char *n[] = { "user data", "user program", "supervisor data", "supervisor program" };
    ULONG i;
    if (!TypeOfMem((APTR)0x980000)) { printf("no memory at $980000\n"); return 10; }
    Disable();
    Supervisor((ULONG (*)())fc);
    Enable();
    for (i = 0; i < 4; i++) printf("%-19s %08x, copy changed: %08x  %s\n", n[i], r[2 * i], r[2 * i + 1], r[2 * i] != r[2 * i + 1] ? "FROM RAM" : "from the ROM");
    return 0;
}
