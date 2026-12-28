/* SPDX-License-Identifier: MPL-2.0 */
/* which of intuition's calls without a name are used, by whom, and what is handed over. Installs itself, runs what it is told, prints.
 * ipspy "C:IPrefs" ... : each argument is a command line */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <dos/dostags.h>
#include <stdio.h>
#include <string.h>
#define N 9
static const WORD at[N] = { 0x1e, 0x24, 0x240, 0x2a0, 0x2d0, 0x2d6, 0x342, 0x348, 0x4bc };
struct rec { ULONG which, r[15], ret, sp; char who[20]; UBYTE data[340]; ULONG n; } ; static struct rec *log_; static LONG count; APTR old[N];
extern void stubs(void);
/* d0-d7/a0-a6 on the stack, the number of the call below */
struct rec *before(ULONG which, ULONG *r) { struct rec *l; if (count >= 60 || which == 1) return NULL; l = log_; l += count++; l->which = which; CopyMem(r, l->r, 60); strncpy(l->who, SysBase->ThisTask->tc_Node.ln_Name, 19); { ULONG a = r[8]; if (TypeOfMem((APTR)a)) { l->n = r[0] && r[0] <= 340 ? r[0] : 64; CopyMem((APTR)a, l->data, l->n); } } return l; }
void after(struct rec *l, ULONG d) { if (l) l->ret = d; }
#define STUB(n) "_s" #n ": movem.l d0-d7/a0-a6,-(sp)\n move.l sp,-(sp)\n pea " #n ".w\n jsr _before\n addq.l #8,sp\n move.l d0,_cur\n movem.l (sp)+,d0-d7/a0-a6\n move.l _old+4*" #n ",-(sp)\n rts\n"
struct rec *cur;
__asm(STUB(0) STUB(2) STUB(3) STUB(4) STUB(5) STUB(6) STUB(7) STUB(8) "_wrap2: movem.l d0-d7/a0-a6,-(sp)\n move.l sp,-(sp)\n pea 2.w\n jsr _before\n addq.l #8,sp\n move.l d0,_cur\n movem.l (sp)+,d0-d7/a0-a6\n move.l a2,-(sp)\n move.l _old+8,a2\n jsr (a2)\n move.l (sp)+,a2\n move.l d0,-(sp)\n move.l d0,-(sp)\n move.l _cur,-(sp)\n jsr _after\n addq.l #8,sp\n move.l (sp)+,d0\n rts\n");
extern void s0(void), s3(void), s4(void), s5(void), s6(void), s7(void), s8(void), wrap2(void);
int main(int c, char **v)
{
    static void (*f[N])(void) = { s0, 0, wrap2, s3, s4, s5, s6, s7, s8 }; int i, j, k; char *cmd; log_ = AllocVec(sizeof(struct rec) * 60, MEMF_PUBLIC | MEMF_CLEAR);
    Forbid(); for (i = 0; i < N; i++) if (f[i]) old[i] = SetFunction((struct Library *)IntuitionBase, -at[i], (void *)f[i]); CacheClearU(); Permit();
    for (k = 1; k < c; k++) { j = count; printf("== %s\n", v[k]); fflush(stdout); SystemTags(v[k], TAG_DONE); Delay(60); for (; j < count; j++) { struct rec *l = log_; l += j; printf("%x by %s: d0 %lx d1 %lx d2 %lx a0 %lx a1 %lx a2 %lx -> %lx", at[l->which], l->who, l->r[0], l->r[1], l->r[2], l->r[8], l->r[9], l->r[10], l->ret); for (i = 0; i < l->n; i++) printf("%s%02x", i & 31 ? i & 3 ? "" : " " : "\n    ", l->data[i]); printf("\n"); } fflush(stdout); }
    Wait(0); return 0;      /* the patches stay */
}
