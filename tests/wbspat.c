/* SPDX-License-Identifier: MPL-2.0 */
/* wbspat - what IPrefs hands to workbench.library for the backdrop: watches the calls -36 and -84 while ENV:sys/wbpattern.prefs changes. Start it with Workbench up; arguments: files that are copied there one after the other */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <dos/dostags.h>
#include <stdio.h>
#include <string.h>
struct rec { ULONG which, r[15], ret; char who[20]; ULONG m0[24], m1[24], m2[24]; }; static struct rec log_[40]; static LONG count; APTR old[2]; struct rec *cur;
static void grab(ULONG a, ULONG *to) { if (!(a & 1) && TypeOfMem((APTR)a)) CopyMem((APTR)a, to, 96); }
struct rec *before(ULONG which, ULONG *r) { struct rec *l; if (count >= 40) return NULL; l = &log_[count++]; l->which = which; CopyMem(r, l->r, 60); strncpy(l->who, SysBase->ThisTask->tc_Node.ln_Name, 19); grab(r[8], l->m0); grab(r[9], l->m1); grab(r[10], l->m2); return l; }
#define STUB(n) "_s" #n ": movem.l d0-d7/a0-a6,-(sp)\n move.l sp,-(sp)\n pea " #n ".w\n jsr _before\n addq.l #8,sp\n movem.l (sp)+,d0-d7/a0-a6\n move.l _old+4*" #n ",-(sp)\n rts\n"
__asm(STUB(0) STUB(1));
extern void s0(void), s1(void);
static void words(const char *t, ULONG a, ULONG *m) { int i; if (!(a & 1) && TypeOfMem((APTR)a)) { printf("   %s:", t); for (i = 0; i < 24; i++) printf(" %08lx", m[i]); printf("\n"); } }
int main(int c, char **v)
{
    struct Library *wb = OpenLibrary("workbench.library", 39); int i, j = 0, k; char b[200];
    Forbid(); old[0] = SetFunction(wb, -36, (void *)s0); old[1] = SetFunction(wb, -84, (void *)s1); CacheClearU(); Permit();
    for (i = 0; i < c; i++) {
        if (i) { sprintf(b, "Copy >NIL: %s ENV:sys/wbpattern.prefs", v[i]); SystemTags(b, TAG_DONE); } else SystemTags("Run >NIL: <NIL: C:IPrefs", TAG_DONE);
        Delay(200); printf("== %s\n", i ? v[i] : "IPrefs"); for (; j < count; j++) { struct rec *l = &log_[j]; printf("%s by %s: d0 %lx d1 %lx d2 %lx a0 %lx a1 %lx a2 %lx\n", l->which ? "-84" : "-36", l->who, l->r[0], l->r[1], l->r[2], l->r[8], l->r[9], l->r[10]); words("a0", l->r[8], l->m0); words("a1", l->r[9], l->m1); words("a2", l->r[10], l->m2);
            for (k = 0; k < 24; k++) { ULONG a = l->m0[k], *p = (ULONG *)a; if (a && !(a & 1) && TypeOfMem(p) && a != (ULONG)SysBase) printf("     a0+%x -> %08lx %08lx %08lx %08lx %08lx %08lx\n", k * 4, p[0], p[1], p[2], p[3], p[4], p[5]); } }
        fflush(stdout);
    }
    Forbid(); SetFunction(wb, -36, old[0]); SetFunction(wb, -84, old[1]); Permit(); return 0;
}
