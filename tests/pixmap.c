/* SPDX-License-Identifier: MPL-2.0 */
/* pixmap: how 3.1's pixel, array and scaling calls behave. To find out; pixcmp compares. pixmap scale | arrays | pixels */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/rastport.h>
#include <graphics/layers.h>
#include <graphics/scale.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/layers.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct GfxBase *GfxBase; struct Library *LayersBase; static ULONG seed = 1; static ULONG rnd(void) { seed = seed * 1103515245 + 12345; return seed >> 16 & 0x7fff; } static LONG rn(LONG n) { return n < 1 ? 0 : (LONG)(rnd() * (ULONG)n >> 15); }
enum { W = 512, H = 256, ROW = W / 8, D = 8 };
static UBYTE *ma, *mb; static struct BitMap a, b;
static int pix(struct BitMap *m, int x, int y) { int i, v = 0; for (i = 0; i < m->Depth; i++) if (m->Planes[i][y * m->BytesPerRow + (x >> 3)] & 128 >> (x & 7)) v |= 1 << i; return v; }
static void put(struct BitMap *m, int x, int y, int v) { int i; for (i = 0; i < m->Depth; i++) { UBYTE *p = &m->Planes[i][y * m->BytesPerRow + (x >> 3)], q = 128 >> (x & 7); if (v >> i & 1) *p |= q; else *p &= ~q; } }
static void maps(int d) { int i; InitBitMap(&a, d, W, H); InitBitMap(&b, d, W, H); for (i = 0; i < d; i++) a.Planes[i] = ma + i * ROW * H, b.Planes[i] = mb + i * ROW * H; }
/* sw source pixels, factors s:d. up: vertical */
static void one(int up, int sw, int s, int d, int sx, int dx)
{
    static struct BitScaleArgs q; int i, n, v; memset(&q, 0, sizeof(q)); q.bsa_XSrcFactor = q.bsa_XDestFactor = q.bsa_YSrcFactor = q.bsa_YDestFactor = 1; q.bsa_SrcBitMap = &a; q.bsa_DestBitMap = &b; q.bsa_XDDA = q.bsa_YDDA = 0x5555; q.bsa_SrcWidth = 2; q.bsa_SrcHeight = 2;
    if (up) q.bsa_SrcHeight = sw, q.bsa_YSrcFactor = s, q.bsa_YDestFactor = d, q.bsa_SrcY = sx, q.bsa_DestY = dx; else q.bsa_SrcWidth = sw, q.bsa_XSrcFactor = s, q.bsa_XDestFactor = d, q.bsa_SrcX = sx, q.bsa_DestX = dx;
    memset(mb, 0, ROW * H * 8); BitMapScale(&q); WaitBlit(); n = up ? q.bsa_DestHeight : q.bsa_DestWidth; printf("%c %d %d %d %d %d %d %d:", up ? 'y' : 'x', sw, s, d, sx, n, q.bsa_XDDA, q.bsa_YDDA);
    for (i = 0; i < n && i < 250; i++) { v = up ? pix(&b, 0, dx + i) : pix(&b, dx + i, 0); printf(" %d", v); } if (!up && n < 400 && (pix(&b, dx + n, 0) || dx && pix(&b, dx - 1, 0))) printf(" BESIDE"); printf("\n");
}
static void scale(void)
{
    static const int f[][3] = { { 20, 1, 1 }, { 20, 1, 2 }, { 20, 2, 1 }, { 21, 2, 1 }, { 20, 3, 2 }, { 20, 2, 3 }, { 20, 3, 1 }, { 20, 1, 3 }, { 40, 7, 3 }, { 40, 3, 7 }, { 40, 20, 21 }, { 40, 21, 20 }, { 40, 100, 33 }, { 33, 33, 100 }, { 100, 100, 1 }, { 1, 1, 100 }, { 60, 5, 4 }, { 60, 4, 5 }, { 60, 6, 4 }, { 60, 4, 6 }, { 1, 5, 4 }, { 1, 3, 1 }, { 3, 100, 1 }, { 60, 16000, 13000 } }; int i, j, k, x, y;
    maps(8); for (k = 0; k < 2; k++) { for (y = 0; y < H; y++) for (x = 0; x < W; x++) if (y < 2 || k) put(&a, x, y, k ? y : x); for (i = 0; i < 24; i++) one(k, f[i][0], f[i][1], f[i][2], 0, 0); for (i = 0; i < 40; i++) { j = 1 + rn(90); one(k, j, 1 + rn(60), 1 + rn(60), rn(20), rn(20)); } }
}
/* the same factors sideways, places that are no whole words */
static void equal(void) { int i, x, y; maps(8); for (y = 0; y < H; y++) for (x = 0; x < W; x++) put(&a, x, y, x); for (i = 0; i < 14; i++) { static const int p[][4] = { { 20, 0, 0, 1 }, { 20, 0, 5, 1 }, { 20, 5, 0, 1 }, { 20, 5, 5, 1 }, { 20, 16, 16, 1 }, { 20, 3, 21, 1 }, { 40, 3, 21, 7 }, { 82, 35, 82, 10 }, { 16, 0, 0, 1 }, { 32, 16, 32, 3 }, { 5, 1, 2, 3 }, { 20, 5, 5, 2 }, { 100, 20, 7, 2 }, { 33, 7, 20, 2 } }; one(0, p[i][0], p[i][3], p[i][3], p[i][1], p[i][2]); } }
#define CHUNKY(rp, x, y, X, Y, a, m) LP7NR(0x420, WriteChunkyPixels, struct RastPort *, rp, a0, LONG, x, d0, LONG, y, d1, LONG, X, d2, LONG, Y, d3, UBYTE *, a, a2, LONG, m, d4, , GfxBase)
static struct RastPort rp, tmp; static UBYTE arr[4096], keep[4096];
static void dump(const char *n, const UBYTE *p, int c) { int i; printf("  %s:", n); for (i = 0; i < c; i++) printf(" %x", p[i]); printf("\n"); }
static void arrays(void)
{
    int i, x, y, n, t; struct BitMap *q; InitRastPort(&rp); maps(8); for (y = 0; y < 16; y++) for (x = 0; x < W; x++) put(&a, x, y, x + y * 3 & 255 | 1), put(&b, x, y, 0); rp.BitMap = &a;
    for (t = 0; t < 8; t++) { if (t == 5) continue; static const int td[] = { 64, 8, 64, 3, 16, 8, 200, 8, 64, 8, 64, 8, 64, 1, 64, 8 }; int w = td[2 * t]; n = t == 2 ? 17 : t == 5 ? 0 : t == 4 ? 70 : 20; if (w < n) n = w < 17 ? 16 : n; q = AllocBitMap(w, 1, td[2 * t + 1], 0, NULL); for (i = 0; i < q->Depth; i++) memset(q->Planes[i], 0xaa, q->BytesPerRow); InitRastPort(&tmp); tmp.BitMap = q;
        memset(arr, 0xee, sizeof(arr)); printf("read %d of temp %d x%d row %d: line %ld", n, w, td[2 * t + 1], q->BytesPerRow, ReadPixelLine8(&rp, 5, 2, n, arr, &tmp)); for (i = 4095; i >= 0 && arr[i] == 0xee; i--) ; printf(" last %d\n", i); dump("line", arr, 40);
        memset(arr, 0xee, sizeof(arr)); if (n) { printf(" array %ld", ReadPixelArray8(&rp, 5, 2, 5 + n - 1, 4, arr, &tmp)); for (i = 4095; i >= 0 && arr[i] == 0xee; i--) ; printf(" last %d", i); for (y = 1; y < 3; y++) { for (i = 0; i < 4000 && (arr[i] != pix(&a, 5, 2 + y) || arr[i + 1] != pix(&a, 6, 2 + y)); i++) ; printf(" row %d at %d", y, i); } printf("\n"); }
        for (i = 0; i < 4096; i++) arr[i] = keep[i] = i * 7 + 1; memset(mb, 0, ROW * H * 8); { struct RastPort o = rp; o.BitMap = &b; o.FgPen = 5; o.DrawMode = t == 6 ? COMPLEMENT : t == 7 ? INVERSVID : JAM1; o.Mask = t == 7 ? 0x3f : 0xff; printf(" write %ld", WritePixelArray8(&o, 5, 2, 5 + n - 1, 4, arr, &tmp)); WaitBlit(); }
        for (x = 0; x < W && !pix(&b, x, 2); x++) ; printf(" from %d", x); for (x = W - 1; x >= 0 && !pix(&b, x, 2); x--) ; printf(" to %d", x); for (i = 4095; i >= 0 && arr[i] == keep[i]; i--) ; printf(" array changed to %d,", i); for (y = 2; y < 5; y++) { for (i = 0; i < 4000 && (keep[i] != pix(&b, 5, y) || keep[i + 1] != pix(&b, 6, y)); i++) ; printf(" row %d from %d", y, i); } printf("\n  got:"); for (i = 0; i < 20; i++) printf(" %x", pix(&b, 5 + i, 2)); printf("\n"); FreeBitMap(q); }
    { memset(mb, 0, ROW * H * 8); for (i = 0; i < 4096; i++) arr[i] = keep[i] = i * 7 + 1; rp.BitMap = &b; for (t = 0; t < 4; t++) { rp.DrawMode = t; rp.Mask = t == 3 ? 0x33 : 0xff; WriteChunkyPixels(&rp, 5, 2 + 4 * t, 24, 4 + 4 * t, arr, 23 + t); WaitBlit(); printf("chunky changed %d:", memcmp(arr, keep, 4096) != 0); for (y = 0; y < 3; y++) { for (i = 0; i < 20 && pix(&b, 5 + i, 2 + 4 * t + y) == (keep[y * (23 + t) + i] & rp.Mask); i++) ; printf(" %d", i); } printf("\n"); }
      WriteChunkyPixels(&rp, 25, 40, 24, 41, arr, 20); WriteChunkyPixels(&rp, 5, 41, 24, 40, arr, 20); WaitBlit(); for (i = 0, y = 38; y < 44; y++) for (x = 0; x < W; x++) i += pix(&b, x, y) != 0; printf("backwards: %d pixels\n", i); }
}
static UBYTE c8[4096];
static void chunky(void)
{
    static const int p[][4] = { { 5, 5, 10, 7 }, { -3, 5, 6, 7 }, { 5, -2, 12, 1 }, { -9, 3, -4, 5 }, { 95, 35, 105, 45 }, { -3, 5, 6, 65536 + 7 }, { 65536 - 3, 5, 6, 7 }, { 65536 - 3, 5, 65536 + 6, 7 }, { 5, 65536 - 2, 12, 65536 + 1 }, { 65536 - 9, 3, 65536 - 4, 5 } }; struct Layer_Info *li = NewLayerInfo(); struct Layer *l; int i, x, y, x0, x1, y0, y1, n; maps(8); l = CreateUpfrontLayer(li, &b, 40, 30, 139, 69, LAYERSMART, NULL);
    for (i = 0; i < 1024; i++) c8[i] = 1 + i; for (i = 0; i < 10; i++) if (i != 5) { SetRast(l->rp, 0); WaitBlit(); memset(mb, 0, ROW * H * 8); CHUNKY(l->rp, p[i][0], p[i][1], p[i][2], p[i][3], c8, 16); WaitBlit(); x0 = y0 = 999; x1 = y1 = -1; n = 0; for (y = 0; y < H; y++) for (x = 0; x < W; x++) if (pix(&b, x, y)) { n++; if (x < x0) x0 = x; if (y < y0) y0 = y; if (x > x1) x1 = x; if (y > y1) y1 = y; } printf("%d,%d %d,%d: %d pixels, layer's %d,%d %d,%d first %d\n", p[i][0], p[i][1], p[i][2], p[i][3], n, x0 - 40, y0 - 30, x1 - 40, y1 - 30, n ? pix(&b, x0, y0) : 0); }
}
static void pixels(void)
{
    static const int kinds[] = { LAYERSIMPLE, LAYERSMART, LAYERSUPER }; int k, m, i, x; struct BitMap sup; struct Layer_Info *li; InitRastPort(&rp); maps(3); rp.BitMap = &b; memset(ma, 0x5a, ROW * H * 8); memset(mb, 0, ROW * H * 8);
    printf("no layer: read"); { static const int p[][2] = { { 0, 0 }, { 511, 255 }, { -1, 0 }, { 0, -1 }, { 512, 0 }, { 519, 3 }, { 0, 256 }, { 0, 257 } }; for (i = 0; i < 8; i++) printf(" %ld", ReadPixel(&rp, p[i][0], p[i][1])); printf(" write"); for (i = 0; i < 8; i++) if (i != 6 && i != 7) printf(" %ld", WritePixel(&rp, p[i][0], p[i][1])); printf("\n"); }
    for (m = 0; m < 8; m++) { printf("mode %d:", m); for (x = 0; x < 16; x++) { put(&b, x + 20, 20, x & 7); SetABPenDrMd(&rp, 5, 2, m); rp.Mask = x < 8 ? 0xff : 0xfd; rp.LinePtrn = 0; WritePixel(&rp, x + 20, 20); WaitBlit(); printf(" %d", pix(&b, x + 20, 20)); } printf("\n"); } rp.Mask = 0xff;
    for (k = 0; k < 3; k++) { struct Layer *l, *l2; li = NewLayerInfo(); InitBitMap(&sup, 3, W, H); for (i = 0; i < 3; i++) sup.Planes[i] = ma + i * ROW * H; l = CreateUpfrontLayer(li, &b, 40, 30, 139, 69, kinds[k], k == 2 ? &sup : NULL); l2 = CreateUpfrontLayer(li, &b, 60, 40, 79, 49, LAYERSMART, NULL); if (k == 2) ScrollLayer(0, l, 10, 5);
        printf("layer kind %d:", k); { static const int p[][2] = { { 0, 0 }, { 99, 39 }, { 100, 39 }, { 99, 40 }, { -1, 0 }, { 25, 12 }, { 109, 44 }, { 110, 44 }, { 5, 2 }, { 300, 200 }, { 511, 255 }, { 512, 255 } }; SetAPen(l->rp, 3); SetDrMd(l->rp, 1); for (i = 0; i < 12; i++) { LONG r = ReadPixel(l->rp, p[i][0], p[i][1]), w = WritePixel(l->rp, p[i][0], p[i][1]); printf(" %ld/%ld/%ld", r, w, ReadPixel(l->rp, p[i][0], p[i][1])); } printf("\n"); }
        /* hidden places */
        { struct BitMap *q = AllocBitMap(64, 1, 3, BMF_CLEAR, NULL); InitRastPort(&tmp); tmp.BitMap = q; for (i = 0; i < 3; i++) memset(q->Planes[i], 0x55, 8); SetRast(l->rp, 6); WaitBlit(); memset(arr, 0xee, 64); printf(" line over the hidden part"); i = ReadPixelLine8(l->rp, 15, 12, 30, arr, &tmp); printf(" %d", i); dump("", arr, 34); i = ReadPixelLine8(l->rp, 90, 12, 30, arr, &tmp); printf(" over the right edge %d", i); dump("", arr, 34); memset(arr, 1, 64); printf(" write there %ld\n", WritePixelLine8(l->rp, 90, 12, 30, arr, &tmp)); FreeBitMap(q); }
        DeleteLayer(0, l2); DeleteLayer(0, l); DisposeLayerInfo(li); }
}
int main(int c, char **v)
{
    setvbuf(stdout, NULL, _IONBF, 0); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); LayersBase = OpenLibrary("layers.library", 39); ma = AllocMem(ROW * H * 8, MEMF_CHIP | MEMF_CLEAR); mb = AllocMem(ROW * H * 8, MEMF_CHIP | MEMF_CLEAR); if (!ma || !mb) return 20;
    if (c > 1) { if (*v[1] == 's') scale(); else if (*v[1] == 'e') equal(); else if (*v[1] == 'c') chunky(); else if (*v[1] == 'a') arrays(); else pixels(); } FreeMem(ma, ROW * H * 8); FreeMem(mb, ROW * H * 8); printf("ended\n"); return 0;
}
