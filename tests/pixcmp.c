/* SPDX-License-Identifier: MPL-2.0 */
/* pixcmp rnd FROM TO [KIND]   pixels, pixel arrays, scaling: 3.1's and ours, the same random calls in two equal worlds
 *                             KIND: 0 ReadPixel 1 WritePixel 2 ReadPixelLine8 3 WritePixelLine8 4 ReadPixelArray8 5 WritePixelArray8 6 WriteChunkyPixels 7 BitMapScale
 * pixcmp speed plain|layer    the time of both */
#include "gfxworld.h"
#include <graphics/scale.h>
static const char *names[] = { "ReadPixel", "WritePixel", "ReadPixelLine8", "WritePixelLine8", "ReadPixelArray8", "WritePixelArray8", "WriteChunkyPixels", "BitMapScale" };
#define ARR 40000
static BOOL even, wider; static UBYTE *arr[2], *orig; static int only = -1, shown;
static LONG call(int k, int op, const int *n, struct RastPort *tmp)
{
    struct RastPort *rp = &S[k].rp; int x = n[0], y = n[1], w = n[2], h = n[3], i; UBYTE *a = arr[k] + n[4]; LONG r = 0; struct BitScaleArgs q; ULONG was = seed; SIDE(k);
    switch (op) {
        case 0: for (i = 0; i < 50; i++) { int X = rn(LW + 2 * n[5]) - n[5], Y = rn(LH + 2 * n[5]) - n[5]; r = r * 31 + ReadPixel(rp, X, Y); } break;
        case 1: for (i = 0; i < 50; i++) { int X = rn(LW + 2 * n[5]) - n[5], Y = rn(LH + 2 * n[5]) - n[5]; r = r * 31 + WritePixel(rp, X, Y); } break;
        case 2: r = (UWORD)ReadPixelLine8(rp, x, y, w, a, tmp); break;
        case 3: r = (UWORD)WritePixelLine8(rp, x, y, w, a, tmp); break;
        case 4: r = ReadPixelArray8(rp, x, y, x + w - 1, y + h - 1, a, tmp); break;
        case 5: r = WritePixelArray8(rp, x, y, x + w - 1, y + h - 1, a, tmp); break;
        case 6: WriteChunkyPixels(rp, x, y, x + w - 1, y + h - 1, a, n[6]); break;
        case 7: memset(&q, 0, sizeof(q)); q.bsa_SrcX = n[7]; q.bsa_SrcY = n[8]; q.bsa_SrcWidth = n[9]; q.bsa_SrcHeight = n[10]; q.bsa_XSrcFactor = n[11]; q.bsa_XDestFactor = n[12]; q.bsa_YSrcFactor = n[13]; q.bsa_YDestFactor = n[14]; q.bsa_DestX = x; q.bsa_DestY = y; q.bsa_SrcBitMap = &S[k].src; q.bsa_DestBitMap = &S[k].bm; BitMapScale(&q); r = (LONG)q.bsa_DestWidth << 16 | q.bsa_DestHeight; break;
    }
    WaitBlit(); if (!k) seed = was; return r;
}
static void test(int t)
{
    static const int kinds[] = { 0, 0, LAYERSIMPLE, LAYERSMART, LAYERSUPER }; int i, j, k, n[15], y; LONG r[2]; seed = t * 7919 + 3; for (j = 0; j < 5; j++) rnd(); kind = only == 7 ? 0 : kinds[t % 5]; if (!world()) { gone(); return; }
    for (j = 0; j < 14; j++) { static const UBYTE modes[] = { 1, 0, 1, 2, 3, 4, 5, 6, 7 }; int op = only >= 0 ? only : rn(8), f = rnd(), g = rnd(), m = modes[rn(9)], mk = rn(3) ? 255 : rnd(), big = kind ? rn(3) * 20 : 0, td = rn(3) ? D : 1 + rn(8), stride, w, h; BOOL diff; struct RastPort tmp; struct BitMap *tb;
        if (op == 7 && kind) op = 6; memset(n, 0, sizeof(n)); n[5] = big;
        w = 1 + rn(rn(2) ? 24 : LW + big); h = op == 2 || op == 3 ? 1 : 1 + rn(rn(2) ? 6 : LH); if (!big) { if (w > LW) w = LW; } n[0] = big ? rn(LW + 2 * big - w / 2) - big : rn(LW - w + 1); n[1] = big ? rn(LH + 2 * big - h / 2) - big : rn(LH - h + 1); n[2] = w; n[3] = h; n[4] = rn(2) ? 0 : rn(8); n[6] = w + rn(20); if (!(SysBase->AttnFlags & AFF_68020)) { n[4] &= ~1; if (even) n[6] = n[6] + 1 & ~1; }        /* 3.1 takes no odd arrays on a 68000 */
        if (op == 6 && wider) { while (n[2] < 9) n[2]++; w = n[2]; n[6] = w + rn(20); if (n[0] + w > LW && !big) n[0] = LW - w; } if (op == 7) { int dw, dh; do { n[7] = rn(SW); n[8] = rn(SH); n[9] = 1 + rn(SW - n[7]); n[10] = 1 + rn(SH - n[8]); for (i = 11; i < 15; i++) n[i] = 1 + rn(rn(3) ? 12 : 200); if (!rn(4)) n[11] = n[12]; if (!rn(4)) n[13] = n[14]; dw = ScalerDiv(n[9], n[12], n[11]); dh = ScalerDiv(n[10], n[14], n[13]); } while (dw > W || dh > H); n[0] = rn(W - dw + 1); if (n[11] == n[12] && (n[7] & 15) > (n[0] & 15)) n[7] &= ~15;       /* 3.1 fills the row with one word then */ n[1] = rn(H - dh + 1); }
        SIDE(0); if (!(tb = AllocBitMap(w + 15 & ~15, 1, td, BMF_CLEAR, NULL))) break; InitRastPort(&tmp); tmp.BitMap = tb; stride = op == 6 ? n[6] : w + 15 & ~15; noise(orig, ARR); if (op == 2 || op == 4) memset(orig, 0xee, ARR);
        for (k = 0; k < 2; k++) { SIDE(0); CopyMem(orig, arr[k], ARR); SetABPenDrMd(&S[k].rp, f, g, m); S[k].rp.Mask = mk; } if (!kind) image(0, old);
        r[0] = call(0, op, n, &tmp); SIDE(0); for (i = 0; i < td; i++) memset(tb->Planes[i], 0, tb->BytesPerRow); r[1] = call(1, op, n, &tmp); looks++; quiet = TRUE; diff = FALSE;
        if (op == 2 || op == 4) { for (y = 0; y < h && !diff; y++) for (i = 0; i < w; i++) if (arr[0][n[4] + y * stride + i] != arr[1][n[4] + y * stride + i]) { diff = TRUE; printf("  array row %d column %d: rom %x ours %x\n", y, i, arr[0][n[4] + y * stride + i], arr[1][n[4] + y * stride + i]); break; } for (i = 0; i < ARR; i++) if (arr[1][i] != 0xee && (i < n[4] || i >= n[4] + (h - 1) * stride + w)) { printf("OURS WRITES BESIDE THE ARRAY %d\n", i); break; } }
        else if (memcmp(arr[1], orig, ARR)) printf("OURS CHANGED THE ARRAY\n");
        if (compare() || r[0] != r[1] || diff) { bad++; shown++; quiet = FALSE; printf("DIFFERS %d/%d %s kind %d mode %d pens %x %x mask %x temp depth %d size %dx%dx%d results %lx %lx at %d,%d %dx%d array+%d big %d row %d", t, j, names[op], kind, m, f & 255, g & 255, mk & 255, td, LW, LH, D, r[0], r[1], n[0], n[1], w, h, n[4], big, stride); if (op == 7) printf(" from %d,%d %dx%dx%d x %d:%d y %d:%d", n[7], n[8], n[9], n[10], S[0].src.Depth, n[11], n[12], n[13], n[14]); printf("\n"); compare();
            if (!kind && (op == 3 || op == 5 || op == 6)) for (k = 0; k < 2; k++) { int bad = 0, x, pm = mk & (1 << D) - 1 & (op == 6 ? 255 : (1 << td) - 1); image(k, new_[k]); for (y = 0; y < h; y++) for (x = 0; x < w; x++) if (new_[k][n[1] + y][n[0] + x] != (old[n[1] + y][n[0] + x] & ~pm | orig[n[4] + y * stride + x] & pm)) bad++; printf("  %s: %d pixels wrong\n", k ? "ours" : "rom", bad); }
            SIDE(0); FreeBitMap(tb); break; }
        SIDE(0); FreeBitMap(tb);
    }
    gone();
}
static ULONG now(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }
static void speed(int which)
{
    int k, i, d; static struct BitScaleArgs q; for (d = 3; d <= 8; d += 5) { seed = 5; kind = which ? LAYERSMART : 0; bigworld = TRUE; if (!world()) return;
        for (k = 0; k < 2; k++) { ULONG t; struct RastPort *rp = &S[k].rp, tmp; struct BitMap *tb, *b8, *c8, *save = rp->BitMap; struct Layer *l = rp->Layer; UBYTE *a = arr[0]; SIDE(0); tb = AllocBitMap(304, 1, d, BMF_CLEAR, NULL); b8 = AllocBitMap(300, 60, d, BMF_CLEAR, NULL); c8 = AllocBitMap(300, 60, d, BMF_CLEAR, NULL); if (!tb || !b8 || !c8) { printf("no memory\n"); return; } InitRastPort(&tmp); tmp.BitMap = tb; if (d == 8) { rp->BitMap = b8; if (l) rp->Layer = NULL; } SIDE(k); printf("%s %s %d planes:", which ? "layer" : "plain", k ? "ours" : "rom ", d); SetAPen(rp, 5);
#define T(name, count, what) t = now(); for (i = 0; i < count; i++) { what; } WaitBlit(); printf(" %s %ld", name, now() - t)
            T("ReadPixel", 4000, ReadPixel(rp, 7 + (i & 31), 9)); T("WritePixel", 4000, WritePixel(rp, 7 + (i & 31), 9)); T("read line", 300, ReadPixelLine8(rp, 0, 9, 288, a, &tmp)); T("write line", 300, WritePixelLine8(rp, 0, 9, 288, a, &tmp)); T("at 5", 300, WritePixelLine8(rp, 5, 9, 288, a, &tmp)); T("write 16x16", 200, WritePixelArray8(rp, 16, 5, 31, 20, a, &tmp)); T("read 16x16", 200, ReadPixelArray8(rp, 16, 5, 31, 20, a, &tmp)); T("write array", 10, WritePixelArray8(rp, 0, 5, 287, 44, a, &tmp)); T("chunky", 10, WriteChunkyPixels(rp, 0, 5, 287, 44, a, 288));
            memset(&q, 0, sizeof(q)); q.bsa_SrcBitMap = b8; q.bsa_DestBitMap = c8; q.bsa_SrcWidth = 280; q.bsa_SrcHeight = 50; q.bsa_XSrcFactor = q.bsa_YSrcFactor = 2; q.bsa_XDestFactor = q.bsa_YDestFactor = 1; T("half", 10, BitMapScale(&q)); q.bsa_SrcWidth = 140; q.bsa_SrcHeight = 28; q.bsa_XSrcFactor = q.bsa_YSrcFactor = 1; q.bsa_XDestFactor = q.bsa_YDestFactor = 2; T("double", 10, BitMapScale(&q)); q.bsa_XSrcFactor = q.bsa_YSrcFactor = 3; q.bsa_XDestFactor = q.bsa_YDestFactor = 4; T("4:3", 10, BitMapScale(&q)); q.bsa_XSrcFactor = q.bsa_XDestFactor = 1; T("only up", 10, BitMapScale(&q));
            printf("\n"); rp->BitMap = save; rp->Layer = l; SIDE(0); FreeBitMap(tb); FreeBitMap(b8); FreeBitMap(c8); }
        gone(); }
}
void __chkabort(void) { }
int main(int c, char **v)
{
    int i; setvbuf(stdout, NULL, _IOLBF, 0); rom = GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); LayersBase = OpenLibrary("layers.library", 39); dirty = c > 1 && !strcmp(v[1], "rnd"); ours = copy();
    for (i = 0; i < 2; i++) { S[i].mem = AllocMem(SIZE, MEMF_CHIP); S[i].smem = AllocMem(SIZE, MEMF_CHIP); S[i].supmem = AllocMem(SIZE, MEMF_CHIP); S[i].mask = AllocMem(SIZE, MEMF_CHIP); S[i].pat = AllocMem(256, MEMF_CHIP); arr[i] = AllocMem(ARR, MEMF_PUBLIC); if (!S[i].pat || !S[i].mask || !arr[i]) { printf("no memory\nended\n"); return 20; } } orig = AllocMem(ARR, MEMF_PUBLIC);
    if (c > 3 && !strcmp(v[1], "rnd")) { ULONG m = 0, t0 = now(); if (c > 4) only = atoi(v[4]); if (c > 5) { even = atoi(v[5]) & 1; wider = atoi(v[5]) & 2; } for (i = atoi(v[2]); i < atoi(v[3]) && shown < 12 && now() - t0 < 2000; i++) { test(i); if (i == atoi(v[2]) + 5) m = AvailMem(0); } if (m && AvailMem(0) + 200 < m) printf("%ld bytes less\n", m - AvailMem(0)); printf("%ld differences, %ld looks\n", bad, looks); }
    if (c > 1 && !strcmp(v[1], "speed")) speed(c > 2 && v[2][0] == 'l');
    SIDE(0); WaitBlit(); for (i = 0; i < 2; i++) { FreeMem(S[i].mem, SIZE); FreeMem(S[i].smem, SIZE); FreeMem(S[i].supmem, SIZE); FreeMem(S[i].mask, SIZE); FreeMem(S[i].pat, 256); FreeMem(arr[i], ARR); } FreeMem(orig, ARR);
    printf("ended\n"); return 0;
}
