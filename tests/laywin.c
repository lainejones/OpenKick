/* SPDX-License-Identifier: MPL-2.0 */
/* laywin SEED STEPS [SPEED|N]   windows of every kind on a screen of its own, moved, sized, put to the front and back, drawn in, refreshed; prints a checksum of the screen after every step.
 * The same output under two ROMs: the windows look the same. tests/laytest.py win ROM ROM. N: saves the screen before and after that step. SPEED (s): no checksums, no waiting, only the time. */
#include <exec/types.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <graphics/gfxmacros.h>
#include <graphics/layers.h>
#include <graphics/clip.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <stdlib.h>
struct IntuitionBase *IntuitionBase; struct GfxBase *GfxBase;
static ULONG seed; static ULONG rn(ULONG n) { seed = seed * 1103515245 + 12345; return (seed >> 16) % n; }
#define NW 7
static struct Window *w[NW]; static struct Screen *s; static struct BitMap *sup; static LONG refreshes; static BOOL speed; static int save = -9;
static void draw(struct Window *win, int c) { struct RastPort *r = win->RPort; int i; SetDrMd(r, JAM2); for (i = 0; i < 12; i++) { SetAPen(r, (c + i) & 7); RectFill(r, 8 + i * 14, 14 + i * 5, 30 + i * 17, 22 + i * 8); Move(r, 10, 24 + i * 9); Text(r, "The quick brown fox", 19); } }
static void events(void)
{
    int i; struct IntuiMessage *m; for (i = 0; i < NW; i++) while ((m = (struct IntuiMessage *)GetMsg(w[i]->UserPort))) { ULONG c = m->Class; ReplyMsg((struct Message *)m); if (c == IDCMP_REFRESHWINDOW) { refreshes++; BeginRefresh(w[i]); draw(w[i], i); EndRefresh(w[i], TRUE); } }
}
static ULONG sum(void) { ULONG c = 0; int p, y, x; struct BitMap *b = s->RastPort.BitMap; WaitBlit(); for (p = 0; p < 3; p++) for (y = 0; y < b->Rows; y++) { ULONG *q = (ULONG *)(b->Planes[p] + y * b->BytesPerRow); for (x = 0; x < 20; x++) c = (c << 1 | c >> 31) ^ *q++; } return c; }
static void lay(struct Layer *l) { for (; l; l = l->back) { struct ClipRect *c; printf("  %d,%d %d,%d flags %x scroll %d,%d region %d super %d:", l->bounds.MinX, l->bounds.MinY, l->bounds.MaxX, l->bounds.MaxY, l->Flags, l->Scroll_X, l->Scroll_Y, l->ClipRegion != NULL, l->SuperBitMap != NULL); for (c = l->ClipRect; c; c = c->Next) printf(" %s%d,%d %d,%d%s", c->obscured ? "h" : "", c->bounds.MinX, c->bounds.MinY, c->bounds.MaxX, c->bounds.MaxY, c->BitMap ? "s" : ""); if (l->SuperBitMap) { int x, y; struct BitMap *b = l->SuperBitMap; printf("\n    outside:"); for (c = l->SuperClipRect; c; c = c->Next) { ULONG *q = (ULONG *)c; printf(" %s%d,%d %d,%d (%lx %lx %lx %lx)", c->obscured ? "h" : "", c->bounds.MinX, c->bounds.MinY, c->bounds.MaxX, c->bounds.MaxY, q[3], q[6], q[7], q[8]); } printf("\n    super"); for (y = 60; y < 100; y += 4) { printf(" %d:", y); for (x = 100; x < 230; x += 12) printf("%d", (b->Planes[0][y * b->BytesPerRow + (x >> 3)] >> (7 - (x & 7)) & 1) + (b->Planes[1][y * b->BytesPerRow + (x >> 3)] >> (7 - (x & 7)) & 1) * 2); } } printf("\n"); } }
static void dump(const char *f) { BPTR h = Open((STRPTR)f, MODE_NEWFILE); int p, y; struct BitMap *b = s->RastPort.BitMap; for (p = 0; p < 3; p++) for (y = 0; y < 200; y++) Write(h, b->Planes[p] + y * b->BytesPerRow, 80); Close(h); lay(s->LayerInfo.top_layer); }
int main(int c, char **v)
{
    static const ULONG kind[NW] = { WFLG_SIMPLE_REFRESH, WFLG_SMART_REFRESH, WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH, WFLG_SUPER_BITMAP | WFLG_GIMMEZEROZERO | WFLG_NOCAREREFRESH, WFLG_SIMPLE_REFRESH | WFLG_GIMMEZEROZERO, WFLG_SMART_REFRESH, WFLG_SIMPLE_REFRESH };
    int i, n, steps; struct DateStamp a, b;
    if (c < 3) return 20; seed = atoi(v[1]); steps = atoi(v[2]); speed = c > 3 && *v[3] == 's'; save = c > 3 && !speed ? atoi(v[3]) : -9;
    IntuitionBase = (APTR)OpenLibrary("intuition.library", 39); GfxBase = (APTR)OpenLibrary("graphics.library", 39);
    s = OpenScreenTags(NULL, SA_Width, 640, SA_Height, 200, SA_Depth, 3, SA_DisplayID, 0x8000, SA_Title, "laywin", SA_Behind, FALSE, TAG_DONE); if (!s) { printf("no screen\n"); return 20; }
    sup = AllocBitMap(400, 180, 3, BMF_CLEAR, NULL);
    for (i = 0; i < NW; i++) {
        int x = 20 + i * 60, y = 12 + i * 14; char *t = "Window";
        w[i] = OpenWindowTags(NULL, WA_CustomScreen, s, WA_Left, x, WA_Top, y, WA_Width, 200, WA_Height, 80, WA_MinWidth, 60, WA_MinHeight, 40, WA_MaxWidth, 400, WA_MaxHeight, 180, WA_Title, t, WA_IDCMP, IDCMP_REFRESHWINDOW,
            WA_Flags, kind[i] | WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_CLOSEGADGET | WFLG_SIZEGADGET, kind[i] & WFLG_SUPER_BITMAP ? WA_SuperBitMap : TAG_IGNORE, sup, TAG_DONE);
        if (!w[i]) { printf("no window %d\n", i); return 20; } draw(w[i], i);
    }
    if (save >= 0) lay(s->LayerInfo.top_layer); Delay(10); events(); if (!speed) printf("open: %08lx\n", sum());
    DateStamp(&a);
    for (n = 0; n < steps; n++) {
        int op = rn(8); struct Window *q; i = rn(NW); q = w[i];
        { int nw = 60 + rn(300), nh = 40 + rn(120), x, y, col = rn(8); if (nw > 400) nw = 400; x = rn(640 - nw); y = rn(200 - nh);
          switch (op) { case 0: case 1: x = rn(640 - q->Width) - q->LeftEdge; y = rn(200 - q->Height) - q->TopEdge; MoveWindow(q, x, y); break; case 2: ChangeWindowBox(q, x, y, nw, nh); break; case 3: SizeWindow(q, (int)rn(640 - q->LeftEdge > 400 ? 341 : 640 - q->LeftEdge - 60) + 60 - q->Width, (int)rn(200 - q->TopEdge > 180 ? 141 : 200 - q->TopEdge - 40 > 0 ? 200 - q->TopEdge - 40 : 1) + 40 - q->Height); break;
          case 4: WindowToFront(q); break; case 5: WindowToBack(q); break; case 6: draw(q, col); break; case 7: ScrollWindowRaster(q, (int)rn(20) - 10, (int)rn(20) - 10, 10, 15, 100, 60); break; } }
        if (speed) { WaitBlit(); events(); continue; }
        Delay(6); events(); Delay(2); events(); printf("%d op %d on %d: %08lx refreshes %ld\n", n, op, i, sum(), refreshes); if (n == save || n == save - 1) dump(n == save ? "Test:now.raw" : "Test:before.raw");
    }
    if (speed) Delay(5), events(); DateStamp(&b);
    if (speed) printf("%ld ticks, %ld refreshes, %08lx\n", (b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick, refreshes, sum());
    { ULONG m = AvailMem(0); for (i = NW - 1; i >= 0; i--) CloseWindow(w[i]); WaitBlit(); FreeBitMap(sup); CloseScreen(s); printf("closed, %d\n", AvailMem(0) > m); } printf("ended\n"); return 0;
}
