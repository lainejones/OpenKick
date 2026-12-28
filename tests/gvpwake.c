/* SPDX-License-Identifier: MPL-2.0 */
/* gvpwake GO [BANK] | SHOW: a GVP A530 stops showing its memory at $F80000 after a RESET. What brings it back? GO copies the running ROM to $980000 with two
 * longs changed, shows it, does a RESET, and then from chip RAM one thing after the other that a Kickstart does, looking each time. At the end the mapping goes
 * off and the machine starts with its own ROM. SHOW prints the notes. BANK: 0E (the board), 0C in WinUAE */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <libraries/configvars.h>
#include <proto/exec.h>
#include <proto/expansion.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct ExpansionBase *ExpansionBase;
extern UBYTE wk[], wk_end[], wk_bank[], wk_sum[];
#define MAGIC 0x47565057
#define NEW   0xC0DE1234
__asm__(
"	.text\n	.balign 4\n	.globl _wk,_wk_end,_wk_bank,_wk_sum\n"
"	.macro look n\n	move.l #\\n,d0\n	bsr look\n	.endm\n"
"_wk:	ori.w #0x0700,sr\n	lea stack(pc),sp\n	lea 0xDFF000,a6\n	move.w #0x7FFF,0x9A(a6)\n	tst.w 2(a6)\n"
"1:	btst #6,2(a6)\n	bne.s 1b\n	move.w #0x7FFF,0x96(a6)\n"
"	lea notes(pc),a0\n	move.l #0x47565057,(a0)+\n	move.l #0xC0DE1234,d7\n	move.l _wk_sum(pc),d6\n"
"	move.w #0,0xE90040\n	move.w #1,0xE90078\n"
"	move.l #0x0808,d0\n	movec d0,cacr\n"
"	move.w _wk_bank(pc),0xE90068\n	nop\n	look 1\n"                                      /* 0 */
"	bsr doreset\n	look 700000\n"                                                         /* 1: about a second */
"	tst.w 0xF00000\n	look 30000\n"                                                      /* 2 */
"	lea 0xF80000,a2\n	move.l #0x40000,d1\n	moveq #0,d5\n3:	add.l (a2),d5\n	addq.l #4,a2\n	cmp.l #0x1000000,a2\n	bne.s 4f\n	lea 0xF80000,a2\n4:	subq.l #1,d1\n	bne.s 3b\n	look 30000\n"      /* 3: twice through the ROM */
"	move.b #0,0xDA8000\n	nop\n	tst.b 0xA00000\n	look 30000\n"                          /* 4 */
"	move.b #1,0xDA8000\n	look 30000\n"                                                  /* 5 */
"	bsr ovl\n	look 30000\n"                                                              /* 6 */
"	move.w #0x7FFF,d0\n	move.w d0,0x9A(a6)\n	move.w d0,0x9C(a6)\n	move.w d0,0x96(a6)\n	move.w #0x174,0x32(a6)\n	move.w #0x200,0x100(a6)\n	move.w #0,0x110(a6)\n	move.w #0x111,0x180(a6)\n	look 30000\n"      /* 7 */
"	move.l #0x0909,d0\n	movec d0,cacr\n	tst.l 0xF80010\n	nop\n	move.l #0x0808,d0\n	movec d0,cacr\n	look 30000\n"       /* 8 */
"	bsr config\n	look 30000\n"                  /* 9: 8 MB at $200000 */
"	bsr config\n	look 30000\n"                  /* 10: the SCSI board */
"	move.w _wk_bank(pc),0xE90068\n	nop\n	look 30000\n"                                    /* 11 */
"	move.w #0,0xE90068\n	nop\n	look 1\n"                                                  /* 12 */
"	lea notes(pc),a0\n	lea 0x28000,a2\n5:	move.l a0,a3\n	move.l a2,a4\n	moveq #19,d0\n6:	move.l (a3)+,(a4)+\n	dbf d0,6b\n	add.l #0x8000,a2\n	cmp.l #0x1F8000,a2\n	bcs.s 5b\n"
"	bsr doreset\n	move.l 0xF80004,a0\n	jmp (a0)\n"
/* d0 = how often at most (one is a CIA read, about 1.4 us, and two of the ROM). Note: how often it looked * 4 + which of the two longs are the changed ones */
"config:	move.b 0xE80004,d0\n	and.w #0xF0,d0\n	move.b 0xE80006,d1\n	lsr.b #4,d1\n	or.b d1,d0\n	not.b d0\n	move.l d0,(a0)+\n	cmp.b #9,d0\n	bne.s 1f\n	move.b #0x00,0xE8004A\n	move.b #0x20,0xE80048\n	nop\n	rts\n1:	cmp.b #11,d0\n	bne.s 2f\n	move.b #0x90,0xE8004A\n	move.b #0xE9,0xE80048\n	nop\n2:	rts\n"
"look:	moveq #0,d2\n1:	moveq #0,d1\n	cmp.l 0xF80010,d7\n	bne.s 2f\n	addq.l #1,d1\n2:	cmp.l 0xFFFFE8,d6\n	bne.s 3f\n	addq.l #2,d1\n3:	tst.b 0xBFE001\n	addq.l #4,d2\n	cmp.l #3,d1\n	beq.s 4f\n	subq.l #1,d0\n	bne.s 1b\n4:	or.l d1,d2\n	move.l d2,(a0)+\n	rts\n"
/* RESET, then the overlay off, from the instruction cache: the first round only fills it */
"doreset:	moveq #9,d0\n	movec d0,cacr\n	moveq #1,d1\n	bra.w 1f\n	.balign 4\n1:	nop\n	tst.w d1\n	bne.s 2f\n	reset\n2:	clr.b 0xBFE001\n	move.b #3,0xBFE201\n	move.w #2000,d0\n3:	dbf d0,3b\n	dbf d1,1b\n	bra.s 9f\n"
/* the overlay on for a moment and off again, as exec does it */
"ovl:	moveq #9,d0\n	movec d0,cacr\n	moveq #1,d1\n	bra.w 1f\n	.balign 4\n1:	tst.w d1\n	bne.s 2f\n	clr.b 0xBFA001\n	clr.b 0xBFA201\n2:	clr.b 0xBFE001\n	move.b #3,0xBFE201\n	move.w #20,d0\n3:	dbf d0,3b\n	dbf d1,1b\n"
"9:	move.l #0x0808,d0\n	movec d0,cacr\n	rts\n"
"	.balign 4\n_wk_bank:	.word 0,0\n_wk_sum:	.long 0\nnotes:	.space 80\n	.space 400\nstack:	.long 0\n_wk_end:\n");
static const char *what[13] = { "mapping on", "RESET, then nothing", "read $F00000", "read the ROM twice", "$DA8000 = 0, read $A00000", "$DA8000 = 1", "overlay on and off", "custom registers",
    "caches on and off", "one board gets its address", "the other one", "BANK written again", "BANK = 0" };
