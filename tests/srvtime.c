/* SPDX-License-Identifier: MPL-2.0 */
/* srvtime: how long every interrupt server takes (scan lines of 64 us, CIA B) and what each picture interrupt broke into. For starts that crawl: run it from
 * the serial shell. graphics.library sets the counter anew in every picture, so its own times are junk. */
#include <exec/types.h>
#include <exec/execbase.h>
#include <hardware/cia.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#define a ((volatile struct CIA *)0xbfe001)
#define b ((volatile struct CIA *)0xbfd000)
extern struct ExecBase *SysBase;
static ULONG tod(void) { ULONG h = a->ciatodhi, m = a->ciatodmid, l = a->ciatodlow; return h << 16 | m << 8 | l; }
ULONG line(void) { ULONG h = b->ciatodhi, m = b->ciatodmid, l = b->ciatodlow; return h << 16 | m << 8 | l; }
struct S { APTR code; ULONG n, sum, max; struct Interrupt *is; const char *nm; UWORD jmp[8]; } s[40];
int ns; ULONG stk[24][20], at[24]; struct Task *who[24]; volatile ULONG np;
void before(ULONG *sp) { if (np < 24) { int i; at[np] = line(); who[np] = SysBase->ThisTask; for (i = 0; i < 20; i++) stk[np][i] = sp[i]; np++; } }
void after(struct S *x, ULONG t) { t = (line() - t) & 0xffffff; x->n++; x->sum += t; if (t > x->max) x->max = t; }
/* a2 = the S; d0-d1/a0-a1/a5/a6 free for a server, the rest is kept */
asm("_wrap: move.l (sp)+,a5\n movem.l d2/a2,-(sp)\n move.l a5,a2\n movem.l d0-d1/a0-a1,-(sp)\n tst.l _mark\n beq.s 1f\n cmp.l _mark,a2\n bne.s 1f\n pea 24(sp)\n jsr _before\n addq.l #4,sp\n1: jsr _line\n move.l d0,d2\n movem.l (sp)+,d0-d1/a0-a1\n lea 0xdff000,a0\n move.l (a2),a5\n jsr (a5)\n move.l d0,-(sp)\n move.l d2,-(sp)\n move.l a2,-(sp)\n jsr _after\n addq.l #8,sp\n move.l (sp)+,d0\n movem.l (sp)+,d2/a2\n tst.l d0\n rts\n");
extern void wrap(void); struct S *mark;
int main(void)
{
    int k, i; ULONG t, l0, l1; struct Node *n; static const UBYTE ch[] = { 3, 5, 13 };
    for (k = 0; k < 3; k++) for (n = ((struct List *)SysBase->IntVects[ch[k]].iv_Data)->lh_Head; n->ln_Succ && ns < 40; n = n->ln_Succ) {
        struct S *x = &s[ns++]; x->is = (APTR)n; x->nm = n->ln_Name; x->code = (APTR)x->is->is_Code;
        /* pea S; jmp wrap */ x->jmp[0] = 0x4879; *(APTR *)&x->jmp[1] = x; x->jmp[3] = 0x4ef9; *(APTR *)&x->jmp[4] = (APTR)wrap; if (ch[k] == 5 && !mark) mark = x; }
    CacheClearU(); Disable(); for (k = 0; k < ns; k++) s[k].is->is_Code = (void (*)())s[k].jmp; Enable();
    t = tod(); while (tod() == t) ; t = tod(); l0 = line(); while (tod() - t < 60) ; l1 = line();
    Disable(); for (k = 0; k < ns; k++) s[k].is->is_Code = (void (*)())s[k].code; Enable();
    printf("60 mains ticks = %ld lines; server: calls, lines in all, longest\n", (l1 - l0) & 0xffffff);
    for (k = 0; k < ns; k++) printf("%s: %ld %ld %ld\n", s[k].nm ? s[k].nm : "?", s[k].n, s[k].sum, s[k].max);
    for (k = 0; k < np && k < 6; k++) { printf("+%ld %s:", (at[k] - l0) & 0xffffff, who[k] && who[k]->tc_Node.ln_Name ? who[k]->tc_Node.ln_Name : "-"); for (i = 0; i < 20; i++) printf(" %lx", stk[k][i]); printf("\n"); }
    for (n = (struct Node *)SysBase->LibList.lh_Head; n->ln_Succ; n = n->ln_Succ) if (n->ln_Name[0] == 'o' || n->ln_Name[0] == 'm') printf("%s %lx\n", n->ln_Name, (ULONG)n);
    printf("over\n"); return 0;
}
