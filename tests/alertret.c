/* SPDX-License-Identifier: MPL-2.0
 * alertret - does a recoverable Alert() come back, with the registers it has to keep? (issue 3). Nobody presses a button: the picture goes by itself after some seconds. Also without a task's
 * registers disturbed when called with a5 in use. Writes Test:alertret.txt */
#include <exec/alerts.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
ULONG before[11], after[11];
extern void call(void);
__asm("	.text\n	.even\n	.globl	_call\n_call:	movem.l d2-d7/a2-a6,-(sp)\n	move.l	4.w,a6\n	move.l	#0x22222222,d2\n	move.l	#0x33333333,d3\n	move.l	#0x44444444,d4\n	move.l	#0x55555555,d5\n	move.l	#0x66666666,d6\n"
      "	move.l	#0x35000001,d7\n	lea	0x2000,a2\n	lea	0x3000,a3\n	lea	0x4000,a4\n	lea	0x5000,a5\n	movem.l	d2-d7/a2-a6,_before\n	jsr	-108(a6)\n	movem.l	d2-d7/a2-a6,_after\n	movem.l	(sp)+,d2-d7/a2-a6\n	rts\n");
int main(void)
{
    static const char *const reg[] = { "d2", "d3", "d4", "d5", "d6", "d7", "a2", "a3", "a4", "a5", "a6" }; FILE *f; int i, bad = 0;
    call();
    if (!(f = fopen("Test:alertret.txt", "w"))) return 20;
    for (i = 0; i < 11; i++) if (before[i] != after[i]) fprintf(f, "%s was %08lx, is %08lx\n", reg[i], before[i], after[i]), bad++;
    fprintf(f, "Alert() came back, %d registers changed\ndone\n", bad); fclose(f); return 0;
}
