/* SPDX-License-Identifier: MPL-2.0 */
/* wbfail LIMIT...: what intuition tries next when the Workbench's bitmap is refused. AllocBitMap() says no to every displayable bitmap deeper than LIMIT, as a graphics card's driver does (PrismRTG, Picasso96). For two ROMs side by side, with a ScreenMode.prefs that asks for a deep Workbench: tests/wbfail.py. The patches stay until the reset */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <exec/execbase.h>
#include <intuition/intuitionbase.h>
#include <intuition/screens.h>
#include <utility/tagitem.h>
#include <stdio.h>
#include <stdlib.h>
struct rec { WORD kind; LONG a, b, c, d; }; static struct rec recs[100]; static volatile WORD count, on; static volatile LONG limit; static struct Task *me; static APTR oldbm, oldscr;
/* 0: let it through */
LONG bm(LONG w, LONG h, LONG depth, LONG flags)
{
    struct rec *r = recs; if (!on || SysBase->ThisTask != me || !(flags & BMF_DISPLAYABLE)) return 0; if (count < 100) { r += count++; r->kind = 0; r->a = w; r->b = h; r->c = depth; r->d = flags; } return depth > limit;
}
void scr(LONG ns, struct TagItem *t)
{
    struct rec *r = recs; struct TagItem *i; if (!on || SysBase->ThisTask != me) return; if (count < 100) { r += count++; r->kind = 1; r->a = ns != 0; } while ((i = NextTagItem(&t))) if (count < 100) { r = recs; r += count++; r->kind = 2; r->a = i->ti_Tag; r->b = i->ti_Tag == SA_Title || i->ti_Tag == SA_PubName || i->ti_Tag == SA_LikeWorkbench ? 1 : i->ti_Data; }
}
__asm("_bmstub: movem.l d0-d7/a0-a6,-(sp)\n movem.l d0-d3,-(sp)\n jsr _bm\n lea 16(sp),sp\n tst.l d0\n movem.l (sp)+,d0-d7/a0-a6\n bne.s 1f\n move.l _oldbm,-(sp)\n rts\n1: moveq #0,d0\n rts\n"
      "_scrstub: movem.l d0-d7/a0-a6,-(sp)\n movem.l a0-a1,-(sp)\n jsr _scr\n addq.l #8,sp\n movem.l (sp)+,d0-d7/a0-a6\n move.l _oldscr,-(sp)\n rts\n");
extern void bmstub(void), scrstub(void);
int main(int c, char **v)
{
    WORD i, k; struct Screen *s; struct rec *r; LONG ok; me = FindTask(NULL); setvbuf(stdout, NULL, _IONBF, 0); printf("start, screens %d\n", ((struct IntuitionBase *)IntuitionBase)->FirstScreen != 0);
    Forbid(); oldbm = SetFunction((struct Library *)GfxBase, -0x396, (APTR)bmstub); oldscr = SetFunction((struct Library *)IntuitionBase, -0x264, (APTR)scrstub); CacheClearU(); Permit();
    printf("close %d\n", CloseWorkBench() != 0);
    for (k = 1; k < c; k++) {
        limit = atoi(v[k]); count = 0; on = 1; ok = OpenWorkBench() != 0; on = 0; printf("== limit %ld: %s\n", limit, ok ? "open" : "none");
        for (i = 0; i < count; i++) { r = recs; r += i; if (r->kind == 1) printf("screen%s\n", r->a ? " new" : ""); else if (r->kind == 2) printf("  tag %lx = %lx\n", r->a, r->b); else printf("  bitmap %ldx%ldx%ld flags %lx\n", r->a, r->b, r->c, r->d); }
        if ((s = LockPubScreen("Workbench"))) { printf("is %dx%dx%ld mode %lx\n", s->Width, s->Height, (LONG)GetBitMapAttr(s->RastPort.BitMap, BMA_DEPTH), (LONG)GetVPModeID(&s->ViewPort)); UnlockPubScreen(NULL, s); }
        limit = 99; printf("close %d\n", CloseWorkBench() != 0); fflush(stdout);
    }
    /* a program's own screens: does it get another one than it asked for? */
    for (k = 0; k < 10; k++) {
        static const LONG ldepth[] = { SA_LikeWorkbench, TRUE, SA_Depth, 5, TAG_DONE }, lmode[] = { SA_LikeWorkbench, TRUE, SA_DisplayID, 0x29004, SA_Depth, 6, TAG_DONE }, lsize[] = { SA_LikeWorkbench, TRUE, SA_Width, 800, SA_Height, 400, SA_Left, 20, SA_Top, 10, SA_Depth, 5, TAG_DONE }, lflag[] = { SA_LikeWorkbench, TRUE, SA_AutoScroll, TRUE, SA_Interleaved, FALSE, SA_Overscan, OSCAN_MAX, SA_Depth, 5, TAG_DONE }, lname[] = { SA_LikeWorkbench, TRUE, SA_PubName, (LONG)"FRED", SA_Depth, 5, TAG_DONE }, lbig[] = { SA_LikeWorkbench, TRUE, SA_Depth, 9, TAG_DONE };
        static const LONG like[] = { SA_LikeWorkbench, TRUE, TAG_DONE }, deep[] = { SA_DisplayID, 0x29000, SA_Depth, 5, TAG_DONE }, bad[] = { SA_LikeWorkbench, TRUE, SA_DisplayID, 0x12349000, TAG_DONE }, wb[] = { SA_LikeWorkbench, TRUE, SA_Type, WBENCHSCREEN, TAG_DONE };
        static const LONG *const t[] = { like, deep, bad, wb, ldepth, lmode, lsize, lflag, lname, lbig }; LONG err = 0; struct TagItem x[2]; x[0].ti_Tag = SA_ErrorCode; x[0].ti_Data = (ULONG)&err; x[1].ti_Tag = TAG_MORE; x[1].ti_Data = (ULONG)t[k];
        limit = 2; count = 0; on = 1; s = OpenScreenTagList(NULL, x); on = 0; printf("== own %d: %s error %ld\n", k, s ? "open" : "none", err);
        for (i = 0; i < count; i++) { r = recs; r += i; if (!r->kind) printf("  bitmap %ldx%ldx%ld flags %lx\n", r->a, r->b, r->c, r->d); }
        if (s) { printf("is %d,%d %dx%dx%ld mode %lx flags %x\n", s->LeftEdge, s->TopEdge, s->Width, s->Height, (LONG)GetBitMapAttr(s->RastPort.BitMap, BMA_DEPTH), (LONG)GetVPModeID(&s->ViewPort), s->Flags); CloseScreen(s); } fflush(stdout);
    }
    printf("ended\n"); return 0;
}
