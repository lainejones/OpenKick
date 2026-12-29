/* SPDX-License-Identifier: MPL-2.0 */
/* dragtime: how long moving a window takes on the Workbench screen, with a graphics card or without: MoveWindow, MoveLayer, a real drag through input.device, single drawing calls.
 * Then the same again with the calls of graphics.library counted (number, and points for blits and fills). For two ROMs on the same machine. It takes the mouse for a moment.
 * dragtime N [S]: on a screen of its own in the Workbench's mode, with N more windows under it (S: simple refresh, drawn again by us), so that both systems have the same to do */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/layers.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/layers.h>
#include <proto/timer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct IntuitionBase *IntuitionBase; struct GfxBase *GfxBase; struct Library *LayersBase; struct Device *TimerBase;
static struct IOStdReq *in; static struct Window *w; static struct Screen *s; static ULONG hz;
static ULONG now(void) { struct EClockVal v; hz = ReadEClock(&v); return v.ev_lo; }
static void ev(UBYTE cl, UWORD code, UWORD qual, WORD x, WORD y)
{
    static struct InputEvent e; memset(&e, 0, sizeof(e)); e.ie_Class = cl; e.ie_Code = code; e.ie_Qualifier = qual; e.ie_X = x; e.ie_Y = y;
    in->io_Command = IND_WRITEEVENT; in->io_Data = &e; in->io_Length = sizeof(e); in->io_Flags = 0; DoIO((struct IORequest *)in);
}
static struct Window *u[30]; static int nu; static BOOL simple;
static void paint(struct Window *v) { int i; struct RastPort *r = v->RPort; for (i = 0; i < 6; i++) { SetAPen(r, 1 + (i & 1)); Move(r, 10, 24 + i * 14); Text(r, "The quick brown fox", 19); } }
static void refresh(void) { int i; struct IntuiMessage *m; for (i = 0; i < nu; i++) while ((m = (struct IntuiMessage *)GetMsg(u[i]->UserPort))) { if (m->Class == IDCMP_REFRESHWINDOW) { BeginRefresh(u[i]); paint(u[i]); EndRefresh(u[i], TRUE); } ReplyMsg((struct Message *)m); } }
static void at(WORD x) { int i; for (i = 0; i < 200 && w->LeftEdge != x; i++) Delay(1); if (i == 200) printf("(window stays at %d, not %d) ", w->LeftEdge, x); }
#define FUNCS X(BltBitMap, 0x1e, 4, 5) X(BltTemplate, 0x24, 4, 5) X(Text, 0x3c, 0, 0) X(Move, 0xf0, 0, 0) X(Draw, 0xf6, 0, 0) X(WaitBlit, 0xe4, 0, 0) X(BltClear, 0x12c, 0, 0) X(RectFill, 0x132, 0, 0) \
    X(BltPattern, 0x138, 0, 0) X(ScrollRaster, 0x18c, 0, 0) X(PolyDraw, 0x150, 0, 0) X(ClipBlit, 0x228, 4, 5) X(BltBitMapRastPort, 0x25e, 4, 5) X(WaitTOF, 0x10e, 0, 0) X(EraseRect, 0x32a, 0, 0) \
    X(AllocBitMap, 0x396, 0, 0) X(FreeBitMap, 0x39c, 0, 0) X(LockLayerRom, 0x1b0, 0, 0) X(UnlockLayerRom, 0x1b6, 0, 0) X(SetDrMd, 0x162, 0, 0) X(WritePixel, 0x144, 0, 0) X(ReadPixel, 0x13e, 0, 0) X(OwnBlitter, 0x1c8, 0, 0) X(QBSBlit, 0x126, 0, 0)
