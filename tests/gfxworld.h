/* SPDX-License-Identifier: MPL-2.0 */
/* two equal worlds, one for 3.1's calls and one for ours: a bitmap, layers on it, a super bitmap; and the comparison of every byte. For blitcmp.c and linecmp.c */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/regions.h>
#include <graphics/rastport.h>
#include <graphics/layers.h>
#include <graphics/clip.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/layers.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define R(r) __asm(#r)
struct GfxBase *GfxBase; struct Library *LayersBase;
#include "gfxcopy.h"
static ULONG seed; static LONG bad, looks; static ULONG rnd(void) { seed = seed * 1103515245 + 12345; return seed >> 16 & 0x7fff; } static LONG rn(LONG n) { return n < 1 ? 0 : (LONG)(rnd() * (ULONG)n >> 15); }
static ULONG rl(void) { return rnd() << 17 ^ rnd() << 8 ^ rnd(); }
#define SIDE(k) GfxBase = (k) ? ours : rom
#define SIZE 24000
#define GUARD 2000
/* one side: memory with a bitmap in it, layers on that, a second bitmap to take from */
static struct Side { UBYTE *mem, *smem; struct BitMap bm, src, sup; struct RastPort rp; struct Layer_Info *li; struct Layer *l[4]; UWORD *mask, *pat; UBYTE *supmem; } S[2];
static int kind, W, H, D, SW, SH, LW, LH; static UBYTE pattern[64 * 8 * 2];
static void setbm(struct BitMap *b, UBYTE *m, int w, int h, int d, int inter)
{
    int i, row = (w + 15 >> 4) * 2; memset(b, 0, sizeof(*b)); b->Rows = h; b->Depth = d; b->BytesPerRow = inter ? row * d : row; b->pad = inter ? 0x805c : 0;
    for (i = 0; i < d; i++) b->Planes[i] = m + (inter ? i * row : i * row * h);
}
static void noise(UBYTE *m, int n) { ULONG *p = (ULONG *)m, x = rl() | 1; for (n /= 4; n--; ) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; *p++ = x; } }
/* scrolling sorts the list, so by the place */
static struct ClipRect *same(struct ClipRect *c, struct ClipRect *d) { for (; d; d = d->Next) if (!memcmp(&c->bounds, &d->bounds, sizeof(c->bounds))) break; return d; }
static BOOL bigworld;                  /* for measuring: always the same size, layer 1 as wide as the picture */
static BOOL world(void)
{
    int k, i, inter, sinter, sd, r[4][4]; W = 40 + rn(280); H = 20 + rn(60); D = 1 + rn(4); SW = 40 + rn(280); SH = 20 + rn(60); sd = 1 + rn(4); if (rn(3)) sd = D; if (bigworld) W = 300, H = 60, D = 3; inter = !bigworld && rn(2); sinter = rn(3) ? inter : rn(2); LW = W; LH = H;
    noise(S[0].mem, SIZE); noise(S[0].smem, SIZE); noise(S[0].supmem, SIZE); noise((UBYTE *)S[0].mask, SIZE); noise((UBYTE *)S[0].pat, 256); noise(pattern, sizeof(pattern));
    CopyMem(S[0].mem, S[1].mem, SIZE); CopyMem(S[0].smem, S[1].smem, SIZE); CopyMem(S[0].supmem, S[1].supmem, SIZE); CopyMem(S[0].mask, S[1].mask, SIZE);
    for (i = 0; i < 4; i++) { r[i][0] = rn(W - 20); r[i][1] = rn(H - 12); r[i][2] = r[i][0] + 8 + rn(W - r[i][0] - 8); r[i][3] = r[i][1] + 6 + rn(H - r[i][1] - 6); if (r[i][2] >= W) r[i][2] = W - 1; if (r[i][3] >= H) r[i][3] = H - 1; }
    if (bigworld) r[1][0] = r[1][1] = 0, r[1][2] = W - 1, r[1][3] = H - 1;
    { int sx = rn(20), sy = rn(8);
    for (k = 0; k < 2; k++) { struct Side *s = &S[k]; SIDE(0); setbm(&s->bm, s->mem + GUARD, W, H, D, inter); setbm(&s->src, s->smem + GUARD, SW, SH, sd, sinter); InitRastPort(&s->rp); s->rp.BitMap = &s->bm; s->li = NULL;
        if (kind) { s->li = NewLayerInfo(); setbm(&s->sup, s->supmem + GUARD, LW = r[1][2] - r[1][0] + 40, LH = r[1][3] - r[1][1] + 20, D, inter);
            for (i = 0; i < 4; i++) { int f = i == 1 ? kind : LAYERSMART; s->l[i] = CreateUpfrontLayer(s->li, &s->bm, r[i][0], r[i][1], r[i][2], r[i][3], f, i == 1 && kind == LAYERSUPER ? &s->sup : NULL); if (!s->l[i]) return FALSE; }
            if (kind != LAYERSUPER) { LW = r[1][2] - r[1][0] + 1; LH = r[1][3] - r[1][1] + 1; } else ScrollLayer(0, s->l[1], sx, sy); s->rp = *s->l[1]->rp; s->l[1]->rp->Mask = 0xff; WaitBlit(); s->rp.Layer = s->l[1]; } } }
    if (kind) { struct ClipRect *c, *d; int p; WaitBlit(); noise(S[0].mem, SIZE); noise(S[0].supmem, SIZE); CopyMem(S[0].mem, S[1].mem, SIZE); CopyMem(S[0].supmem, S[1].supmem, SIZE);       /* the layers were cleared when they were made */
        for (i = 0; i < 4; i++) for (c = S[0].l[i]->ClipRect; c; c = c->Next) if (c->BitMap && (d = same(c, S[1].l[i]->ClipRect)) && d->BitMap) for (p = 0; p < c->BitMap->Depth; p++) for (k = 0; k < c->BitMap->Rows; k++) { UBYTE *m = c->BitMap->Planes[p] + k * c->BitMap->BytesPerRow; int n = (c->bounds.MaxX >> 4) - (c->bounds.MinX >> 4) + 1 << 1; noise(m, n); CopyMem(m, d->BitMap->Planes[p] + k * d->BitMap->BytesPerRow, n); } }
    return TRUE;
}
static void gone(void) { int k, i; WaitBlit(); SIDE(0); for (k = 0; k < 2; k++) if (S[k].li) { for (i = 0; i < 4; i++) if (S[k].l[i]) DeleteLayer(0, S[k].l[i]); DisposeLayerInfo(S[k].li); S[k].li = NULL; } WaitBlit(); }
static int pix(struct BitMap *b, int x, int y) { int i, v = 0; for (i = 0; i < b->Depth; i++) if (b->Planes[i][y * b->BytesPerRow + (x >> 3)] & 128 >> (x & 7)) v |= 1 << i; return v; }
static BOOL quiet;
static struct Layer *valid; static BOOL in(int x, int y) { struct ClipRect *c; if (!valid) return TRUE; for (c = valid->SuperClipRect; c; c = c->Next) if (x >= c->bounds.MinX && x <= c->bounds.MaxX && y >= c->bounds.MinY && y <= c->bounds.MaxY) return TRUE; return FALSE; }
static int where(const char *n, struct BitMap *a, struct BitMap *b, int w, int h)
{
    int x, y, c = 0, x0 = 9999, y0 = 9999, x1 = -1, y1 = -1, fx = 0, fy = 0, p = 0, q = 0, any = 0; w = w + 15 & ~15;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) { int u = pix(a, x, y), v = pix(b, x, y); if (u != v && in(x, y)) { any |= u ^ v; if (!c++) fx = x, fy = y, p = u, q = v; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; } }
    if (c && !quiet) printf("  %s: %d pixels in %d,%d-%d,%d, planes %x first %d,%d rom %x ours %x\n", n, c, x0, y0, x1, y1, any, fx, fy, p, q); return c;
}
static void damage(const char *n, struct Region *r) { struct RegionRectangle *q; if (quiet) return; printf("  %s damage", n); if (r) for (q = r->RegionRectangle; q; q = q->Next) printf(" %d,%d-%d,%d", q->bounds.MinX + r->bounds.MinX, q->bounds.MinY + r->bounds.MinY, q->bounds.MaxX + r->bounds.MinX, q->bounds.MaxY + r->bounds.MinY); printf("\n"); }
static BOOL sameregion(struct Region *a, struct Region *b) { struct Region *x; BOOL r; SIDE(0); x = NewRegion(); OrRegionRegion(a, x); XorRegionRegion(b, x); r = !x->RegionRectangle; DisposeRegion(x); return r; }
#define printf if (!quiet) printf
/* the layer (or bitmap) as the program sees it: 255 where nothing is kept */
static UBYTE old[100][400], new_[2][100][400];
static void image(int k, UBYTE m[100][400])
{
    struct Side *s = &S[k]; int x, y; struct ClipRect *c; struct Layer *l; memset(m, 255, 40000);
    if (!kind) { for (y = 0; y < LH; y++) for (x = 0; x < LW; x++) m[y][x] = pix(&s->bm, x, y); return; }
    l = s->l[1]; if (kind == LAYERSUPER) for (c = l->SuperClipRect; c; c = c->Next) for (y = c->bounds.MinY; y <= c->bounds.MaxY; y++) for (x = c->bounds.MinX; x <= c->bounds.MaxX; x++) if (x >= 0 && y >= 0 && x < LW && y < LH) m[y][x] = pix(&s->sup, x, y);
    for (c = l->ClipRect; c; c = c->Next) if (!c->obscured || c->BitMap) for (y = c->bounds.MinY; y <= c->bounds.MaxY; y++) for (x = c->bounds.MinX; x <= c->bounds.MaxX; x++) { int X = x - l->bounds.MinX + l->Scroll_X, Y = y - l->bounds.MinY + l->Scroll_Y; if (X >= 0 && Y >= 0 && X < 400 && Y < 100) m[Y][X] = c->BitMap ? pix(c->BitMap, x - (c->bounds.MinX & ~15), y - c->bounds.MinY) : pix(&s->bm, x, y); }
}
static BOOL compare(void)
{
    int k; struct ClipRect *c, *d; BOOL diff = FALSE; int n = 0;
    if (memcmp(S[0].mem, S[1].mem, SIZE)) { diff = TRUE; if (!where("picture", &S[0].bm, &S[1].bm, W, H)) printf("  outside the picture\n"); for (k = 0; k < GUARD; k++) if (S[0].mem[k] != S[1].mem[k]) { printf("  before the picture: byte %d\n", k - GUARD); break; } }
    if (memcmp(S[0].smem, S[1].smem, SIZE)) { diff = TRUE; printf("  source changed\n"); }
    if (kind) { if (memcmp(S[0].supmem, S[1].supmem, SIZE)) { valid = S[0].l[1]; if (kind != LAYERSUPER || where("super", &S[0].sup, &S[1].sup, LW, LH)) diff = TRUE; valid = NULL; }
        for (k = 0; k < 4; k++) for (c = S[0].l[k]->ClipRect; c; c = c->Next, n++) if (c->BitMap && (d = same(c, S[1].l[k]->ClipRect)) && d->BitMap) { int w = c->bounds.MaxX - c->bounds.MinX + 1, x, y, off = c->bounds.MinX & 15; for (y = 0; y <= c->bounds.MaxY - c->bounds.MinY; y++) for (x = 0; x < w; x++) if (pix(c->BitMap, x + off, y) != pix(d->BitMap, x + off, y)) { diff = TRUE; printf("  store of layer %d at %d,%d: first %d,%d\n", k, c->bounds.MinX, c->bounds.MinY, x, y); goto next; } next:; }
        if (!sameregion(S[0].l[1]->DamageList, S[1].l[1]->DamageList) || (S[0].l[1]->Flags ^ S[1].l[1]->Flags)) { diff = TRUE; printf("  flags %x %x\n", S[0].l[1]->Flags, S[1].l[1]->Flags); damage("rom", S[0].l[1]->DamageList); damage("ours", S[1].l[1]->DamageList); } }
    if (memcmp(&S[0].rp.Mask, &S[1].rp.Mask, 50)) { UBYTE *a = &S[0].rp.Mask, *b = &S[1].rp.Mask; int i; diff = TRUE; printf("  rastport:"); for (i = 0; i < 50; i++) if (a[i] != b[i]) printf(" %d:%x/%x", i, a[i], b[i]); printf("\n"); }
    return diff;
}
#undef printf