int main(int c, char **v)
{
    ULONG i, n, *p; UBYTE *m; struct ConfigDev *cd, *me;
    if (c > 1 && !strcmp(v[1], "SHOW")) {
        for (i = 0x28000; i < 0x1F8000; i += 0x8000) if (*(p = (ULONG *)i) == MAGIC) {
            for (n = 1, i = 0; i < 13; i++, n++) {
                if (i == 9 || i == 10) printf("   board %u:\n", (unsigned)(p[n++] & 0xFF));
                printf("%2u %-28s seen %u%u after %u looks\n", i, what[i], (unsigned)(p[n] & 1), (unsigned)(p[n] >> 1 & 1), (unsigned)(p[n] >> 2));
            }
            return 0;
        }
        printf("no notes\n"); return 5;
    }
    ExpansionBase = (struct ExpansionBase *)OpenLibrary("expansion.library", 0);
    cd = FindConfigDev(0, 2017, 11); me = FindConfigDev(0, 2017, 9);
    printf("board at %08x, memory at %08x\n", cd ? (unsigned)cd->cd_BoardAddr : 0, me ? (unsigned)me->cd_BoardAddr : 0);
    if (!cd || !me || (ULONG)cd->cd_BoardAddr != 0xE90000 || (ULONG)me->cd_BoardAddr != 0x200000 || me->cd_BoardSize != 0x800000) return 10;
    if (c < 2 || strcmp(v[1], "GO")) return 0;
    if (!AllocAbs(0x80000, (APTR)0x980000)) { printf("the top 512 KB are in use\n"); return 10; }
    if (!(m = AllocMem(4096, MEMF_CHIP | MEMF_CLEAR))) return 20;
    CopyMemQuick((APTR)0xF80000, (APTR)0x980000, 0x80000);
    i = *(ULONG *)0x980010; n = *(ULONG *)0x9FFFE8;     /* the sum stays right: whichever ROM is to be seen at the end, it starts */
    *(ULONG *)0x980010 = NEW;
    n += ~(ULONG)NEW; if (n < ~(ULONG)NEW) n++;
    n += i; if (n < i) n++;
    *(ULONG *)0x9FFFE8 = n;
    memcpy(m, wk, wk_end - wk);
    *(ULONG *)(m + (wk_sum - wk)) = n;
    *(UWORD *)(m + (wk_bank - wk)) = c > 2 ? strtoul(v[2], 0, 16) : 0x0E;
    printf("restarting\n"); fflush(stdout);
    Delay(250);
    CacheClearU();
    { register APTR a2 __asm("a2") = m; register struct ExecBase *a6 __asm("a6") = SysBase;
      __asm volatile("move.l a5,-(sp); move.l a2,a5; jsr -30(a6); move.l (sp)+,a5" : : "r"(a2), "r"(a6) : "d0", "d1", "a0", "a1", "cc", "memory"); }
    return 20;
}
