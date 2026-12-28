/* SPDX-License-Identifier: MPL-2.0 */
/* gfxcmp show [SCENE...]   prints what graphics.library does with regions, RastPorts and bitmaps
 * gfxcmp rnd FROM TO        3.1's calls and ours (src/graphics) with the same random input
 * gfxcmp speed              the time of both
 * tests/gfxtest.py runs it. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/regions.h>
#include <graphics/rastport.h>
#include <graphics/rpattr.h>
#include <graphics/text.h>
#include <graphics/layers.h>
#include <graphics/clip.h>
#include <utility/tagitem.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/layers.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define R(r) __asm(#r)
struct GfxBase *GfxBase; struct Library *LayersBase;

static void hex(const char *n, APTR p, int len) { UBYTE *b = p; int i; printf("%-10s", n); for (i = 0; i < len; i++) printf("%s%02x", i & 3 ? "" : " ", b[i]); printf("\n"); }
static struct Rectangle *rc(int a, int b, int c, int d) { static struct Rectangle r[4]; static int n; struct Rectangle *q = &r[n++ & 3]; q->MinX = a; q->MinY = b; q->MaxX = c; q->MaxY = d; return q; }
static void region(const char *n, struct Region *r)
{
    struct RegionRectangle *q, *prev = (struct RegionRectangle *)&r->RegionRectangle; int bad = 0;
    printf("%-10s (%d,%d %d,%d)", n, r->bounds.MinX, r->bounds.MinY, r->bounds.MaxX, r->bounds.MaxY);
    for (q = r->RegionRectangle; q; q = q->Next) { printf(" %d,%d-%d,%d", q->bounds.MinX, q->bounds.MinY, q->bounds.MaxX, q->bounds.MaxY); if (q->Prev != prev) bad++; prev = q; }
    printf("%s\n", bad ? " PREV DIFFERENT" : "");
}
static struct RastPort rp; static struct BitMap bm; static struct TmpRas tr; static struct AreaInfo ai; static UBYTE buf[400];
static void bitmap(const char *n, struct BitMap *b)
{
    int i; if (!b) { printf("%s none\n", n); return; }
    printf("%s bpr %d rows %d flags %x depth %d pad %04x", n, b->BytesPerRow, b->Rows, b->Flags, b->Depth, b->pad);
    for (i = 0; i < 8 && i < b->Depth; i++) printf(" %ld%s", i ? (LONG)(b->Planes[i] - b->Planes[0]) : (LONG)b->Planes[0] & 15, i ? "" : TypeOfMem(b->Planes[0]) & MEMF_CHIP ? "c" : "f");
    printf(" attr h %ld d %ld w %ld f %lx\n", GetBitMapAttr(b, BMA_HEIGHT), GetBitMapAttr(b, BMA_DEPTH), GetBitMapAttr(b, BMA_WIDTH), GetBitMapAttr(b, BMA_FLAGS));
}
#define SCENE(n) if (all || !strcmp(what, n)) { printf("== %s\n", n);
#define END }
static void show(const char *what)
{
    int all = !*what, i, j; struct Region *r, *s; ULONG m;
    SCENE("region") m = AvailMem(0); r = NewRegion(); printf("size %ld\n", m - AvailMem(0)); region("new", r); m = AvailMem(0);
        printf("%d ", OrRectRegion(r, rc(10, 10, 50, 40))); printf("size %ld\n", m - AvailMem(0)); region("or", r); printf("%d ", OrRectRegion(r, rc(30, 20, 80, 60))); region("or", r);
        printf("%d ", ClearRectRegion(r, rc(35, 25, 45, 30))); region("clear", r); printf("%d ", XorRectRegion(r, rc(0, 0, 40, 40))); region("xor", r);
        AndRectRegion(r, rc(20, 5, 70, 50)); region("and", r); s = NewRegion(); OrRectRegion(s, rc(0, 0, 100, 25)); printf("%d ", OrRegionRegion(r, s)); region("orreg", s);
        printf("%d ", XorRegionRegion(r, s)); region("xorreg", s); printf("%d ", AndRegionRegion(r, s)); region("andreg", s); AndRectRegion(r, rc(200, 200, 210, 210)); region("empty", r);
        printf("%d ", OrRegionRegion(r, s)); region("orempty", s); printf("%d ", AndRegionRegion(r, s)); region("andempty", s);
        printf("%d ", OrRectRegion(r, rc(50, 50, 40, 40))); region("inverted", r); ClearRegion(r); printf("%d ", OrRectRegion(r, rc(-100, -50, -20, -10))); region("negative", r); printf("%d ", XorRectRegion(r, rc(-100, -50, -20, -10))); region("xorself", r);
        ClearRegion(r); region("cleared", r); r->bounds = *rc(1, 2, 3, 4); ClearRegion(r); region("bounds", r); ClearRegion(s); printf("%d ", ClearRectRegion(r, rc(0, 0, 5, 5))); region("clear0", r); DisposeRegion(r);
        OrRectRegion(s, rc(1, 1, 5, 5)); OrRectRegion(s, rc(6, 1, 10, 5)); region("beside", s); OrRectRegion(s, rc(1, 6, 10, 9)); region("below", s); printf("%d ", OrRegionRegion(s, s)); region("itself", s); DisposeRegion(s); printf("left %ld\n", (LONG)(m - AvailMem(0)));
    END
    SCENE("rastport") memset(&rp, 0x55, sizeof(rp)); InitRastPort(&rp); printf("font %s\n", rp.Font == GfxBase->DefaultFont ? "default" : "other"); rp.Font = 0; hex("init", &rp, sizeof(rp)); rp.linpatcnt = 7;
        rp.cp_x = rp.cp_y = 0; rp.Flags = 0; memset(rp.minterms, 0x99, 8); m = 0; SetAPen(&rp, 255); hex("same pen", &rp, 48); rp.linpatcnt = 7; SetAPen(&rp, 5); hex("pen 5", &rp, 48); SetBPen(&rp, 0x103); hex("b 103", &rp, 48);
        printf("get %ld %ld %ld %ld\n", GetAPen(&rp), GetBPen(&rp), GetDrMd(&rp), GetOutlinePen(&rp)); for (i = 0; i < 9; i++) { rp.linpatcnt = 7; SetDrMd(&rp, i); hex("mode", &rp.Mask, 24); }
        SetDrMd(&rp, 0xf0); hex("mode f0", &rp.Mask, 24); SetABPenDrMd(&rp, 0x1c1, 0x33, 0x81); hex("abmode", &rp.Mask, 24); printf("outline %ld", SetOutlinePen(&rp, 0x1fe)); hex("", &rp.Mask, 24); printf("get %ld %ld %ld %ld\n", GetAPen(&rp), GetBPen(&rp), GetDrMd(&rp), GetOutlinePen(&rp));
        printf("mask %ld", SetWriteMask(&rp, 0x1a5)); hex("", &rp.Mask, 24); { static LONG x[] = { 0, 1, 2, 3, 4, 7, 8, 100, 255, 256, -1 }; for (i = 0; i < 11; i++) { SetMaxPen(&rp, x[i]); printf("maxpen %ld %02x\n", x[i], rp.Mask); } } Move(&rp, -5, 70000); hex("move", &rp, 52);
        { ULONG a = ~0, b = ~0, c = ~0, d = ~0, e = ~0, f = ~0, g = ~0; struct Rectangle q = { 1, 2, 3, 4 }; struct TagItem t[] = { { RPTAG_APen, 0x109 }, { RPTAG_BPen, 7 }, { RPTAG_DrMd, 1 }, { RPTAG_OutLinePen, 3 }, { RPTAG_WriteMask, 0x3f }, { 0x80000001, 5 }, { TAG_DONE } }, u[] = { { RPTAG_APen, (ULONG)&a }, { RPTAG_BPen, (ULONG)&b }, { RPTAG_DrMd, (ULONG)&c }, { RPTAG_OutLinePen, (ULONG)&d }, { RPTAG_WriteMask, (ULONG)&e }, { RPTAG_MaxPen, (ULONG)&f }, { RPTAG_Font, (ULONG)&g }, { RPTAG_DrawBounds, (ULONG)&q }, { TAG_DONE } };
          rp.Font = (APTR)0x1234; InitBitMap(&bm, 3, 300, 90); rp.BitMap = &bm; rp.Layer = NULL; SetRPAttrsA(&rp, t); hex("tags", &rp.Mask, 24); GetRPAttrsA(&rp, u); printf("got %lx %lx %lx %lx %lx %lx %lx bounds %d,%d %d,%d\n", a, b, c, d, e, f, g, q.MinX, q.MinY, q.MaxX, q.MaxY);
          for (i = 0; i < 9; i++) { rp.Mask = 0xff >> i; GetRPAttrsA(&rp, u + 5); printf(" %02x:%ld", rp.Mask, f); } printf("\n"); t[0].ti_Tag = RPTAG_MaxPen; t[0].ti_Data = 9; t[1].ti_Tag = TAG_DONE; SetRPAttrsA(&rp, t); printf("maxpen 9 mask %x\n", rp.Mask); }
        memset(&ai, 0x55, sizeof(ai)); memset(buf, 0x55, sizeof(buf)); InitArea(&ai, buf, 20); ai.VctrTbl = (WORD *)((ULONG)ai.VctrTbl - (ULONG)buf); ai.VctrPtr = (WORD *)((ULONG)ai.VctrPtr - (ULONG)buf); ai.FlagTbl -= (ULONG)buf; ai.FlagPtr -= (ULONG)buf; hex("area", &ai, sizeof(ai)); printf("tmpras %s", InitTmpRas(&tr, buf, 70000) == &tr ? "same" : "other"); tr.RasPtr -= (ULONG)buf; hex("", &tr, sizeof(tr));
    END
    SCENE("minterms") InitRastPort(&rp); for (i = 0; i < 8; i++) for (j = 0; j < 4; j++) { SetABPenDrMd(&rp, j & 1 ? 255 : 0, j & 2 ? 255 : 0, i); printf("mode %d a %d b %d: ", i, j & 1, j >> 1); hex("", rp.minterms, 8); } END
    SCENE("bitmap") for (i = 1; i < 10; i++) { memset(&bm, 0x55, sizeof(bm)); InitBitMap(&bm, i, i * 37 + (i == 9 ? 65000 : 0), 70000 + i); hex("init", &bm, sizeof(bm)); }
        { static LONG c[][4] = { { 16, 10, 1, 0 }, { 17, 10, 2, 0 }, { 320, 200, 3, 1 }, { 320, 200, 3, 2 }, { 320, 200, 3, 3 }, { 320, 200, 3, 4 }, { 320, 200, 3, 6 }, { 320, 200, 3, 16 }, { 640, 256, 8, 6 }, { 640, 256, 9, 6 }, { 100, 50, 9, 1 }, { 100, 50, 3, 2 }, { 17, 50, 3, 2 }, { 17, 50, 3, 6 }, { 17, 50, 1, 6 }, { 1, 1, 1, 1 }, { 33, 3, 2, 3 }, { 65, 3, 2, 3 }, { 65, 3, 2, 1 }, { 65, 3, 2, 5 }, { 1000, 1000, 2, 5 }, { 8, 8, 8, 0 }, { 8, 8, 8, 4 }, { 8, 8, 1, 4 }, { 320, 200, 3, 9 }, { 5000, 20, 8, 4 }, { 17000, 20, 2, 4 }, { 4000, 20, 8, 6 }, { 2032, 20, 2, 4 }, { 320, 1200, 8, 4 }, { 320, 130, 8, 4 }, { 320, 128, 8, 4 } }; struct BitMap *b, *f = AllocBitMap(200, 20, 3, BMF_INTERLEAVED | BMF_DISPLAYABLE, NULL), *f2 = AllocBitMap(200, 20, 3, 0, NULL); ULONG m0;
          for (j = 0; j < 3; j++) for (i = 0; i < sizeof(c) / 16; i++) { m0 = AvailMem(0); b = AllocBitMap(c[i][0], c[i][1], c[i][2], c[i][3], j == 1 ? f : j == 2 ? f2 : NULL); printf("%s%ldx%ldx%ld f%lx ", j == 1 ? "F" : j == 2 ? "G" : "", c[i][0], c[i][1], c[i][2], c[i][3]); bitmap("", b); if (b) { printf("   used %ld\n", m0 - AvailMem(0)); WaitBlit(); FreeBitMap(b); } if (AvailMem(0) != m0) printf("   LEFT %ld\n", m0 - AvailMem(0)); } FreeBitMap(f); FreeBitMap(f2); FreeBitMap(NULL); }
        InitBitMap(&bm, 3, 320, 200); bm.Planes[0] = AllocRaster(20, 3); printf("raster %s\n", TypeOfMem(bm.Planes[0]) & MEMF_CHIP ? "chip" : "fast"); FreeRaster(bm.Planes[0], 20, 3); bm.Planes[1] = bm.Planes[0] + 40; bm.Planes[2] = bm.Planes[0] + 80; bitmap("own", &bm); bm.BytesPerRow = 120; bitmap("own interleaved", &bm);
        { struct BitMap *b = AllocBitMap(64, 4, 2, BMF_CLEAR, NULL); hex("cleared", b->Planes[0], 32); FreeBitMap(b); }
    END
    SCENE("friend") { static struct { WORD w, h, d, f; } fr[] = { { 200, 20, 3, 6 }, { 200, 20, 3, 4 }, { 200, 20, 3, 0 }, { 200, 20, 3, 2 }, { 320, 20, 1, 2 }, { 100, 20, 3, 0 } }, q[] = { { 17, 10, 3, 0 }, { 17, 10, 3, 2 }, { 100, 10, 3, 0 }, { 100, 10, 3, 4 }, { 200, 20, 3, 0 }, { 200, 90, 3, 0 }, { 200, 20, 3, 8 }, { 200, 20, 2, 0 }, { 200, 20, 2, 2 }, { 200, 20, 4, 0 }, { 200, 20, 1, 0 }, { 400, 20, 3, 0 }, { 400, 20, 3, 16 } };
        for (i = -1; i < 6; i++) { struct BitMap *f = i < 0 ? NULL : AllocBitMap(fr[i].w, fr[i].h, fr[i].d, fr[i].f, NULL), *b; if (i >= 0) printf("friend %dx%dx%d f%x:\n", fr[i].w, fr[i].h, fr[i].d, fr[i].f); for (j = 0; j < 13; j++) { b = AllocBitMap(q[j].w, q[j].h, q[j].d, q[j].f, f); printf(" %dx%dx%d f%x: bpr %d pad %x f %lx", q[j].w, q[j].h, q[j].d, q[j].f, b->BytesPerRow, b->pad, GetBitMapAttr(b, BMA_FLAGS)); if (j % 3 == 2 || j == 12) printf("\n"); FreeBitMap(b); } if (f) FreeBitMap(f); }
        InitBitMap(&bm, 3, 200, 20); printf("hand made friend:"); for (j = 0; j < 13; j++) { struct BitMap *b = AllocBitMap(q[j].w, q[j].h, q[j].d, q[j].f, &bm); printf(" %d/%x", b->BytesPerRow, b->pad); FreeBitMap(b); } printf("\n"); } END
    SCENE("large") { static struct { LONG w, h, d, f; } q[] = { { 16368, 2, 1, 0 }, { 16384, 2, 1, 2 }, { 32000, 2, 2, 0 }, { 33000, 2, 2, 0 }, { 65000, 2, 2, 0 }, { 65535, 2, 2, 0 }, { 65536, 2, 1, 0 }, { 32000, 2, 8, 4 }, { 33000, 2, 8, 4 }, { 65000, 2, 8, 4 }, { 40000, 2, 7, 4 }, { 16, 1024, 8, 4 }, { 16, 5000, 2, 4 }, { 16, 32767, 1, 0 }, { 16, 40000, 1, 0 }, { 16, 40000, 2, 4 }, { 16, 70000, 1, 0 }, { 16, 10, 16, 4 }, { 16, 10, 24, 0 }, { 16, 10, 24, 4 }, { 32000, 8000, 1, 0 }, { -5, 10, 1, 0 } }; for (i = 0; i < 22; i++) { ULONG m0 = AvailMem(0); struct BitMap *b = AllocBitMap(q[i].w, q[i].h, q[i].d, q[i].f, NULL); printf("%ldx%ldx%ld f%lx ", q[i].w, q[i].h, q[i].d, q[i].f); bitmap("", b); if (b) { printf("  used %ld\n", m0 - AvailMem(0)); FreeBitMap(b); } if (m0 != AvailMem(0)) printf("  LEFT %ld\n", m0 - AvailMem(0)); } }
        { static UWORD q[][2] = { { 1, 1 }, { 17, 3 }, { 40000, 3 }, { 65535, 1 }, { 16, 40000 }, { 0, 5 }, { 5, 0 } }; for (i = 0; i < 7; i++) { ULONG m0 = AvailMem(0); PLANEPTR z = AllocRaster(q[i][0], q[i][1]); printf("raster %d %d %s %ld", q[i][0], q[i][1], z ? "" : "none", m0 - AvailMem(0)); if (z) FreeRaster(z, q[i][0], q[i][1]); printf(" %ld\n", m0 - AvailMem(0)); } } END
    SCENE("bounds") { struct Layer_Info *li = NewLayerInfo(); struct Layer *l, *u; struct BitMap *b = AllocBitMap(160, 100, 2, 1, NULL); struct Rectangle q; struct TagItem t[] = { { RPTAG_DrawBounds, (ULONG)&q }, { TAG_DONE } }; struct Region *g = NewRegion();
#define SHOW(n) q.MinX = q.MinY = q.MaxX = q.MaxY = 77; GetRPAttrsA(l->rp, t); printf("%-10s %d,%d %d,%d\n", n, q.MinX, q.MinY, q.MaxX, q.MaxY);
        l = CreateUpfrontLayer(li, b, 20, 10, 99, 79, LAYERSMART, NULL); SHOW("whole") u = CreateUpfrontLayer(li, b, 0, 0, 50, 99, LAYERSMART, NULL); SHOW("left hidden") MoveLayer(0, u, 40, 0); SHOW("middle") ScrollLayer(0, l, 5, 7); SHOW("scrolled") OrRectRegion(g, rc(30, 20, 40, 30)); InstallClipRegion(l, g); SHOW("region") InstallClipRegion(l, NULL); SizeLayer(0, u, 60, 0); MoveLayer(0, u, -30, 0); SHOW("more") MoveLayer(0, u, -10, 0); SHOW("all hidden") DeleteLayer(0, u);
        DeleteLayer(0, l); l = CreateUpfrontLayer(li, b, 20, 10, 99, 79, LAYERSIMPLE, NULL); u = CreateUpfrontLayer(li, b, 0, 0, 50, 99, LAYERSMART, NULL); SHOW("simple") MoveLayer(0, l, 50, 0); SHOW("bitmap end") DeleteLayer(0, u); DeleteLayer(0, l); DisposeLayerInfo(li); FreeBitMap(b); DisposeRegion(g); } END
    SCENE("tall") { static int h[] = { 100, 511, 1000, 1023, 1024, 1025, 2047, 2048, 2049, 4095, 4096, 4097, 5000, 8191, 8192, 8193, 10000, 16383, 16384, 20000, 32768, 40000 }; for (i = 0; i < 22; i++) for (j = 2; j < 9; j += 3) { struct BitMap *b = AllocBitMap(16, h[i], j, 4, NULL); if (b) { printf(" %d*%d:%s", h[i], j, b->pad ? "i" : "-"); FreeBitMap(b); } else printf(" %d*%d:none", h[i], j); } printf("\n"); for (i = 32; i < 33000; i = i * 5 / 4) for (j = 2; j < 9; j += 3) { struct BitMap *b = AllocBitMap(i, 1, j, 4, NULL); if (b) { printf(" %d*%d:%s", i, j, b->pad ? "i" : "-"); FreeBitMap(b); } } printf("\n"); } END
    SCENE("hidden") { struct Layer_Info *li = NewLayerInfo(); struct Layer *l, *u; struct BitMap *b = AllocBitMap(160, 100, 2, 1, NULL), *z = AllocBitMap(200, 150, 2, 1, NULL); struct Rectangle q; struct TagItem t[] = { { RPTAG_DrawBounds, (ULONG)&q }, { TAG_DONE } };
        l = CreateUpfrontLayer(li, b, 20, 10, 99, 79, LAYERSIMPLE, NULL); u = CreateUpfrontLayer(li, b, 0, 0, 159, 99, LAYERSMART, NULL); SHOW("simple hid") MoveLayer(0, l, 1, 0); MoveLayer(0, u, 0, 0); SizeLayer(0, u, -100, 0); SHOW("part") { struct Rectangle z = { 40, 0, 60, 60 }; OrRectRegion(l->DamageList, &z); BeginUpdate(l); SHOW("update") EndUpdate(l, 1); } DeleteLayer(0, u); DeleteLayer(0, l);
        l = CreateUpfrontLayer(li, b, 20, 10, 99, 79, LAYERSUPER | LAYERSMART, z); SHOW("super") ScrollLayer(0, l, 9, 8); SHOW("super scr") u = CreateUpfrontLayer(li, b, 0, 0, 50, 99, LAYERSMART, NULL); SHOW("super hid") DeleteLayer(0, u); DeleteLayer(0, l); DisposeLayerInfo(li); FreeBitMap(b); FreeBitMap(z); } END
    SCENE("div") { static int c[][2] = { { 3, 10 }, { 7, 10 }, { 7, 1000 }, { 2, 100 }, { 24, 94 }, { 50, 26 }, { 1, 3 }, { 2, 3 }, { 4, 3 }, { 5, 3 }, { 71, 14023 }, { 48, 54 } }; for (i = 0; i < 12; i++) { int n = c[i][0], d = c[i][1], last = -1, k = 0; printf("n %d d %d:", n, d); for (j = 0; j < 16384 && k < 24; j++) { int r = (UWORD)ScalerDiv(j, n, d); int q = j * n / d, m = j * n % d; if (r != q && m || !m && r != q) { printf(" %d:%d.%d->%d", j, q, m, r); k++; } last = r; } printf("\n"); (void)last; } } END
    SCENE("chips") { static struct GfxBase g; UBYTE *m = AllocMem(GfxBase->LibNode.lib_NegSize + GfxBase->LibNode.lib_PosSize, MEMF_PUBLIC); struct GfxBase *b = (struct GfxBase *)(m + GfxBase->LibNode.lib_NegSize), *old = GfxBase; CopyMem((UBYTE *)old - old->LibNode.lib_NegSize, m, old->LibNode.lib_NegSize + old->LibNode.lib_PosSize); CacheClearU(); (void)g;
        printf("memtype %x bits %x\n", old->MemType, old->ChipRevBits0); for (i = 0; i < 48; i++) { struct BitMap *z; ULONG f; b->ChipRevBits0 = i & 31; b->MemType = i < 32 ? old->MemType : i - 32; GfxBase = b; z = AllocBitMap(17, 4, 1, 2, NULL); f = GetBitMapAttr(z, 12); GfxBase = old; printf(" %x/%x:%d,%lx", b->ChipRevBits0, b->MemType, z->BytesPerRow, f); FreeBitMap(z); } printf("\n"); FreeMem(m, old->LibNode.lib_NegSize + old->LibNode.lib_PosSize); } END
    SCENE("tall2") for (i = 4050; i < 4100; i += 5) { struct BitMap *b = AllocBitMap(16, i, 2, 4, NULL); printf(" %d:%d", i, b->pad != 0); FreeBitMap(b); } for (i = 4090; i < 4098; i++) { struct BitMap *b = AllocBitMap(16, i, 2, 4, NULL); printf(" %d:%d", i, b->pad != 0); FreeBitMap(b); } printf("\n"); END
    SCENE("wide") { static LONG q[][2] = { { 32700, 2 }, { 32736, 2 }, { 32737, 2 }, { 32752, 2 }, { 32753, 2 }, { 32768, 2 }, { 32769, 2 }, { 26208, 20 }, { 26200, 19 }, { 26224, 20 }, { 26300, 20 }, { 30000, 17 }, { 30000, 18 }, { 32000, 16 }, { 32000, 17 }, { 32700, 16 }, { 16000, 32 }, { 16000, 33 } }; for (i = 0; i < 18; i++) { struct BitMap *b = AllocBitMap(q[i][0], 1, q[i][1], 4, NULL); printf("%ld*%ld bpr %d pad %x\n", q[i][0], q[i][1], b ? b->BytesPerRow : -1, b ? b->pad : 0); if (b) FreeBitMap(b); } } END
    SCENE("scale") for (i = 0; i < 40; i++) { static UWORD a[] = { 0, 1, 2, 3, 7, 10, 33, 100, 1000, 1023, 16383 }; int x = a[i % 11], y = a[1 + i * 7 % 10], z = a[1 + i * 3 % 10]; printf("%d*%d/%d=%d ", x, y, z, (int)ScalerDiv(x, y, z)); } printf("\n"); END
}

/* ---- 3.1's calls against ours, on the same input ---- */
#include "gfxcopy.h"
static ULONG seed; static LONG bad, looks; static ULONG rnd(void) { seed = seed * 1103515245 + 12345; return seed >> 16 & 0x7fff; } static LONG rn(LONG n) { return (LONG)(rnd() * (ULONG)n >> 15); }
static ULONG rl(void) { return rnd() << 17 ^ rnd() << 8 ^ rnd(); }
#define SIDE(k) GfxBase = (k) ? ours : rom
#define GRID 90
static UBYTE grid[2][GRID][GRID];
static BOOL paint(struct Region *g, UBYTE to[GRID][GRID], const char *what)
{
    struct RegionRectangle *q, *prev = (struct RegionRectangle *)&g->RegionRectangle; int x, y, x0 = 999, y0 = 999, x1 = -999, y1 = -999; memset(to, 0, GRID * GRID);
    for (q = g->RegionRectangle; q; prev = q, q = q->Next) { int a = q->bounds.MinX + g->bounds.MinX, b = q->bounds.MinY + g->bounds.MinY, c = q->bounds.MaxX + g->bounds.MinX, d = q->bounds.MaxY + g->bounds.MinY;
        if (q->Prev != prev || a > c || b > d) { printf("%s: broken list\n", what); return FALSE; } if (a < x0) x0 = a; if (b < y0) y0 = b; if (c > x1) x1 = c; if (d > y1) y1 = d;
        for (y = b; y <= d; y++) for (x = a; x <= c; x++) if (to[y + 20][x + 20]++) { printf("%s: rectangles overlap\n", what); return FALSE; } }
    if (what[0] == 'r') { if (g->RegionRectangle && (x0 < g->bounds.MinX || y0 < g->bounds.MinY || x1 > g->bounds.MaxX || y1 > g->bounds.MaxY)) { printf("rom: box too small\n"); return FALSE; } return TRUE; }     /* 3.1 leaves some boxes too large */
    if (g->RegionRectangle ? x0 != g->bounds.MinX || y0 != g->bounds.MinY || x1 != g->bounds.MaxX || y1 != g->bounds.MaxY : what[0] == 'o' && (g->bounds.MinX | g->bounds.MinY | g->bounds.MaxX | g->bounds.MaxY)) { printf("%s: wrong bounds\n", what); return FALSE; } return TRUE;
}
static LONG doit(int op, struct Region **g, struct Rectangle *r, int a, int b)
{
    switch (op) { case 0: case 1: case 2: return OrRectRegion(g[a], r); case 3: return ClearRectRegion(g[a], r); case 4: return XorRectRegion(g[a], r); case 5: AndRectRegion(g[a], r); return 1;
        case 6: return OrRegionRegion(g[b], g[a]); case 7: return XorRegionRegion(g[b], g[a]); case 8: return AndRegionRegion(g[b], g[a]); default: ClearRegion(g[a]); return 1; }
}
static LONG count(struct Region *g) { struct RegionRectangle *q; LONG n = 0; for (q = g->RegionRectangle; q; q = q->Next) n++; return n; }
static volatile LONG left; static struct Task *volatile mine; typedef APTR (*allocf)(register ULONG R(d0), register ULONG R(d1), register struct ExecBase *R(a6)); static allocf oldalloc;
static APTR alloc(register ULONG n R(d0), register ULONG f R(d1), register struct ExecBase *sys R(a6)) { if (left > 0 && sys->ThisTask == mine && !--left) return NULL; return oldalloc(n, f, sys); }
static void regions(int steps)
{
    struct Region *g[2][3]; int i, k, s; LONG res[2], n[2] = { 0, 0 }, refused = 0; for (k = 0; k < 2; k++) { SIDE(k); for (i = 0; i < 3; i++) g[k][i] = NewRegion(); }
    mine = FindTask(NULL); Forbid(); oldalloc = (allocf)SetFunction((struct Library *)SysBase, -198, (APTR)alloc); Permit();
    for (s = 0; s < steps && bad < 9; s++) { int op = rn(11), a = rn(3), b = rn(3), x = rn(60) - 20, y = rn(60) - 20; struct Rectangle r; r.MinX = x; r.MinY = y; r.MaxX = x + rn(rn(4) ? 15 : 28); r.MaxY = y + rn(rn(4) ? 15 : 28); if (op == 5 && rn(3)) op = 0; if (op == 10 && rn(4)) op = 1;
        if (a == b && op > 5 && op < 9) b = (a + 1) % 3;
        SIDE(0); res[0] = doit(op, g[0], &r, a, b); SIDE(1);
        for (i = 1; rn(3) == 0 || i > 1; i++) { /* the i-th request for memory fails */
            LONG l; paint(g[1][a], grid[0], "ours"); left = i; res[1] = doit(op, g[1], &r, a, b); l = left; left = 0; if (res[1]) goto done; refused++; if (l > 0) { printf("refused without a reason\n"); bad++; break; } paint(g[1][a], grid[1], "ours"); if (memcmp(grid[0], grid[1], sizeof(grid[0]))) { printf("refused, but changed\n"); bad++; break; } }
        res[1] = doit(op, g[1], &r, a, b); done: looks++;
        if (!paint(g[0][a], grid[0], "rom") | !paint(g[1][a], grid[1], "ours") || memcmp(grid[0], grid[1], sizeof(grid[0])) || !res[0] != !res[1]) { printf("DIFFERS region step %d op %d %d,%d-%d,%d results %ld %ld\n", s, op, r.MinX, r.MinY, r.MaxX, r.MaxY, res[0], res[1]); region("rom", g[0][a]); region("ours", g[1][a]); bad++; }
        n[0] += count(g[0][a]); n[1] += count(g[1][a]); }
    Forbid(); SetFunction((struct Library *)SysBase, -198, (APTR)oldalloc); Permit();
    for (k = 0; k < 2; k++) { SIDE(k); for (i = 0; i < 3; i++) DisposeRegion(g[k][i]); } SIDE(0); printf("regions: rectangles rom %ld ours %ld, %ld refused\n", n[0], n[1], refused);
}
static void rasts(int steps)
{
    static struct RastPort r[2]; ULONG res[2]; int s, k, i, op; UBYTE *p = (UBYTE *)&r[0]; static struct AreaInfo a[2]; static struct TmpRas t[2]; static struct TagItem tags[2][8]; static ULONG got[2][8];
    for (s = 0; s < steps && bad < 9; s++) { ULONG x = rl(), y = rl(), z = rl(); if (rn(3)) x &= 255, y &= 255, z &= 7; for (i = 0; i < sizeof(r[0]); i++) p[i] = rnd(); r[0].Font = rom->DefaultFont; r[0].Layer = NULL; r[1] = r[0]; memset(a, 0x55, sizeof(a)); memset(t, 0x55, sizeof(t)); memset(got, 0x77, sizeof(got)); op = rn(18); memset(tags, 0, sizeof(tags));
        for (i = 0; i < 6; i++) { static ULONG kinds[] = { TAG_IGNORE, TAG_SKIP, RPTAG_APen, RPTAG_BPen, RPTAG_DrMd, RPTAG_OutLinePen, RPTAG_WriteMask, RPTAG_MaxPen, 0x80000001, 0x80000009, TAG_DONE, RPTAG_Font, 0x80000009 }; int m = rn(13); tags[0][i].ti_Tag = kinds[m]; tags[0][i].ti_Data = m == 1 ? rn(2) : m == 11 ? (ULONG)rom->DefaultFont : rl() >> rn(32); tags[1][i] = tags[0][i]; if (op == 17) for (k = 0; k < 2; k++) if (m > 1) tags[k][i].ti_Data = (ULONG)&got[k][i]; }
        for (k = 0; k < 2; k++) { struct RastPort *q = &r[k]; SIDE(k); res[k] = 0; switch (op) { case 0: InitRastPort(q); break; case 1: SetAPen(q, x); break; case 2: SetBPen(q, x); break; case 3: SetDrMd(q, x); break; case 4: SetABPenDrMd(q, x, y, z); break; case 5: res[k] = GetAPen(q); break; case 6: res[k] = GetBPen(q); break; case 7: res[k] = GetDrMd(q); break; case 8: res[k] = GetOutlinePen(q); break; case 9: res[k] = SetOutlinePen(q, x); break; case 10: res[k] = SetWriteMask(q, x); break;
            case 11: SetMaxPen(q, x); break; case 12: Move(q, x, y); break; case 13: InitArea(&a[k], (APTR)x, (WORD)(y & 0xfff)); break; case 14: InitTmpRas(&t[k], (APTR)x, y); break; case 15: q->Mask = x; tags[k][0].ti_Tag = RPTAG_MaxPen; tags[k][0].ti_Data = (ULONG)&got[k][0]; tags[k][1].ti_Tag = TAG_DONE; GetRPAttrsA(q, tags[k]); break; case 16: SetRPAttrsA(q, tags[k]); break; case 17: GetRPAttrsA(q, tags[k]); break; } }
        looks++; if (memcmp(&r[0], &r[1], sizeof(r[0])) || res[0] != res[1] || memcmp(&a[0], &a[1], sizeof(a[0])) || memcmp(&t[0], &t[1], sizeof(t[0])) || memcmp(got[0], got[1], sizeof(got[0]))) { bad++; printf("DIFFERS rastport op %d %lx %lx %lx results %lx %lx\n", op, x, y, z, res[0], res[1]); hex("rom", &r[0], sizeof(r[0])); hex("ours", &r[1], sizeof(r[0])); hex("rom", got[0], 32); hex("ours", got[1], 32); for (i = 0; i < 7; i++) printf(" %lx=%lx", tags[1][i].ti_Tag, tags[1][i].ti_Data); printf("\n"); hex("rom", &a[0], 20); hex("ours", &a[1], 20); } }
    SIDE(0); printf("rastports done\n");
}
static void bitmaps(int steps)
{
    int s, k, i;
    for (s = 0; s < steps && bad < 9; s++) { struct BitMap *b[2], *f; LONG w = 1 + rn(rn(8) ? 700 : 32000), h = 1 + rn(rn(8) ? 60 : 5000), d = 1 + rn(rn(8) ? 8 : 20), fl = rl() & 0x1f; ULONG used[2], before; if (w * h * d > 4000000) h = 5; if ((w + 63) / 8 * d > 65535) d = 8; if (rn(5) == 0) { w = 16; h = 2040 + rn(2100); d = 2 + rn(2); fl = 4; } SIDE(0); f = rn(2) ? AllocBitMap(100, 20, 1 + rn(8), rl() & 7, NULL) : NULL;
        for (k = 0; k < 2; k++) { SIDE(k); before = AvailMem(0); b[k] = AllocBitMap(w, h, d, fl, f); used[k] = before - AvailMem(0); } looks++;
        if (!b[0] || !b[1]) { if (b[0] || b[1]) { printf("DIFFERS bitmap %ldx%ldx%ld f%lx: %lx %lx\n", w, h, d, fl, b[0], b[1]); bad++; } }
        else { BOOL same = !memcmp(b[0], b[1], 8) && used[0] == used[1]; for (i = 0; i < 16; i += 4) { ULONG x, y; SIDE(0); x = GetBitMapAttr(b[0], i); y = GetBitMapAttr(b[1], i); SIDE(1); if (x != GetBitMapAttr(b[0], i) || y != GetBitMapAttr(b[1], i) || (i == 12 ? (x ^ y) & ~2 : x != y)) same = FALSE; }
            for (i = 0; i < d && i < 8; i++) if (b[0]->pad && b[0]->Planes[i] - b[0]->Planes[0] != b[1]->Planes[i] - b[1]->Planes[0] || !(TypeOfMem(b[1]->Planes[i]) & MEMF_CHIP)) same = FALSE; if (fl & 1) { ULONG n = (ULONG)b[1]->BytesPerRow * b[1]->Rows; UBYTE *p = b[1]->Planes[d > 1 && !b[1]->pad ? 1 : 0]; while (n--) if (*p++) { same = FALSE; break; } }
            if (!same) { printf("DIFFERS bitmap %ldx%ldx%ld f%lx friend %d used %ld %ld\n", w, h, d, fl, f ? f->Depth : 0, used[0], used[1]); SIDE(0); bitmap("rom", b[0]); bitmap("ours", b[1]); bad++; } }
        SIDE(1); before = AvailMem(0); if (rn(2)) { SIDE(0); } FreeBitMap(b[1]); if (AvailMem(0) - before != used[1]) { printf("DIFFERS freed %ld of %ld\n", AvailMem(0) - before, used[1]); bad++; } SIDE(1); FreeBitMap(b[0]); if (f) FreeBitMap(f);
        { LONG q[4]; SIDE(0); InitBitMap(&bm, rn(9), rl() >> rn(32), rl()); memset(&bm, 0, sizeof(bm)); bm.BytesPerRow = rl(); bm.Depth = rn(9); bm.pad = rn(3) ? 0 : 0x805c; for (i = 0; i < 8; i++) bm.Planes[i] = (PLANEPTR)(rl() & (rn(9) ? ~7 : ~1)); if (rn(2)) bm.BytesPerRow &= 0x7ff0; if (!bm.Depth) continue; for (i = 0; i < 4; i++) q[i] = GetBitMapAttr(&bm, i * 4 + (rn(9) ? 0 : 1)); (void)q; }
        { ULONG x = rl(), y = rl(), z = 1 + rn(9); struct BitMap m[2]; memset(m, 0x55, sizeof(m)); for (k = 0; k < 2; k++) { SIDE(k); InitBitMap(&m[k], z, (x >> (y & 15) & 0x7fff) % 32752, y); } if (memcmp(&m[0], &m[1], sizeof(m[0]))) { printf("DIFFERS InitBitMap %ld %lx %lx\n", z, x >> (y & 15), y); bad++; }
          x = rl() & 0x3fff; y = 1 + rn(rn(2) ? 100 : 16383); z = 1 + rn(rn(2) ? 100 : 16383); SIDE(0); s += 0; { ULONG a = ScalerDiv(x, y, z), b; SIDE(1); b = ScalerDiv(x, y, z); if ((UWORD)a != (UWORD)b) { printf("DIFFERS ScalerDiv %ld*%ld/%ld %ld %ld\n", x, y, z, a, b); bad++; } } } }
    SIDE(0); printf("bitmaps done\n");
}
/* our calls through a region of many rectangles, 1/50 s */
static void speed(void)
{
    int k, i, j; struct DateStamp a, b; for (k = 0; k < 2; k++) { struct Region *g, *h; SIDE(k); DateStamp(&a); for (j = 0; j < 40; j++) { seed = 5; g = NewRegion(); h = NewRegion(); for (i = 0; i < 25; i++) { int x = rn(300), y = rn(200); OrRectRegion(i & 1 ? g : h, rc(x, y, x + rn(60), y + rn(60))); } OrRegionRegion(g, h); XorRegionRegion(g, h); AndRegionRegion(g, h); DisposeRegion(g); DisposeRegion(h); } DateStamp(&b); printf("%s: regions %ld", k ? "ours" : "rom", (b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick);
        InitRastPort(&rp); DateStamp(&a); for (i = 0; i < 20000; i++) { SetAPen(&rp, i & 7); Move(&rp, i, i); } DateStamp(&b); printf(", pens %ld", (b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick); DateStamp(&a); for (i = 0; i < 1000; i++) FreeBitMap(AllocBitMap(320, 20, 4, i & 5, NULL)); DateStamp(&b); printf(", bitmaps %ld\n", (b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick); } SIDE(0);
}
int main(int c, char **v)
{
    int i; setvbuf(stdout, NULL, _IOLBF, 0); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); LayersBase = OpenLibrary("layers.library", 39);
    printf("chiprev %x\n", GfxBase->ChipRevBits0);
    if (c > 1 && !strcmp(v[1], "show")) { if (c == 2) show(""); else for (i = 2; i < c; i++) show(v[i]); }
    rom = GfxBase; if (c > 1 && !strcmp(v[1], "rnd")) { dirty = TRUE; ours = copy(); for (i = atoi(v[2]); i < atoi(v[3]); i++) { ULONG m; seed = i * 7919 + 3; m = AvailMem(0); regions(300); rasts(400); bitmaps(60); if (AvailMem(0) != m && i > atoi(v[2])) printf("%ld bytes less\n", m - AvailMem(0)); } printf("%ld differences, %ld looks\n", bad, looks); }
    if (c > 1 && !strcmp(v[1], "speed")) { ours = copy(); speed(); }
    printf("ended\n"); return 0;
}