static const struct { const char *name; UWORD off; UBYTE rw, rh; } f[] = {
#define X(n, o, a, b) { #n, o, a, b },
    FUNCS
#undef X
};
#define N (sizeof(f) / sizeof(*f))
static ULONG num[N], pts[N], old[N]; static UWORD code[N][8]; static ULONG lists[60][8]; static int nl;
void count(LONG n, ULONG *r)            /* r: d0-d7 a0-a6 */
{
    num[n]++; if (f[n].rw) pts[n] += (UWORD)r[4] * (UWORD)r[5]; else if (f[n].off == 0x132) pts[n] += ((UWORD)r[2] - (UWORD)r[0] + 1) * ((UWORD)r[3] - (UWORD)r[1] + 1);
    if ((f[n].off == 0x1e || f[n].off == 0x132) && nl < 60) { ULONG *l = lists[nl++]; l[0] = n; l[1] = r[0]; l[2] = r[1]; l[3] = r[2]; l[4] = r[3]; l[5] = r[4]; l[6] = r[5]; l[7] = f[n].off == 0x1e ? r[6] : ((struct RastPort *)r[9])->DrawMode; }
}
extern void stub(void);
__asm("	.even\n_stub: movem.l d0-d7/a0-a6,-(sp)\n move.l sp,-(sp)\n move.l 64(sp),-(sp)\n jsr _count\n addq.l #8,sp\n move.l 60(sp),d0\n lsl.l #2,d0\n lea _k_old,a0\n move.l 0(a0,d0.l),60(sp)\n movem.l (sp)+,d0-d7/a0-a6\n rts\n");
ULONG k_old[N];
static void hook(BOOL on)
{
    int i; Forbid(); for (i = 0; i < (int)N; i++) {
        if (on) { code[i][0] = 0x4879; *(ULONG *)&code[i][1] = i; code[i][3] = 0x4ef9; *(APTR *)&code[i][4] = stub; } }
    CacheClearU(); for (i = 0; i < (int)N; i++) if (on) k_old[i] = old[i] = (ULONG)SetFunction((struct Library *)GfxBase, -(LONG)f[i].off, (APTR)code[i]); else SetFunction((struct Library *)GfxBase, -(LONG)f[i].off, (APTR)old[i]);
    Permit(); if (!on) Delay(10);
}
static void show(const char *what, ULONG t, int steps, BOOL counted)
{
    int i, k; printf("%-34s %6ld us a step", what, (LONG)(t / steps * 1000 / (hz / 1000))); if (counted) { printf(" |"); for (i = 0; i < (int)N; i++) if (num[i]) { printf(" %s %ld", f[i].name, num[i]); if (pts[i]) printf(" (%ld points)", pts[i]); } }
    printf("\n"); if (counted) for (i = 0; i < nl && i < 14; i++) { printf("     %-10s", f[lists[i][0]].name); for (k = 1; k < 8; k++) printf(" %d", (WORD)lists[i][k]); printf("\n"); }
    memset(num, 0, sizeof(num)); memset(pts, 0, sizeof(pts)); nl = 0; fflush(stdout);
}
static BOOL wait(WORD x) { ULONG t = now(); while (w->LeftEdge != x) if (now() - t > hz) { printf("(stays at %d, not %d) ", w->LeftEdge, x); return FALSE; } if (simple) refresh(); return TRUE; }
static void all(BOOL c)
{
    ULONG t; int i; WORD x = w->LeftEdge, y = w->TopEdge; struct RastPort *r = w->RPort, bare;
#define GO memset(num, 0, sizeof(num)); memset(pts, 0, sizeof(pts)); nl = 0; t = now();
    GO for (i = 0; i < 20; i++) { MoveWindow(w, i & 1 ? -8 : 8, 0); if (!wait(x + (i & 1 ? 0 : 8))) break; } t = now() - t; show("MoveWindow by 8", t, 20, c); at(x);
    GO for (i = 0; i < 20; i++) { MoveWindow(w, i & 1 ? -101 : 101, 0); if (!wait(x + (i & 1 ? 0 : 101))) break; } t = now() - t; show("MoveWindow by 101", t, 20, c); at(x);
    ev(IECLASS_POINTERPOS, 0, 0, x + 120, y + 4); Delay(5); ev(IECLASS_RAWMOUSE, IECODE_LBUTTON, IEQUALIFIER_LEFTBUTTON, 0, 0); Delay(5);
    GO for (i = 0; i < 50; i++) ev(IECLASS_RAWMOUSE, IECODE_NOBUTTON, IEQUALIFIER_LEFTBUTTON | IEQUALIFIER_RELATIVEMOUSE, i < 25 ? 6 : -6, i < 25 ? 3 : -3); t = now() - t; show("drag, each mouse step", t, 50, c);
    ev(IECLASS_RAWMOUSE, IECODE_NOBUTTON, IEQUALIFIER_LEFTBUTTON | IEQUALIFIER_RELATIVEMOUSE, 40, 0); GO ev(IECLASS_RAWMOUSE, IECODE_LBUTTON | IECODE_UP_PREFIX, 0, 0, 0); t = now() - t; show("the button is released", t, 1, c); Delay(30);
    printf("     window moved by %d,%d\n", w->LeftEdge - x, w->TopEdge - y); MoveWindow(w, x - w->LeftEdge, y - w->TopEdge); at(x);
    if (c) return;
    SetAPen(r, 3); SetDrMd(r, JAM1); GO for (i = 0; i < 50; i++) RectFill(r, 20, 30, 319, 229); WaitBlit(); t = now() - t; show("RectFill 300 x 200", t, 50, FALSE);
    GO for (i = 0; i < 50; i++) ScrollRaster(r, 0, 1, 20, 30, 319, 229); WaitBlit(); t = now() - t; show("ScrollRaster 300 x 200", t, 50, FALSE);
    InitRastPort(&bare); bare.BitMap = s->RastPort.BitMap; SetDrMd(&bare, COMPLEMENT); GO for (i = 0; i < 100; i++) RectFill(&bare, x + 10, y + 30, x + 409, y + 30); WaitBlit(); t = now() - t; show("invert a row of 400", t, 100, FALSE);
    GO for (i = 0; i < 100; i++) RectFill(&bare, x + 10, y + 30, x + 11, y + 229); WaitBlit(); t = now() - t; show("invert a column of 2 x 200", t, 100, FALSE);
    LockLayers(&s->LayerInfo); GO for (i = 0; i < 20; i++) BltBitMap(s->RastPort.BitMap, x, y, s->RastPort.BitMap, x + (i & 1 ? 0 : 8), y, 400, 250, 0xc0, 0xff, NULL); WaitBlit(); t = now() - t; UnlockLayers(&s->LayerInfo); show("BltBitMap 400 x 250 on the screen", t, 20, FALSE);
}
int main(int c, char **v)
{
    BOOL own = c > 1;
    int bad = 0;
    struct MsgPort *p = CreateMsgPort(); static struct timerequest tr; int i; IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); LayersBase = OpenLibrary("layers.library", 39);
    if (OpenDevice("timer.device", UNIT_ECLOCK, (struct IORequest *)&tr, 0)) { printf("no timer\n"); return 20; } TimerBase = tr.tr_node.io_Device; in = (struct IOStdReq *)CreateIORequest(p, sizeof(*in)); if (OpenDevice("input.device", 0, (struct IORequest *)in, 0)) { printf("no input\n"); return 20; } printf("devices\n"); fflush(stdout); (void)bad;
    s = LockPubScreen(NULL); if (own && s) { static struct TextAttr ta = { "topaz.font", 8, 0, 1 }; static UWORD pens[] = { 0xffff }; ULONG id = GetVPModeID(&s->ViewPort); UnlockPubScreen(NULL, s); simple = c > 2; s = OpenScreenTags(NULL, SA_DisplayID, id, SA_Width, 800, SA_Height, 600, SA_Depth, 8, SA_Type, CUSTOMSCREEN, SA_Font, (ULONG)&ta, SA_Pens, (ULONG)pens, SA_Title, (ULONG)"dragtime", TAG_DONE); if (!s) { printf("no screen\n"); return 20; }
        for (nu = 0; nu < atoi(v[1]) && nu < 30 && (u[nu] = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)s, WA_Left, 20 + nu * 37 % 380, WA_Top, 20 + nu * 53 % 300, WA_Width, 240, WA_Height, 160, WA_Title, (ULONG)"under", WA_DragBar, TRUE, WA_DepthGadget, TRUE, simple ? WA_SimpleRefresh : WA_SmartRefresh, TRUE, WA_IDCMP, IDCMP_REFRESHWINDOW, TAG_DONE)); nu++) paint(u[nu]); }
    if (!s || !(w = OpenWindowTags(NULL, own ? WA_CustomScreen : WA_PubScreen, (ULONG)s, WA_Left, 60, WA_Top, 40, WA_Width, 400, WA_Height, 250, WA_Title, (ULONG)"dragtime", WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE, WA_SmartRefresh, TRUE, WA_Activate, TRUE, TAG_DONE))) { printf("no window, screen %lx\n", (ULONG)s); return 20; } printf("window\n"); fflush(stdout);
    printf("exec %d.%d intuition %d.%d graphics %d.%d layers %d.%d, screen %d x %d, depth %ld, bitmap flags %lx\n", SysBase->LibNode.lib_Version, SysBase->LibNode.lib_Revision, IntuitionBase->LibNode.lib_Version, IntuitionBase->LibNode.lib_Revision, GfxBase->LibNode.lib_Version, GfxBase->LibNode.lib_Revision, LayersBase->lib_Version, LayersBase->lib_Revision, s->Width, s->Height, GetBitMapAttr(s->RastPort.BitMap, BMA_DEPTH), GetBitMapAttr(s->RastPort.BitMap, BMA_FLAGS));
    { struct Layer *l; for (i = 0, l = s->LayerInfo.top_layer; l; l = l->back) i++; printf("%d layers\n", i); } Delay(50); fflush(stdout); all(FALSE); hook(TRUE); all(TRUE); hook(FALSE); CloseWindow(w); while (nu) CloseWindow(u[--nu]); if (own) CloseScreen(s); else UnlockPubScreen(NULL, s); printf("ended\n"); return 0;
}
