/* SPDX-License-Identifier: MPL-2.0 */
/* srtest - MOVE from SR in user mode, which only a 68000 allows: every way to say where it goes, the registers, the flags afterwards; then with a trap handler of its own, which
 * must still see the trap. "srtest index" adds the indexed form, left alone on purpose: that one ends with an alert */
#include <exec/execbase.h>
#include <exec/tasks.h>
#include <proto/exec.h>
#include <stdio.h>

extern struct ExecBase *SysBase;
static UWORD box[8]; static int bad; volatile ULONG traps;
static void is(const char *what, ULONG got, ULONG want) { if (got != want) bad++; printf("%-28s %08lx %s\n", what, got, got == want ? "right" : "WRONG"); }

/* counts, and goes on behind the instruction */
extern void handler(void);
__asm("	.text\n	.globl _handler\n_handler:	addq.l #1,_traps\n	addq.l #4,sp\n	addq.l #2,2(sp)\n	rte\n");

int main(int c, char **v)
{
	register ULONG d __asm("d2"); register UWORD *a __asm("a2"); UWORD *e; ULONG f; struct Task *t = FindTask(NULL); APTR old;
	setvbuf(stdout, NULL, _IONBF, 0);
	printf("AttnFlags %04x\n", SysBase->AttnFlags);
	/* flags: X N Z V C in the low byte; the upper one is 0 in user mode */
	__asm volatile("move.l #0x12345678,%0; move.w #0x1b,ccr; .short 0x40c2" : "=d"(d) : : "cc"); is("dn", d, 0x1234001b);
	if (SysBase->AttnFlags & AFF_68010) __asm volatile("move.w #0x04,ccr; .short 0x40c2; .short 0x42c3; move.w d3,%1" : "=d"(d), "=m"(box[7]) : : "d3", "cc", "memory"); if (SysBase->AttnFlags & AFF_68010) is("the flags stay", box[7], 4);
	a = box + 1; __asm volatile("move.w #0x15,ccr; .short 0x40d2" : "+a"(a) : : "cc", "memory"); is("(an)", box[1], 0x15); is("  an", a - box, 1);
	a = box + 2; __asm volatile("move.w #0x0a,ccr; .short 0x40da" : "+a"(a) : : "cc", "memory"); is("(an)+", box[2], 0x0a); is("  an", a - box, 3);
	a = box + 4; __asm volatile("move.w #0x1f,ccr; .short 0x40e2" : "+a"(a) : : "cc", "memory"); is("-(an)", box[3], 0x1f); is("  an", a - box, 3);
	a = box + 6; __asm volatile("move.w #0x01,ccr; .short 0x40ea,-4" : "+a"(a) : : "cc", "memory"); is("d16(an)", box[4], 1); is("  an", a - box, 6);
	__asm volatile("move.w #0x08,ccr; .short 0x40f9; .long _srbox" : : : "cc", "memory"); { extern UWORD srbox; is("abs.l", srbox, 8); }
	__asm volatile("move.l sp,a3; move.w #0x11,ccr; .short 0x40e7; move.w (sp)+,%0; sub.l sp,a3; move.l a3,%1" : "=d"(d), "=a"(e) : : "a3", "cc", "memory"); is("-(sp)", d & 0xFFFF, 0x11); is("  sp moved by", (ULONG)e, 0);
	__asm volatile("move.w #0,ccr; .short 0x40e7; move.w (sp)+,%0; move.w #0x1f,ccr; .short 0x40e7; move.w #0,ccr; move.w (sp)+,ccr; .short 0x40c2" : "=d"(d) : : "cc", "memory"); is("kept and put back", d & 0xFFFF, 0x1f);
	old = t->tc_TrapCode; t->tc_TrapCode = (APTR)handler; traps = 0;
	__asm volatile("moveq #0x55,%0; .short 0x40c2" : "=d"(d) : : "cc", "memory"); t->tc_TrapCode = old; f = SysBase->AttnFlags & AFF_68010 ? 1 : 0; is("an own handler sees it", traps, f);
	if (c > 1) { box[0] = 0; a = box; __asm volatile("moveq #0,d3; .short 0x40f2,0x3000" : : "a"(a) : "d3", "cc", "memory"); }
	printf("%d wrong\n", bad); return bad ? 20 : 0;
}
__asm("	.data\n	.even\n	.globl _srbox\n_srbox:	.word 0\n	.text\n");
