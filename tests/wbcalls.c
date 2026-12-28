/* SPDX-License-Identifier: MPL-2.0 */
/* wbcalls: which public calls intuition makes itself when screens open and close, through the library's own table: what a program that patches it (a graphics card driver) gets to see. For two ROMs side by side. The patches stay until the reset */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <exec/execbase.h>
#include <intuition/intuitionbase.h>
#include <intuition/screens.h>
#include <utility/tagitem.h>
#include <stdio.h>
#include <string.h>
#define MAX 400
static const struct { const char *name; WORD off; BYTE gfx; } calls[] = {
    { "OpenScreen", 0xc6, 0 }, { "OpenScreenTagList", 0x264, 0 }, { "CloseScreen", 0x42, 0 }, { "OpenWorkBench", 0xd2, 0 }, { "CloseWorkBench", 0x4e, 0 }, { "RethinkDisplay", 0x186, 0 }, { "RemakeDisplay", 0x180, 0 }, { "MakeScreen", 0x17a, 0 }, { "ScreenToFront", 0xfc, 0 }, { "ScreenToBack", 0xf6, 0 }, { "ScreenDepth", 0x312, 0 }, { "ScreenPosition", 0x318, 0 }, { "MoveScreen", 0xa2, 0 }, { "LockPubScreen", 0x1fe, 0 }, { "UnlockPubScreen", 0x204, 0 }, { "GetScreenDrawInfo", 0x2b2, 0 }, { "OpenWindow", 0xcc, 0 }, { "OpenWindowTagList", 0x25e, 0 }, { "CloseWindow", 0x48, 0 },
    { "AllocBitMap", 0x396, 1 }, { "FreeBitMap", 0x39c, 1 }, { "MakeVPort", 0xd8, 1 }, { "MrgCop", 0xd2, 1 }, { "LoadView", 0xde, 1 }, { "FindDisplayInfo", 0x2d6, 1 }, { "GetDisplayInfoData", 0x2f4, 1 }, { "ModeNotAvailable", 0x31e, 1 }, { "OpenMonitor", 0x2ca, 1 }, { "CloseMonitor", 0x2d0, 1 }, { "SetRGB32", 0x354, 1 }, { "LoadRGB32", 0x372, 1 }, { "SetRGB4", 0x120, 1 }, { "LoadRGB4", 0xc0, 1 }, { "ScrollVPort", 0x24c, 1 }, { "ChangeVPBitMap", 0x3ae, 1 }, { 0 } };
#define N 35
struct rec { WORD n; LONG r[15]; APTR from; char more[260]; }; static struct rec *recs; static APTR old[N]; static volatile LONG count; static volatile BOOL on; static struct Task *me; static UWORD code[N][8];
static void tags(char *o, struct TagItem *t) { struct TagItem *i; char *e = o + 240; while ((i = NextTagItem(&t)) && o < e - 24) { sprintf(o, " %lx=%lx", i->ti_Tag & 0x7fffffff, i->ti_Data); o += strlen(o); } }
void before(LONG n, LONG *r)
{
    struct rec *l; if (!on || SysBase->ThisTask != me || count >= MAX) return; l = recs; l += count++; l->n = n; CopyMem(r, l->r, 60); l->from = (APTR)r[15]; l->more[0] = 0;
    if (calls[n].gfx) return;
    if (calls[n].off == 0x264 || calls[n].off == 0xc6) { struct ExtNewScreen *s = (APTR)r[8]; if (s) sprintf(l->more, " new %d,%d %dx%dx%d pens %d %d modes %x type %x font %d '%s'%s", s->LeftEdge, s->TopEdge, s->Width, s->Height, s->Depth, s->DetailPen, s->BlockPen, s->ViewModes, s->Type, s->Font != 0, s->DefaultTitle ? (char *)s->DefaultTitle : "", s->Type & NS_EXTENDED ? " ext" : ""); if (calls[n].off == 0x264 && r[9]) { strcat(l->more, " tags"); tags(l->more + strlen(l->more), (APTR)r[9]); } if (s && s->Type & NS_EXTENDED) { strcat(l->more, " ext"); tags(l->more + strlen(l->more), s->Extension); } }
}
__asm("_stub: movem.l d0-d7/a0-a6,-(sp)\n move.l 60(sp),d1\n move.l 64(sp),60(sp)\n move.l sp,a0\n move.l a0,-(sp)\n move.l d1,-(sp)\n jsr _before\n move.l (sp)+,d1\n addq.l #4,sp\n lsl.l #2,d1\n lea _old,a0\n move.l 0(a0,d1.l),60(sp)\n movem.l (sp)+,d0-d7/a0-a6\n rts\n");
extern void stub(void);
static void show(const char *t)
{
    LONG i; on = 0; printf("== %s\n", t); for (i = 0; i < count; i++) { struct rec *l = recs; ULONG f; l += i; f = (ULONG)l->from; printf(" %s%s", f >= 0xf80000 && f < 0x1000000 ? "  ROM " : "", calls[l->n].name); if (calls[l->n].off == 0x396) printf(" %ldx%ldx%ld flags %lx friend %d", l->r[0], l->r[1], l->r[2], l->r[3], l->r[8] != 0); printf("%s\n", l->more); } fflush(stdout); count = 0;
}
#define DO(x) do { count = 0; on = 1; x; show(#x); } while (0)
#define STEP(k) if (c > 1 && strchr(v[1], k))
int main(int c, char **v)
{
    static struct NewScreen ns = { 0, 0, 320, 200, 2, 0, 1, 0, CUSTOMSCREEN, NULL, "own", NULL, NULL }; static struct Screen buf; struct Screen *s = NULL; struct Window *w = NULL; LONG r = 0; int i; recs = AllocVec(sizeof(*recs) * MAX, MEMF_PUBLIC | MEMF_CLEAR); me = FindTask(NULL);
    Forbid(); for (i = 0; calls[i].name; i++) { UWORD *c = code[i]; c[0] = 0x2f3c; c[1] = 0; c[2] = i; c[3] = 0x4ef9; *(ULONG *)(c + 4) = (ULONG)stub; } CacheClearU(); for (i = 0; calls[i].name; i++) old[i] = SetFunction(calls[i].gfx ? (struct Library *)GfxBase : (struct Library *)IntuitionBase, -calls[i].off, (APTR)code[i]); CacheClearU(); Permit();
    CloseWorkBench();
    STEP('a') { DO(r = OpenWorkBench()); printf("-> %d\n", r != 0); DO(r = OpenWorkBench()); DO(r = CloseWorkBench()); printf("-> %d, screens %d\n", r != 0, ((struct IntuitionBase *)IntuitionBase)->FirstScreen != 0); }
    STEP('b') { DO(s = LockPubScreen(NULL)); if (s) UnlockPubScreen(NULL, s); CloseWorkBench(); DO(s = LockPubScreen("Workbench")); if (s) UnlockPubScreen(NULL, s); CloseWorkBench(); DO(r = WBenchToFront()); CloseWorkBench(); DO(r = GetScreenData((APTR)&buf, sizeof(buf), WBENCHSCREEN, NULL)); CloseWorkBench(); }
    STEP('c') { DO(w = OpenWindowTags(NULL, WA_Width, 200, WA_Height, 80, TAG_DONE)); if (w) DO(CloseWindow(w)); }
    STEP('d') { DO(s = OpenScreen(&ns)); if (s) DO(CloseScreen(s)); }
    STEP('e') { DO(s = OpenScreenTags(NULL, SA_LikeWorkbench, TRUE, TAG_DONE)); if (s) DO(CloseScreen(s)); }
    printf("ended\n"); return 0;
}
