/* SPDX-License-Identifier: MPL-2.0 */
/* what a drawing call must leave alone: d2-d7/a2-a6 and the stack, the layer's lock, the blitter. Every call with random places in a plain RastPort and in layers (free, partly and wholly hidden, clipped, SMART, SUPER),
 * through the vectors of the library that is there: gfxkeep [rounds] [seed]. 3.1 must pass as well */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/layers.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/layers.h>
#include <graphics/rpattr.h>
#include <graphics/scale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct Library *LayersBase; static ULONG seed = 1; static ULONG rnd(ULONG n) { seed = seed * 1103515245 + 12345; return (seed >> 12) % n; }
typedef struct { ULONG r[15]; ULONG out[15]; ULONG sp0, sp1; APTR f; } Call; static Call k; Call *cur;
extern void go(void);
__asm("	.even\n_go: movem.l d2-d7/a2-a6,-(sp)\n move.l _cur,a0\n move.l sp,120(a0)\n move.l 128(a0),-(sp)\n pea 1f\n move.l 4(sp),-(sp)\n movem.l (a0),d0-d7/a0-a6\n rts\n1: move.l a0,-(sp)\n move.l _cur,a0\n movem.l d0-d7,60(a0)\n movem.l a1-a6,96(a0)\n move.l (sp)+,92(a0)\n addq.l #4,sp\n move.l _cur,a0\n move.l sp,124(a0)\n move.l 120(a0),sp\n movem.l (sp)+,d2-d7/a2-a6\n rts\n");
static int bad; static const char *where;
/* the first three of each call */
static BOOL say(const char *name) { static struct { const char *n; int c; } t[60]; int i; bad++; for (i = 0; i < 59 && t[i].n && t[i].n != name; i++) ; t[i].n = name; return ++t[i].c <= 3; }
/* off, then pairs register, value: 0-7 d, 8-14 a; ended by -1 */
static ULONG call(const char *name, struct Layer *l, WORD off, ...)
{
    ULONG *a = (ULONG *)(&l + 1) + 1; int i; cur = &k; for (i = 0; i < 15; i++) k.r[i] = 0xc0de0000 + 0x101 * i; k.r[14] = (ULONG)GfxBase; for (; (LONG)*a >= 0; a += 2) k.r[a[0]] = a[1]; k.f = (UBYTE *)GfxBase - off; go();
    for (i = 0; i < 15; i++) if ((i >= 2 && i < 8 || i >= 10) && k.out[i] != k.r[i] && say(name)) printf("%s, %s: %c%d %lx -> %lx\n", name, where, i < 8 ? 'd' : 'a', i & 7, k.r[i], k.out[i]);
    if (k.sp0 != k.sp1 && say(name)) printf("%s, %s: stack moved by %ld\n", name, where, k.sp1 - k.sp0);
    if (l && (l->Lock.ss_NestCount || l->Lock.ss_QueueCount != -1 || l->Lock.ss_Owner) && say(name)) { printf("%s, %s: lock %d %d\n", name, where, l->Lock.ss_NestCount, l->Lock.ss_QueueCount); InitSemaphore(&l->Lock); }
    return k.out[0];
}
static struct BitMap *bm, *bm2; static struct TmpRas tr; static struct AreaInfo ai; static WORD vec[200]; static UWORD *chip; static UBYTE pens[4096], pens2[64];
#define X() ((LONG)rnd(230) - 15)
#define Y() ((LONG)rnd(130) - 15)
static void round_(struct RastPort *rp, struct Layer *l)
{
    LONG x = X(), y = Y(), x2 = x + rnd(120), y2 = y + rnd(60), w = 1 + rnd(90), h = 1 + rnd(40); static const char text[] = "The quick brown fox jumps over"; struct TextExtent te; struct RastPort tmp; struct TextFont *f = rp->Font; static WORD poly[16]; int i; struct Rectangle rc;
    call("SetAPen", l, 0x156, 9, rp, 0, rnd(16), -1); call("SetBPen", l, 0x15c, 9, rp, 0, rnd(16), -1); call("SetDrMd", l, 0x162, 9, rp, 0, rnd(8), -1); rp->Mask = rnd(4) ? 255 : rnd(256); SetDrPt(rp, rnd(3) ? 0xffff : rnd(65536)); if (rnd(3)) SetAfPt(rp, NULL, 0); else SetAfPt(rp, chip, 2);
    call("Move", l, 0xf0, 9, rp, 0, x, 1, y, -1); call("Draw", l, 0xf6, 9, rp, 0, x2, 1, rnd(2) ? y2 : y, -1); call("Draw", l, 0xf6, 9, rp, 0, x, 1, y, -1); call("Draw", l, 0xf6, 9, rp, 0, x, 1, y2, -1);
    call("RectFill", l, 0x132, 9, rp, 0, x, 1, y, 2, x2, 3, y2, -1); call("EraseRect", l, 0x32a, 9, rp, 0, x, 1, y, 2, x2, 3, y2, -1); call("WritePixel", l, 0x144, 9, rp, 0, x, 1, y, -1); call("ReadPixel", l, 0x13e, 9, rp, 0, x, 1, y, -1);
    call("SetSoftStyle", l, 0x5a, 9, rp, 0, rnd(8), 1, 7, -1); call("Move", l, 0xf0, 9, rp, 0, x, 1, y, -1); call("Text", l, 0x3c, 9, rp, 8, text, 0, 1 + rnd(30), -1); call("TextLength", l, 0x36, 9, rp, 8, text, 0, 1 + rnd(30), -1); call("TextExtent", l, 0x2b2, 9, rp, 8, text, 0, 1 + rnd(30), 10, &te, -1);
    call("ClearEOL", l, 0x2a, 9, rp, -1); if (!rnd(4)) { call("ClearScreen", l, 0x30, 9, rp, -1); } call("ScrollRaster", l, 0x18c, 9, rp, 0, rnd(20) - 10, 1, rnd(20) - 10, 2, x, 3, y, 4, x2, 5, y2, -1); call("ScrollRasterBF", l, 0x3ea, 9, rp, 0, rnd(20) - 10, 1, rnd(20) - 10, 2, x, 3, y, 4, x2, 5, y2, -1);
    call("BltBitMapRastPort", l, 0x25e, 8, bm2, 0, rnd(30), 1, rnd(30), 9, rp, 2, x, 3, y, 4, w, 5, h, 6, rnd(16) << 4, -1); call("BltMaskBitMapRastPort", l, 0x27c, 8, bm2, 0, rnd(30), 1, rnd(30), 9, rp, 2, x, 3, y, 4, w, 5, h, 6, 0xe0, 10, bm2->Planes[0], -1);
    call("ClipBlit", l, 0x228, 8, rp, 0, x, 1, y, 9, rp, 2, X(), 3, Y(), 4, w, 5, h, 6, 0xc0, -1); call("BltPattern", l, 0x138, 9, rp, 8, rnd(2) ? (ULONG)bm2->Planes[0] : 0, 0, x, 1, y, 2, x2, 3, y2, 4, bm2->BytesPerRow, -1); call("BltTemplate", l, 0x24, 8, bm2->Planes[0], 0, rnd(16), 1, bm2->BytesPerRow, 9, rp, 2, x, 3, y, 4, w, 5, h, -1);
    for (i = 0; i < 16; i += 2) poly[i] = rnd(200), poly[i + 1] = rnd(100); call("PolyDraw", l, 0x150, 9, rp, 0, 1 + rnd(8), 8, poly, -1); call("DrawEllipse", l, 0xb4, 9, rp, 0, x, 1, y, 2, rnd(50), 3, rnd(40), -1);
    rp->TmpRas = &tr; rp->AreaInfo = &ai; if (l) { call("AreaMove", l, 0xfc, 9, rp, 0, 10 + rnd(80), 1, 10 + rnd(40), -1); call("AreaDraw", l, 0x102, 9, rp, 0, 10 + rnd(80), 1, 10 + rnd(40), -1); call("AreaDraw", l, 0x102, 9, rp, 0, 10 + rnd(80), 1, 10 + rnd(40), -1); call("AreaEnd", l, 0x108, 9, rp, -1); call("AreaEllipse", l, 0xba, 9, rp, 0, 50, 1, 40, 2, 1 + rnd(30), 3, 1 + rnd(20), -1); call("AreaEnd", l, 0x108, 9, rp, -1); if (!rnd(4)) call("Flood", l, 0x14a, 9, rp, 2, rnd(2), 0, 10 + rnd(40), 1, 10 + rnd(20), -1); }
    tmp = *rp; tmp.Layer = NULL; tmp.BitMap = bm2; x = rnd(60); y = rnd(30); x2 = x + rnd(60); y2 = y + rnd(20); w = x2 - x + 1; h = y2 - y + 1;
    call("ReadPixelLine8", l, 0x300, 8, rp, 0, x, 1, y, 2, w, 10, pens, 9, &tmp, -1); call("WritePixelLine8", l, 0x306, 8, rp, 0, x, 1, y, 2, w, 10, pens, 9, &tmp, -1); call("ReadPixelArray8", l, 0x30c, 8, rp, 0, x, 1, y, 2, x2, 3, y2, 10, pens, 9, &tmp, -1); call("WritePixelArray8", l, 0x312, 8, rp, 0, x, 1, y, 2, x2, 3, y2, 10, pens, 9, &tmp, -1); call("WriteChunkyPixels", l, 0x420, 8, rp, 0, x, 1, y, 2, x2, 3, y2, 10, pens, 4, w, -1);
    rc.MinX = x; rc.MinY = y; rc.MaxX = x2; rc.MaxY = y2; call("SetFont", l, 0x42, 9, rp, 8, f, -1); call("SetABPenDrMd", l, 0x37e, 9, rp, 0, 1, 1, 0, 2, 1, -1); call("WaitBlit", l, 0xe4, -1); (void)rc; (void)pens2;
}
int main(int c, char **v)
{
    int n = c > 1 ? atoi(v[1]) : 40, i, m; struct RastPort rp; struct Layer_Info *li; struct Layer *l[6], *cover; struct Region *g; struct Rectangle rc = { 20, 10, 90, 50 }; struct BitMap *super; static const char *names[] = { "plain", "free layer", "partly hidden", "wholly hidden", "clipped", "smart", "super" };
    if (c > 2) seed = atoi(v[2]); LayersBase = OpenLibrary("layers.library", 39); chip = AllocMem(8, MEMF_CHIP | MEMF_CLEAR); chip[0] = 0xa5a5; chip[2] = 0x3c3c; bm = AllocBitMap(320, 256, 4, BMF_CLEAR, NULL); bm2 = AllocBitMap(320, 256, 4, BMF_CLEAR, NULL); super = AllocBitMap(320, 256, 4, BMF_CLEAR, NULL); InitTmpRas(&tr, AllocRaster(320, 256), RASSIZE(320, 256)); InitArea(&ai, vec, 40); InitRastPort(&rp); rp.BitMap = bm;
    li = NewLayerInfo(); l[0] = CreateUpfrontLayer(li, bm, 0, 0, 200, 100, LAYERSIMPLE, NULL); l[1] = CreateUpfrontLayer(li, bm, 60, 110, 259, 209, LAYERSIMPLE, NULL); l[2] = CreateUpfrontLayer(li, bm, 100, 120, 180, 180, LAYERSIMPLE, NULL); l[3] = CreateUpfrontLayer(li, bm, 210, 0, 319, 100, LAYERSIMPLE, NULL); l[4] = CreateUpfrontLayer(li, bm, 40, 50, 239, 149, LAYERSMART, NULL); l[5] = CreateUpfrontLayer(li, bm, 0, 150, 199, 249, LAYERSUPER, super); cover = CreateUpfrontLayer(li, bm, 90, 115, 190, 190, LAYERSIMPLE, NULL); g = NewRegion(); OrRectRegion(g, &rc); rc.MinX = 100; rc.MaxX = 104; OrRectRegion(g, &rc); InstallClipRegion(l[3], g);
    for (m = 0; m < 7; m++) { where = names[m]; for (i = 0; i < n; i++) round_(m ? l[m - 1]->rp : &rp, m ? l[m - 1] : NULL); }
    for (i = 0; i < 50 && ((struct GfxBase *)GfxBase)->BlitLock != -1; i++) WaitTOF(); if (i == 50) { bad++; printf("blitter kept\n"); }
    printf("%d rounds, wrong: %d\n", n * 7, bad); WaitBlit(); InstallClipRegion(l[3], NULL); DisposeRegion(g); DeleteLayer(0, cover); for (i = 5; i >= 0; i--) DeleteLayer(0, l[i]); DisposeLayerInfo(li); FreeBitMap(bm); FreeBitMap(bm2); FreeBitMap(super); FreeRaster(tr.RasPtr, 320, 256); FreeMem(chip, 8); return 0;
}
