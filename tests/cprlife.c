/* SPDX-License-Identifier: MPL-2.0 */
/* cprlife: what intuition does with the view's copper lists when the display changes: which calls, with which lists, and in what order. Picasso96 has a say in it */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <graphics/gfxbase.h>
#include <intuition/screens.h>
#include <stdio.h>
#include <string.h>
#define N 7
static const WORD lvo[N] = { -210, -222, -564, -270, -216, -546, -540 }; static const char *name[N] = { "MrgCop", "LoadView", "FreeCprList", "WaitTOF", "MakeVPort", "FreeCopList", "FreeVPortCopLists" };
ULONG old[N]; static struct View *v; static APTR list[40]; static WORD lists, on; static char log[8000]; struct Task *me; static BOOL run;
static WORD num(APTR p) { WORD i; if (!p) return -1; for (i = 0; i < lists; i++) if (list[i] == p) return i; if (lists < 40) list[lists++] = p; return lists - 1; }
void note(ULONG id, ULONG *r)          /* d0 d1 a0 a1 a6 */
{
    if (!run || on > 7800) return; if (id >= 5) { on += sprintf(log + on, " %s", name[id]); return; } on += sprintf(log + on, " %s", name[id]); if (id == 2) on += sprintf(log + on, "(%d)", num((APTR)r[2])); else if (id < 2) on += sprintf(log + on, "[LOF %d SHF %d%s]", num(v->LOFCprList), num(v->SHFCprList), GfxBase->ActiViewCprSemaphore->ss_Owner ? " locked" : "");
}
#define STUB(i) "_s" #i ": movem.l d0-d1/a0-a1/a6,-(sp); move.l sp,-(sp); pea " #i "; jsr _note; addq.l #8,sp; movem.l (sp)+,d0-d1/a0-a1/a6; move.l _old+4*" #i ",-(sp); rts\n"
__asm("	.text\n	.even\n" STUB(0) STUB(1) STUB(2) STUB(3) STUB(4) STUB(5) STUB(6));
extern void s0(), s1(), s2(), s3(), s4(), s5(), s6(); static void (*stub[N])() = { s0, s1, s2, s3, s4, s5, s6 };
static void tell(const char *what) { run = FALSE; printf("%s:%s -> LOF %d SHF %d\n", what, on ? log : " nothing", num(v->LOFCprList), num(v->SHFCprList)); fflush(stdout); on = 0; log[0] = 0; WaitTOF(); run = TRUE; }
int main(void)
{
    struct Screen *s, *t, *l; WORD i; v = ViewAddress(); num(v->LOFCprList); Forbid(); for (i = 0; i < N; i++) old[i] = (ULONG)SetFunction((struct Library *)GfxBase, lvo[i], (ULONG (*)())stub[i]); CacheClearU(); Permit(); run = TRUE;
    tell("start"); s = OpenScreenTags(NULL, SA_DisplayID, 0x29000, SA_Depth, 2, TAG_END); tell("OpenScreen"); RethinkDisplay(); tell("RethinkDisplay"); MakeScreen(s); tell("MakeScreen"); RethinkDisplay(); tell("RethinkDisplay"); RemakeDisplay(); tell("RemakeDisplay"); MoveScreen(s, 0, 20); tell("MoveScreen"); t = OpenScreenTags(NULL, SA_DisplayID, 0x29000, SA_Depth, 4, TAG_END); tell("OpenScreen"); MoveScreen(t, 0, 100); tell("MoveScreen");
    l = OpenScreenTags(NULL, SA_DisplayID, 0x29004, SA_Depth, 2, TAG_END); tell("OpenScreen lace"); ScreenToBack(l); tell("ScreenToBack lace"); ScreenToFront(l); tell("ScreenToFront lace"); CloseScreen(l); tell("CloseScreen lace"); ScreenToBack(t); tell("ScreenToBack"); CloseScreen(t); tell("CloseScreen"); CloseScreen(s); tell("CloseScreen");
    Forbid(); for (i = 0; i < N; i++) SetFunction((struct Library *)GfxBase, lvo[i], (ULONG (*)())old[i]); CacheClearU(); Permit(); run = FALSE; WaitTOF(); printf("done\n"); return 0;
}
