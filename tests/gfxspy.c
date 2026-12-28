/* SPDX-License-Identifier: MPL-2.0 */
/* gfxspy "COMMAND"...: runs each command and, if there is only one, lists the calls of graphics.library it makes, with registers, results and what lies in the buffers. For two ROMs side by side. The patches stay until the reset */
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/execbase.h>
#include <dos/dostags.h>
#include <graphics/gfxbase.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/graphics/calls.h"
#define MAX 500
static const struct { const char *name; WORD off; } calls[] = {
#define X(n, o) { #n, o },
    CALLS
#undef X
    { "none282", 0x282 }, { "none288", 0x288 }, { "none2e2", 0x2e2 }, { "none34e", 0x34e }, { "none38a", 0x38a }, { "none390", 0x390 }, { "none3f6", 0x3f6 }, { "none426", 0x426 }, { "none42c", 0x42c }, { "none432", 0x432 }, { 0 } };
#define N (sizeof(calls) / sizeof(*calls) - 1)
struct rec { APTR old; LONG n, r[15], ret; char who[24]; UBYTE data[160]; LONG len; };
static struct rec *recs, pass[N]; static volatile LONG count; static volatile BOOL on; static struct Task *me; static UWORD code[N][6];
struct rec *before(LONG n, LONG *r)
{
    struct rec *l; struct Task *t = SysBase->ThisTask; if (!on || t == me || count >= MAX || !strcmp(t->tc_Node.ln_Name, "input.device")) return &pass[n]; l = recs; l += count++; l->old = pass[n].old; l->n = n; CopyMem(r, l->r, 60); strncpy(l->who, t->tc_Node.ln_Name ? t->tc_Node.ln_Name : "?", 23); return l;
}
void after(struct rec *l, LONG d)
{
    WORD o; APTR from = NULL; if (l >= pass && l < pass + N) return; l->ret = d; o = calls[l->n].off;
    if (o == 0x2f4) from = (APTR)l->r[9], l->len = l->r[0]; else if (o == 0x2ee || o == 0x2e8) from = (APTR)l->r[9], l->len = l->r[0]; else if (o == 0x2ca || o == 0x294 || o == 0x2be) from = (APTR)d, l->len = 160; else if (o == 0x2a0) from = (APTR)l->r[9], l->len = 160; if (l->len > 160) l->len = 160; if (from && TypeOfMem(from)) CopyMem(from, l->data, l->len); else l->len = 0;
}
extern void common(void);
__asm("	.even\n_common: movem.l d0-d7/a0-a6,-(sp)\n move.l sp,-(sp)\n move.l 64(sp),-(sp)\n jsr _before\n addq.l #8,sp\n move.l d0,60(sp)\n movem.l (sp)+,d0-d7/a0-a6\n pea _back\n subq.l #4,sp\n move.l a0,-(sp)\n move.l 12(sp),a0\n move.l (a0),4(sp)\n move.l (sp)+,a0\n rts\n"
      "_back: movem.l d0-d1/a0-a1,-(sp)\n move.l d0,-(sp)\n move.l 20(sp),-(sp)\n jsr _after\n addq.l #8,sp\n movem.l (sp)+,d0-d1/a0-a1\n addq.l #4,sp\n rts\n");
int main(int c, char **v)
{
    struct Library *g = OpenLibrary("graphics.library", 0); int i, k, j, first; me = FindTask(0); recs = AllocVec(sizeof(struct rec) * MAX, MEMF_PUBLIC | MEMF_CLEAR); if (!recs) return 20;
    for (i = 0; i < (int)N; i++) { WORD o = calls[i].off; code[i][0] = 0x4879; *(ULONG *)&code[i][1] = i; code[i][3] = 0x4ef9; *(APTR *)&code[i][4] = common; if (o == 0x1b0 || o == 0x1b6 || o == 0x28e || o == 0x180) continue; Forbid(); pass[i].old = SetFunction(g, -o, (APTR)code[i]); Permit(); } CacheClearU();
    for (k = 1; k < c && (v[k][0] == '=' || v[k][0] == 'r'); k++) if (v[k][0] == 'r') g->lib_Revision = atoi(v[k] + 1); else *(ULONG *)((UBYTE *)g + strtol(v[k] + 1, NULL, 16)) = 0;     /* =1ec clears that field first, r100 sets the revision: which of them does the command look at? */
    for (first = k; k < c; k++) { static UBYTE snap[4096]; UBYTE *lcm = (UBYTE *)((struct GfxBase *)g)->LCMptr; int top = -1, gap = 0; if (lcm) CopyMem(lcm, snap, 4096); count = 0; on = TRUE; SystemTags(v[k], SYS_Asynch, TRUE, SYS_Input, Open("NIL:", MODE_OLDFILE), SYS_Output, Open("NIL:", MODE_NEWFILE), TAG_DONE); Delay(150);     /* in the background: it may crash */ on = FALSE; if (lcm) for (i = 0; i < 4096 && gap < 256; i++) if (lcm[i] != snap[i]) top = i, gap = 0; else gap++; printf("== %s, scratch buffer %lx used up to %d\n", v[k], (ULONG)lcm, top); if (c > first + 1) continue; printf("%ld calls\n", count); for (j = 0; j < count; j++) { struct rec *l = recs; l += j; printf("%s [%s] d0 %lx d1 %lx d2 %lx a0 %lx a1 %lx a2 %lx -> %lx\n", calls[l->n].name, l->who, l->r[0], l->r[1], l->r[2], l->r[8], l->r[9], l->r[10], l->ret); for (i = 0; i < l->len; i += 2) printf("%s%04x", i & 31 ? " " : i ? "\n   " : "   ", *(UWORD *)&l->data[i]); if (l->len) printf("\n"); } }
    fflush(stdout); Wait(0); return 0;
}
