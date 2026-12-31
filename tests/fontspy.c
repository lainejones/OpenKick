/* SPDX-License-Identifier: MPL-2.0 */
/* fontspy TICKS FILE ... - what IPrefs allocates, frees and hands to workbench.library (-84) when its files change, with what each call gives back: each FILE is copied to ENV:Sys/font.prefs, or +FILE to wbpattern.prefs,
 * one after the other, TICKS apart. The record that -84 gives back is the one of the call before: IPrefs closes its font and frees it */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <exec/execbase.h>
#include <dos/dostags.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define N 7
#define MAX 1500
static const char *const name[N] = { "AllocMem", "FreeMem", "AllocVec", "FreeVec", "SetBack", "OpenFont", "CloseFont" };
struct rec { ULONG which, d0, d1, a0, a1, ret, m[4]; LONG deep; }; static struct rec *log_; static LONG count, deep; APTR old[N]; static struct Task *ip;
struct rec *before(ULONG which, ULONG *r)
{
    struct rec *l; if (SysBase->ThisTask != ip || !log_ || count >= MAX) return NULL;
    l = log_ + count++; l->which = which; l->d0 = r[0]; l->d1 = r[1]; l->a0 = r[8]; l->a1 = r[9]; l->deep = deep++; if (which == 4 && r[1]) CopyMem((APTR)r[1], l->m, 12); return l;
}
void after(struct rec *l, ULONG d) { if (l) { l->ret = d; deep--; } }
/* the record goes on the stack, so the calls may be nested; the original sees the caller's registers. The caller's own return address stays above */
#define STUB(n) "_s" #n ": movem.l d0-d7/a0-a6,-(sp)\n move.l sp,-(sp)\n pea " #n ".w\n jsr _before\n addq.l #8,sp\n move.l d0,-(sp)\n movem.l 4(sp),d0-d7/a0-a6\n pea 1f\n move.l _old+4*" #n ",-(sp)\n rts\n" \
    "1: movem.l d0-d1/a0-a1,-(sp)\n move.l d0,-(sp)\n move.l 20(sp),-(sp)\n jsr _after\n addq.l #8,sp\n movem.l (sp)+,d0-d1/a0-a1\n lea 64(sp),sp\n rts\n"
__asm(STUB(0) STUB(1) STUB(2) STUB(3) STUB(4) STUB(5) STUB(6));
extern void s0(void), s1(void), s2(void), s3(void), s4(void), s5(void), s6(void);
int main(int c, char **v)
{
    static void (*f[N])(void) = { s0, s1, s2, s3, s4, s5, s6 }; static const WORD at[N] = { 198, 210, 684, 690, 84, 72, 78 }; struct Library *b[N], *wb = OpenLibrary("workbench.library", 39); int i, j = 0, k; char cmd[200];
    Forbid(); ip = FindTask("\253 IPrefs \273"); Permit(); if (!wb || !ip || !(log_ = AllocVec(sizeof(*log_) * MAX, MEMF_PUBLIC | MEMF_CLEAR))) { printf("no IPrefs, workbench.library or memory\n"); return 20; }
    for (i = 0; i < N; i++) b[i] = i < 4 ? (struct Library *)SysBase : i == 4 ? wb : (struct Library *)GfxBase;
    Forbid(); for (i = 0; i < N; i++) old[i] = SetFunction(b[i], -at[i], (void *)f[i]); CacheClearU(); Permit();
    for (k = 2; k < c; k++) {
        BOOL pat = v[k][0] == '+'; sprintf(cmd, "Copy >NIL: %s ENV:Sys/%s.prefs", v[k] + pat, pat ? "wbpattern" : "font"); SystemTags(cmd, TAG_DONE); Delay(atoi(v[1])); printf("== %s\n", v[k]);
        for (; j < count; j++) { struct rec *l = log_ + j; printf("%*s%s d0 %lx d1 %lx a0 %lx a1 %lx -> %lx", (int)l->deep * 2, "", name[l->which], l->d0, l->d1, l->a0, l->a1, l->ret); if (l->which == 4) printf("  attr %lx font %lx mode and pens %08lx", l->m[0], l->m[1], l->m[2]); printf("\n"); }
        fflush(stdout);
    }
    if (count >= MAX) printf("too many calls\n");
    Forbid(); for (i = 0; i < N; i++) SetFunction(b[i], -at[i], old[i]); Permit(); Delay(50); return 0;
}
