/* SPDX-License-Identifier: MPL-2.0 */
/* blitcmp rnd FROM TO [KIND]   3.1's blitter calls and ours, the same random calls in two equal worlds; every byte of the pictures, stores and of the memory around them is compared
 * blitcmp speed                the time of both */
#include "gfxworld.h"
static const char *names[] = { "BltBitMap", "same bitmap", "BltPattern", "with mask", "BltTemplate", "RectFill", "BltBitMapRP", "MaskBitMap", "ClipBlit", "ClipBlit src", "SetRast", "EraseRect", "ScrollRaster", "ScrollRasterBF", "BltClear" };
static int only = -1, plain_, shown;
static LONG call(int k, int op, int *a, ULONG t)
{
    struct Side *s = &S[k]; struct RastPort *rp = &s->rp, two; LONG r = 0; SIDE(k);
    switch (op) {
        case 0: r = BltBitMap(&s->src, a[0], a[1], &s->bm, a[2], a[3], a[4], a[5], t, a[6], NULL); break;
        case 1: r = BltBitMap(&s->bm, a[0], a[1], &s->bm, a[2], a[3], a[4], a[5], t, a[6], NULL); break;
        case 2: BltPattern(rp, NULL, a[2], a[3], a[2] + a[4] - 1, a[3] + a[5] - 1, 0); break;
        case 3: BltPattern(rp, (APTR)s->mask, a[2], a[3], a[2] + a[4] - 1, a[3] + a[5] - 1, 44); break;
        case 4: BltTemplate((APTR)s->mask, a[0] & 15, 46, rp, a[2], a[3], a[4], a[5]); break;
        case 5: RectFill(rp, a[2], a[3], a[2] + a[4] - 1, a[3] + a[5] - 1); break;
        case 6: BltBitMapRastPort(&s->src, a[0], a[1], rp, a[2], a[3], a[4], a[5], t); break;
        case 7: BltMaskBitMapRastPort(&s->src, a[0], a[1], rp, a[2], a[3], a[4], a[5], t, (APTR)s->mask); break;
        case 8: ClipBlit(rp, a[0], a[1], rp, a[2], a[3], a[4], a[5], t); break;
        case 9: two = *rp; two.Layer = NULL; two.BitMap = &s->src; ClipBlit(&two, a[0], a[1], rp, a[2], a[3], a[4], a[5], t); break;
        case 10: SetRast(rp, t); break;
        case 11: EraseRect(rp, a[2], a[3], a[2] + a[4] - 1, a[3] + a[5] - 1); break;
        case 12: ScrollRaster(rp, a[7], a[8], a[2], a[3], a[2] + a[4] - 1, a[3] + a[5] - 1); break;
        case 13: ScrollRasterBF(rp, a[7], a[8], a[2], a[3], a[2] + a[4] - 1, a[3] + a[5] - 1); break;
        case 14: BltClear(s->mem + GUARD + (a[0] & ~1), t & 2 ? (ULONG)a[5] << 16 | (a[4] & ~1) : a[4] * a[5] & ~1, t); break;
    }
    WaitBlit(); return r;
}
#define printf if (!quiet) printf
/* how many pixels are not what a copy within the layer should give */
static void referee(int *a, int mask)
{
    int k, x, y, n[2], m = mask & ((1 << D) - 1); for (k = 0; k < 2; k++) { image(k, new_[k]); n[k] = 0; for (y = 0; y < LH; y++) for (x = 0; x < LW; x++) { int v = old[y][x]; if (v == 255) continue; if (x >= a[2] && x < a[2] + a[4] && y >= a[3] && y < a[3] + a[5]) { int X = x - a[2] + a[0], Y = y - a[3] + a[1], q = X < LW && Y < LH && X >= 0 && Y >= 0 ? old[Y][X] : 255; if (q != 255) v = v & ~m | q & m; } if (new_[k][y][x] != v) n[k]++; } }
    if (mask < 0) return;
    printf("  referee: %d pixels wrong with rom, %d with ours\n", n[0], n[1]);
}
/* who changed something outside the rectangle, or left pixels of the rectangle alone */
static void outside(int *a)
{
    int k, x, y; struct ClipRect *c; if (kind) { printf("  scroll of layer %d,%d", S[0].l[1]->Scroll_X, S[0].l[1]->Scroll_Y); for (c = S[0].l[1]->ClipRect; c; c = c->Next) printf(" %s%d,%d-%d,%d", c->obscured ? c->BitMap ? "store " : "gone " : "", c->bounds.MinX - S[0].l[1]->bounds.MinX + S[0].l[1]->Scroll_X, c->bounds.MinY - S[0].l[1]->bounds.MinY + S[0].l[1]->Scroll_Y, c->bounds.MaxX - S[0].l[1]->bounds.MinX + S[0].l[1]->Scroll_X, c->bounds.MaxY - S[0].l[1]->bounds.MinY + S[0].l[1]->Scroll_Y); if (kind == LAYERSUPER) for (c = S[0].l[1]->SuperClipRect; c; c = c->Next) printf(" super %d,%d-%d,%d", c->bounds.MinX, c->bounds.MinY, c->bounds.MaxX, c->bounds.MaxY); printf("\n"); }
    for (k = 0; k < 2; k++) { int n = 0, in = 0, x0 = 999, y0 = 999, x1 = -1, y1 = -1; image(k, new_[k]); for (y = 0; y < LH; y++) for (x = 0; x < LW; x++) if (new_[k][y][x] != old[y][x]) { if (x >= a[2] && x < a[2] + a[4] && y >= a[3] && y < a[3] + a[5]) { in++; continue; } n++; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; } printf("  %s changed %d inside, %d outside %d,%d-%d,%d\n", k ? "ours" : "rom", in, n, x0, y0, x1, y1); }
    { int n = 0; for (y = 0; y < LH; y++) for (x = 0; x < LW; x++) if (new_[0][y][x] != new_[1][y][x] && n++ < 3) printf("  at %d,%d was %x rom %x ours %x\n", x, y, old[y][x], new_[0][y][x], new_[1][y][x]); printf("  %d pixels differ in the layer\n", n); }
}
/* scrolling: against what it should be: moved, and what is left of the rectangle in the background colour, or 0 */
static void judge(int *a, int op, int mask, int bg)
{
    int k, x, y, m = mask & ((1 << D) - 1), X1 = a[2] + a[4] - 1, Y1 = a[3] + a[5] - 1; if (X1 >= LW) X1 = LW - 1; if (Y1 >= LH) Y1 = LH - 1;
    for (k = 0; k < 2; k++) { int mv = 0, vac = 0, no = 0, fx = -1, fy = 0; for (y = a[3]; y <= Y1; y++) for (x = a[2]; x <= X1; x++) { int v, X = x + a[7], Y = y + a[8], isv = X < a[2] || X > X1 || Y < a[3] || Y > Y1; if (x < 0 || y < 0 || old[y][x] == 255) continue; if (isv) v = op == 13 ? 0 : bg; else if ((v = old[Y][X]) == 255) continue; v = old[y][x] & ~m | v & m; if (new_[k][y][x] != v) { if (isv) vac++; else mv++; if (fx < 0) fx = x, fy = y; } if (new_[k][y][x] != old[y][x]) no++; }
        printf("  judge %s: moved part %d wrong, vacated part %d wrong, first %d,%d; %d changed\n", k ? "ours" : "rom", mv, vac, fx, fy, no); }
}
#undef printf
static void test(int from, int to)
{
    int i, j, k, a[9]; ULONG t; LONG r[2];
    for (i = from; i < to && shown < 12; i++) { static const int kinds[] = { 0, 0, LAYERSIMPLE, LAYERSMART, LAYERSUPER }; seed = i * 7919 + 3; for (j = 0; j < 5; j++) rnd(); kind = kinds[i % 5]; if (plain_) kind = 0; if (!world()) { gone(); continue; }
        for (j = 0; j < 12; j++) { int op = only == 20 ? rn(2) : only >= 0 ? only : rn(15), ap = 0, sz = 0, clipw = SW < LW ? SW : LW, cliph = SH < LH ? SH : LH, in = op == 1 || op == 8, out; static const UBYTE modes[] = { 1, 0, 1, 2, 3, 4, 5, 6, 7 };
            if (in) clipw = LW, cliph = LH; if (op == 1 || op == 0) { clipw = op ? W : SW < W ? SW : W; cliph = op ? H : SH < H ? SH : H; } if (op == 14 && kind) op = 5;
            a[4] = 1 + rn(clipw); if (op == 14 && a[4] < 2) a[4] = 2; a[5] = 1 + rn(cliph); { int w = in ? op == 1 ? W : LW : SW, h = in ? op == 1 ? H : LH : SH, w2 = op < 2 ? W : LW, h2 = op < 2 ? H : LH; a[0] = rn(w - a[4] + 1); a[1] = rn(h - a[5] + 1); a[2] = rn(w2 - a[4] + 1); a[3] = rn(h2 - a[5] + 1); if (in && rn(2)) { a[2] = a[0] + rn(9) - 4; a[3] = rn(2) ? a[1] : a[1] + rn(5) - 2; if (a[2] < 0) a[2] = 0; if (a[3] < 0) a[3] = 0; if (a[2] + a[4] > w2) a[2] = w2 - a[4]; if (a[3] + a[5] > h2) a[3] = h2 - a[5]; } }
            if (only == 20 || op < 2 && !rn(3)) { int w = op ? W : SW < W ? SW : W; op &= 1; a[4] = a[4] + 15 & ~15; if (a[4] > (w & ~15)) a[4] = w & ~15; for (k = 0; k < 4; k += 2) { a[k] &= ~15; if (a[k] + a[4] > (k || op ? W : SW)) a[k] = 0; } if (!a[4]) a[4] = 1; }        /* whole words */
            out = kind && op != 0 && op != 1 && op != 14 && !rn(4); if (out) { if (op == 7 || op == 6 || op == 9) { a[2] += rn(30) - 15; a[3] += rn(20) - 10; } else if (op != 8) { a[2] += rn(30) - 15; a[3] += rn(20) - 10; } }
            if (kind == LAYERSUPER) { for (k = 0; k < 2; k++) { int m = k ? LH : LW; if (a[2 + k] < 0) a[2 + k] = 0; if (a[2 + k] >= m) a[2 + k] = m - 1; if (a[2 + k] + a[4 + k] > m) a[4 + k] = m - a[2 + k]; } }       /* 3.1 writes outside the super bitmap */
            if (op == 3 && kind == LAYERSMART) op = 2;                 /* where part of the layer is hidden 3.1 leaves out words of the mask, or writes them into the next window */
            if (op == 3 && kind && a[2] + a[4] + 15 > LW) { a[4] = LW - 15 - a[2]; if (a[4] < 1) op = 2, a[4] = 1; }        /* 3.1 writes past the layer */
            a[6] = rn(3) ? 0xff : rnd() & 255; a[7] = rn(4) ? rn(9) - 4 : rn(2 * a[4] + 9) - a[4] - 4; a[8] = rn(4) ? rn(5) - 2 : rn(2 * a[5] + 9) - a[5] - 4; if ((op == 12 || op == 13) && (kind == LAYERSIMPLE || kind == LAYERSMART)) for (k = 0; k < 2; k++) { int m = a[4 + k], room = (k ? LH : LW) - a[2 + k]; if (m > room) m = room; if (m < 1) m = 1; m -= kind == LAYERSIMPLE; if (a[7 + k] > m) a[7 + k] = m; if (-a[7 + k] > m) a[7 + k] = -m; }       /* 3.1 clears past the rectangle, and adds a wrong pixel to the damage */
            t = op == 7 ? rn(2) ? 0xe0 : (rnd() & 15) << 4 : op == 14 ? rl() & 0xffff0007 : op == 10 ? rnd() & 255 : rn(3) ? 0xc0 : (rnd() & 15) << 4;
            if (rn(3) == 0) { ap = 1; sz = rn(6); if (rn(3) == 0) sz = -sz; }
            { UBYTE m = modes[rn(9)], f = rnd(), g = rnd(), mk = rn(3) ? 0xff : rnd(); BOOL ol = op == 5 && !rn(4); for (k = 0; k < 2; k++) { struct RastPort *rp = &S[k].rp; SIDE(0); if (ol) SetOutlinePen(rp, g ^ f); else rp->Flags &= ~AREAOUTLINE; SetABPenDrMd(rp, f, g, m); rp->Mask = mk; rp->AreaPtrn = ap ? (UWORD *)pattern : NULL; rp->AreaPtSz = sz; } }
            if (only >= 0) image(0, old); if (op == 0 && !S[0].src.pad && !rn(3)) { int p = rn(S[0].src.Depth); LONG v = -rn(2); PLANEPTR was[2]; for (k = 0; k < 2; k++) was[k] = S[k].src.Planes[p], S[k].src.Planes[p] = (PLANEPTR)v; for (k = 0; k < 2; k++) r[k] = call(k, 0, a, t); WaitBlit(); for (k = 0; k < 2; k++) S[k].src.Planes[p] = was[k]; }        /* a plane that is all 0 or all 1 */
            else { r[0] = call(0, op, a, t); r[1] = call(1, op, a, t); } looks++; { static struct Side was; (void)was; }
            if (kind) S[0].rp.Flags &= ~FRST_DOT, S[1].rp.Flags &= ~FRST_DOT;         /* 3.1 keeps it when a line of an outline is clipped */
            quiet = TRUE; if (compare() | (r[0] != r[1])) { struct RastPort *rp = &S[0].rp; bad++; shown++; printf("DIFFERS %d/%d %s kind %d from %d,%d to %d,%d size %d,%d scroll %d,%d t %lx mask %x results %ld %ld; rp mode %x pens %x %x mask %x pat %d flags %x; bm %dx%dx%d%s src %dx%dx%d%s layer %dx%d at %d,%d\n", i, j, names[op], kind, a[0], a[1], a[2], a[3], a[4], a[5], a[7], a[8], t, a[6], r[0], r[1], rp->DrawMode, (UBYTE)rp->FgPen, (UBYTE)rp->BgPen, rp->Mask, ap ? sz : 99, rp->Flags, W, H, D, S[0].bm.pad ? "i" : "", SW, SH, S[0].src.Depth, S[0].src.pad ? "i" : "", LW, LH, kind ? S[0].l[1]->bounds.MinX : 0, kind ? S[0].l[1]->bounds.MinY : 0); quiet = FALSE; compare(); if (only >= 0) outside(a); if (only >= 0 && (op == 12 || op == 13)) judge(a, op, rp->Mask, (UBYTE)rp->BgPen); if (op == 8 && t == 0xc0) referee(a, rp->Mask); break; } }
        gone(); }
}
/* which bit of the mask each pixel comes from */
static void maskmap(void)
{
    static const int at[][3] = { { 0, 15, 0 }, { 0, 16, 0 }, { 0, 17, 0 }, { 5, 31, 0 }, { 5, 32, 0 }, { 5, 33, 0 }, { 16, 40, 0 }, { 21, 48, 0 }, { 21, 47, 0 } }; int i, b, x; struct Side *s = &S[0]; SIDE(0); setbm(&s->bm, s->mem, 160, 4, 1, 0); InitRastPort(&s->rp); s->rp.BitMap = &s->bm; SetABPenDrMd(&s->rp, 1, 0, JAM1);
    for (i = 0; i < 9; i++) { static WORD from[160]; memset(from, 0, sizeof(from)); for (b = 0; b < 10; b++) { memset(s->mem, 0, 80); for (x = 0; x < 640; x++) { UBYTE *m = (UBYTE *)s->mask + (x >> 3); if (x >> b & 1) *m |= 128 >> (x & 7); else *m &= ~(128 >> (x & 7)); } BltPattern(&s->rp, (APTR)s->mask, at[i][0], 1, at[i][0] + at[i][1] - 1, 2, 20); WaitBlit(); for (x = 0; x < 160; x++) if (pix(&s->bm, x, 1)) from[x] |= 1 << b; }
        printf("x %d w %d:", at[i][0], at[i][1]); for (x = 0; x < 80; x++) if (from[x] && (!from[x - 1] || !from[x + 1])) printf(" %d<%d", x, from[x]); printf("\n"); }
}
static void maskmap2(void)
{
    int inter, term, b, x, pl; struct Side *s = &S[0]; SIDE(0);
    for (inter = 0; inter < 4; inter++) for (term = 0; term < 4; term++) { static WORD from[3][64]; memset(from, 0, sizeof(from)); setbm(&s->bm, s->mem, 64, 8, 3, inter & 1); setbm(&s->src, s->smem, 80, 8, 3, inter >> 1); InitRastPort(&s->rp); s->rp.BitMap = &s->bm; s->rp.Mask = term > 2 ? 6 : term > 1 ? 5 : 0xff;
        for (b = 0; b < 13; b++) { memset(s->mem, 0, 3000); memset(s->smem, term == 1 ? 0 : 255, 3000); for (x = 0; x < 8192; x++) { UBYTE *m = (UBYTE *)s->mask + (x >> 3); if (x >> b & 1) *m |= 128 >> (x & 7); else *m &= ~(128 >> (x & 7)); }
            BltMaskBitMapRastPort(&s->src, 3, 2, &s->rp, 5, 1, 40, 4, term == 1 ? 0x20 : 0xe0, (APTR)s->mask); WaitBlit(); for (pl = 0; pl < 3; pl++) for (x = 0; x < 64; x++) if (s->bm.Planes[pl][s->bm.BytesPerRow * 1 + (x >> 3)] & 128 >> (x & 7)) from[pl][x] |= 1 << b; }
        for (pl = 0; pl < 3; pl++) { printf("dst %s src %s term %s plane %d:", inter & 1 ? "inter" : "plain", inter & 2 ? "inter" : "plain", term == 1 ? "20" : term == 2 ? "mask 5" : term == 3 ? "mask 6" : "e0", pl); for (x = 0; x < 64; x++) if (from[pl][x] && (!x || !from[pl][x - 1] || !from[pl][x + 1])) printf(" %d<%d", x, from[pl][x]); printf("\n"); } }
}
/* where a pattern's one row and one column land in a layer with a super bitmap */
static void phase(void)
{
    static const int at[][6] = { { 0, 0, 0, 0, 0, 0 }, { 5, 3, 0, 0, 0, 0 }, { 0, 0, 7, 2, 0, 0 }, { 5, 3, 7, 2, 0, 0 }, { 21, 9, 18, 5, 3, 1 }, { 21, 9, 18, 5, 0, 0 } }; int i, x, y; static UWORD pat[8]; struct Side *s = &S[0]; struct Layer *l; struct RastPort *rp; SIDE(0);
    for (i = 0; i < 6; i++) { const int *a = at[i]; memset(s->mem, 0, SIZE); memset(s->supmem, 0, SIZE); setbm(&s->bm, s->mem, 160, 60, 1, 0); setbm(&s->sup, s->supmem, 160, 60, 1, 0); s->li = NewLayerInfo(); l = CreateUpfrontLayer(s->li, &s->bm, a[0], a[1], a[0] + 49, a[1] + 19, LAYERSUPER, &s->sup); ScrollLayer(0, l, a[2], a[3]); rp = l->rp; SetABPenDrMd(rp, 1, 0, JAM1); memset(pat, 0, 16); pat[0] = 0x8000; rp->AreaPtrn = pat; rp->AreaPtSz = 3; RectFill(rp, a[4], a[5], 140, 50); WaitBlit();
        printf("layer %d,%d scroll %d,%d from %d,%d: screen", a[0], a[1], a[2], a[3], a[4], a[5]); for (y = 0; y < 60; y++) for (x = 0; x < 160; x++) if (pix(&s->bm, x, y)) { printf(" %d,%d (layer %d,%d)", x, y, x - a[0] + a[2], y - a[1] + a[3]); y = 60; break; }
        printf(" super"); { int n = 0; for (y = 0; y < 60 && n < 3; y += 1) for (x = 0; x < 160; x++) if (pix(&s->sup, x, y)) { printf(" %d,%d", x, y); n++; x += 47; } } printf("\n"); DeleteLayer(0, l); DisposeLayerInfo(s->li); s->li = NULL; }
}
/* scrolling further than the rectangle: each pixel shows where it came from (yx), bb = background */
static void scrollmap(void)
{
    static const int at[][6] = { { 0, 6, 2, 3, 13, 6 }, { 0, -6, 2, 3, 13, 6 }, { 13, 0, 2, 3, 13, 6 }, { -13, 0, 2, 3, 13, 6 }, { -2, 6, 2, 3, 13, 6 }, { 14, 9, 2, 3, 13, 6 }, { 0, 4, 2, 3, 13, 6 }, { 12, 0, 2, 3, 13, 6 }, { 11, 1, 2, 3, 13, 6 } }; int i, x, y, bf; struct Side *s = &S[0]; SIDE(0);
    for (bf = 0; bf < 2; bf++) for (i = 0; i < 9; i++) { const int *a = at[i]; setbm(&s->bm, s->mem, 64, 10, 8, 0); InitRastPort(&s->rp); s->rp.BitMap = &s->bm; for (y = 0; y < 10; y++) for (x = 0; x < 16; x++) { SetAPen(&s->rp, y * 16 + x); WritePixel(&s->rp, x, y); } SetAPen(&s->rp, 0xcc); SetBPen(&s->rp, 0xbb);
        if (bf) ScrollRasterBF(&s->rp, a[0], a[1], a[2], a[3], a[4], a[5]); else ScrollRaster(&s->rp, a[0], a[1], a[2], a[3], a[4], a[5]); WaitBlit(); printf("scroll%s %d,%d of %d,%d-%d,%d\n", bf ? "BF" : "", a[0], a[1], a[2], a[3], a[4], a[5]);
        for (y = 2; y < 8; y++) { printf("   "); for (x = 0; x < 16; x++) printf(" %02x", pix(&s->bm, x, y)); printf("\n"); } }
}
/* the columns that BltPattern with a mask of ones reaches in a layer, at some places on the screen, with another layer over it from column c on */
static void maskwidth(void)
{
    static const int at[][4] = { { 0, 0, 40, 99 }, { 3, 0, 40, 99 }, { 3, 5, 40, 99 }, { 3, 14, 40, 99 }, { 9, 1, 9, 99 }, { 9, 5, 20, 99 }, { 9, 0, 40, 20 }, { 9, 0, 40, 33 }, { 9, 5, 40, 20 }, { 0, 5, 60, 20 }, { 0, 0, 60, 40 }, { 0, 60, 40, 99 }, { 7, 60, 40, 99 }, { 0, -5, 40, 99 }, { 7, -5, 40, 99 } }; int i, x, b, sm; struct Side *s = &S[0]; struct Layer *l, *o; SIDE(0);
    for (sm = 0; sm < 2; sm++) for (i = 0; i < 15; i++) { const int *a = at[i]; static WORD from[2][160]; memset(from, 0, sizeof(from)); for (b = 0; b < 9; b++) { memset(s->mem, 0, SIZE); setbm(&s->bm, s->mem, 160, 8, 1, 0); s->li = NewLayerInfo(); l = CreateUpfrontLayer(s->li, &s->bm, a[0], 0, a[0] + 79, 7, sm ? LAYERSMART : LAYERSIMPLE, NULL); o = a[3] < 99 ? CreateUpfrontLayer(s->li, &s->bm, a[0] + a[3], 0, a[0] + 79, 7, LAYERSIMPLE, NULL) : NULL;
            for (x = 0; x < 640; x++) { UBYTE *m = (UBYTE *)s->mask + (x >> 3); int v = b == 8 || (x % 160) >> b & 1; if (v) *m |= 128 >> (x & 7); else *m &= ~(128 >> (x & 7)); } SetABPenDrMd(l->rp, 1, 0, JAM1); BltPattern(l->rp, (APTR)s->mask, a[1], 1, a[1] + a[2] - 1, 2, 20); WaitBlit(); if (o) DeleteLayer(0, o);
            for (x = 0; x < 80; x++) if (pix(&s->bm, a[0] + x, 1)) from[0][x] |= 1 << b; DeleteLayer(0, l); DisposeLayerInfo(s->li); s->li = NULL; }
        printf("%s layer at %d, over it from %d, x %d w %d:", sm ? "smart" : "simple", a[0], a[3], a[1], a[2]); for (x = 0; x < 80; x++) if (from[0][x] && (!x || x == 79 || !from[0][x - 1] || !from[0][x + 1] || (from[0][x] & 255) != (from[0][x - 1] & 255) + 1)) printf(" %d<%d", x, from[0][x] & 255); printf("\n"); }
}
/* is a program's own backfill hook called, and with which rectangles */
static int hooked; static struct { WORD a[4]; } hookr[40];
static ULONG myhook(register struct Hook *h __asm("a0"), register struct RastPort *rp __asm("a2"), register struct { struct Layer *l; struct Rectangle r; LONG x, y; } *m __asm("a1")) { if (hooked < 40) CopyMem(&m->r, &hookr[hooked], 8); hooked++; return 0; }
static void hooks(void)
{
    static const ULONG kinds[] = { LAYERSIMPLE, LAYERSMART, LAYERSUPER }; static const char *n[] = { "simple", "smart", "super" }; static struct Hook h; int i, j, k, side; h.h_Entry = (APTR)myhook;
    for (side = 0; side < 2; side++) for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) { struct Side *s = &S[0]; struct Layer *l; SIDE(0); setbm(&s->bm, s->mem, 160, 60, 2, 0); setbm(&s->sup, s->supmem, 160, 60, 2, 0); s->li = NewLayerInfo(); l = CreateUpfrontLayer(s->li, &s->bm, 10, 5, 59, 34, kinds[i], i == 2 ? &s->sup : NULL); InstallLayerHook(l, &h); hooked = 0; SIDE(side);
        if (j == 0) EraseRect(l->rp, 3, 4, 20, 12); else if (j == 1) ScrollRasterBF(l->rp, 4, 3, 3, 4, 70, 40); else ScrollRasterBF(l->rp, 40, 3, 3, 4, 20, 12); WaitBlit();
        printf("%s %s %s: %d calls", side ? "ours" : "rom", n[i], j ? j > 1 ? "BF far" : "BF" : "EraseRect", hooked); for (k = 0; k < hooked && k < 8; k++) printf(" %d,%d-%d,%d", hookr[k].a[0], hookr[k].a[1], hookr[k].a[2], hookr[k].a[3]); printf("\n"); SIDE(0); DeleteLayer(0, l); DisposeLayerInfo(s->li); s->li = NULL; }
}
/* copies within one narrow bitmap: every small distance, against the picture that should come out */
static void narrow(int from, int to)
{
    static UBYTE was[40][96]; int t, k, x, y, bad[2] = { 0, 0 }, said = 0; struct Side *s = &S[0];
    for (t = from; t < to; t++) { int w, h, sx, sy, dx, dy, D_, B, i; seed = t * 7919 + 5; for (i = 0; i < 5; i++) rnd(); B = 48 + 16 * rn(4); if (B > 96) B = 96; D_ = 1 + rn(4); w = 1 + rn(B); h = 1 + rn(30); sx = rn(B - w + 1); sy = rn(40 - h + 1); dx = sx + rn(9) - 4; dy = sy + rn(13) - 6; if (dx < 0) dx = 0; if (dx > B - w) dx = B - w; if (dy < 0) dy = 0; if (dy > 40 - h) dy = 40 - h; i = rn(2);
        for (k = 0; k < 2; k++) { int n = 0, X = 0, Y = 0; SIDE(0); setbm(&s->bm, s->mem, B, 40, D_, i); { UWORD keep = seed; seed = t; noise(s->mem, 3000); seed = keep; } for (y = 0; y < 40; y++) for (x = 0; x < B; x++) was[y][x] = pix(&s->bm, x, y); SIDE(k); BltBitMap(&s->bm, sx, sy, &s->bm, dx, dy, w, h, 0xc0, 0xff, NULL); WaitBlit(); SIDE(0);
            for (y = 0; y < 40; y++) for (x = 0; x < B; x++) { int v = x >= dx && x < dx + w && y >= dy && y < dy + h ? was[y - dy + sy][x - dx + sx] : was[y][x]; if (pix(&s->bm, x, y) != v && !n++) X = x, Y = y; }
            if (n) { bad[k]++; if (k && said++ < 12) printf("%d: %dx40x%d%s %d,%d to %d,%d size %d,%d: %d wrong, first %d,%d\n", t, B, D_, i ? "i" : "", sx, sy, dx, dy, w, h, n, X, Y); } } }
    printf("%d copies, wrong: rom %d ours %d\n", to - from, bad[0], bad[1]);
}
static ULONG now(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }
/* pictures that are too large for one blit on the first Amigas (1008 pixels, 1024 rows): ours with and without the large blits, against 3.1 */
static void large(int from, int to)
{
    enum { BW = 2208, BH = 1300, BPR = BW / 8 }; ULONG size = (ULONG)BPR * BH, z; UBYTE *m[2], *first = AllocMem(size, MEMF_CHIP); int t, k, bad = 0; UBYTE bits = ours->ChipRevBits0; struct BitMap b; struct RastPort rp;
    m[0] = AllocMem(size, MEMF_CHIP); m[1] = AllocMem(size, MEMF_CHIP); if (!first || !m[0] || !m[1]) { printf("no memory\n"); return; }
    seed = 9; noise(first, size);
    for (t = from; t < to; t++) { int w, h, sx, sy, dx, dy, op, term; seed = t * 7919 + 5; for (k = 0; k < 5; k++) rnd(); w = 1 + rn(rn(2) ? BW : 1300); h = 1 + rn(rn(2) ? BH : 40); op = rn(4); sx = rn(BW - w + 1); sy = rn(BH - h + 1); dx = rn(BW - w + 1); dy = rn(BH - h + 1); if (rn(2)) { dx = sx + rn(40) - 20; dy = sy + rn(5) - 2; if (dx < 0) dx = 0; if (dx > BW - w) dx = BW - w; if (dy < 0) dy = 0; if (dy > BH - h) dy = BH - h; } term = rn(3) ? 0xc0 : 0x60; ours->ChipRevBits0 = t & 1 ? bits : bits & ~1;
        for (k = 0; k < 2; k++) { SIDE(0); CopyMem(first, m[k], size); InitBitMap(&b, 1, BW, BH); b.Planes[0] = m[k]; InitRastPort(&rp); rp.BitMap = &b; SIDE(k); SetAPen(&rp, t >> 1 & 1);
            if (op < 2) BltBitMap(&b, sx, sy, &b, dx, dy, w, h, term, 0xff, NULL); else if (op == 2) RectFill(&rp, dx, dy, dx + w - 1, dy + h - 1); else BltTemplate(first + sy * BPR + (sx >> 4) * 2, sx & 15, BPR, &rp, dx, dy, w, h); WaitBlit(); }
        SIDE(0); for (z = 0; z < size / 4 && ((ULONG *)m[0])[z] == ((ULONG *)m[1])[z]; z++) ; if (z < size / 4) { bad++; printf("%d: op %d from %d,%d to %d,%d size %d,%d term %x differs, first at row %ld byte %ld\n", t, op, sx, sy, dx, dy, w, h, term, z * 4 / BPR, z * 4 % BPR); } }
    FreeMem(first, size); FreeMem(m[0], size); FreeMem(m[1], size);
    ours->ChipRevBits0 = bits; printf("%d large ones, %d differences\n", to - from, bad);
}
static WORD loops = -1;
static void speed(void)
{
    int k, i, n; seed = 5; kind = 0; for (n = 0; n < 2; n++) { kind = n ? LAYERSMART : 0; do { seed++; for (i = 0; i < 5; i++) rnd(); } while (!world() || W < 200 || H < 50 || D < 3 || LW < 100 || LH < 20 || SW < 100 || SH < 20 ? gone(), 1 : 0);
        for (k = loops >= 0; k < 2; k++) { ULONG t; struct Side *s = &S[k]; struct RastPort *rp = &s->rp; SIDE(k); printf("%s %s %dx%dx%d:", n ? "layer" : "plain", k ? "ours" : "rom ", W, H, D);
#define T(name, count, what) t = now(); for (i = 0; i < count; i++) { what; } WaitBlit(); printf(" %s %ld", name, now() - t)
            if (loops >= 0) for (;;) { if (loops == 0) RectFill(rp, 5, 2, 12, 9); else if (loops == 1) BltBitMap(&s->src, 3, 1, &s->bm, 20, 2, 12, 8, 0xc0, 0xff, NULL); else if (loops == 2) BltTemplate((APTR)s->mask, 3, 20, rp, 8, 5, 40, 8); else ScrollRaster(rp, 0, 8, 0, 0, 99, 19); }       /* for a profiler */
            T("copy", 1500, BltBitMap(&s->src, 3, 1, &s->bm, 20, 2, 60, 15, 0xc0, 0xff, NULL)); T("small", 3000, BltBitMap(&s->src, 3, 1, &s->bm, 20, 2, 12, 8, 0xc0, 0xff, NULL)); T("fill", 3000, RectFill(rp, 5, 2, 80, 15)); T("tiny", 5000, RectFill(rp, 5, 2, 12, 9)); rp->AreaPtrn = (UWORD *)pattern; rp->AreaPtSz = 1; T("pattern", 2000, RectFill(rp, 5, 2, 80, 15)); rp->AreaPtrn = NULL;
            T("template", 3000, BltTemplate((APTR)s->mask, 3, 20, rp, 8, 5, 40, 8)); T("rastport", 2000, BltBitMapRastPort(&s->src, 3, 1, rp, 20, 2, 60, 15, 0xc0)); T("masked", 1000, BltMaskBitMapRastPort(&s->src, 3, 1, rp, 20, 2, 60, 15, 0xe0, (APTR)s->mask)); T("clipblit", 1500, ClipBlit(rp, 3, 1, rp, 20, 2, 60, 15, 0xc0)); T("scroll", 1000, ScrollRaster(rp, 0, 8, 0, 0, 99, 19)); T("setrast", 1000, SetRast(rp, 1)); printf("\n"); }
        gone(); }
}
/* a break would keep the chip memory: not possible, instead rnd ends by itself after 40 seconds */
void __chkabort(void) { }
int main(int c, char **v)
{
    int k, i; setvbuf(stdout, NULL, _IOLBF, 0); rom = GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); LayersBase = OpenLibrary("layers.library", 39); dirty = c > 1 && !strcmp(v[1], "rnd"); ours = copy(); (void)k;
    for (i = 0; i < 2; i++) { S[i].mem = AllocMem(SIZE, MEMF_CHIP); S[i].smem = AllocMem(SIZE, MEMF_CHIP); S[i].supmem = AllocMem(SIZE, MEMF_CHIP); S[i].mask = AllocMem(SIZE, MEMF_CHIP); S[i].pat = AllocMem(256, MEMF_CHIP); if (!S[i].pat || !S[i].mask) { printf("no memory\nended\n"); return 20; } }
    if (c > 3 && !strcmp(v[1], "rnd")) { ULONG m = 0, t0 = now(); if (c > 4) only = atoi(v[4]); if (c > 5) plain_ = 1; for (i = atoi(v[2]); i < atoi(v[3]) && shown < 12 && now() - t0 < 2000; i++) { test(i, i + 1); if (i == atoi(v[2]) + 5) m = AvailMem(0); } if (m && AvailMem(0) + 200 < m) printf("%ld bytes less\n", m - AvailMem(0)); printf("%ld differences, %ld looks\n", bad, looks); }
    if (c > 1 && !strcmp(v[1], "mask")) { maskmap(); maskmap2(); phase(); }
    if (c > 1 && !strcmp(v[1], "hooks")) hooks();
    if (c > 3 && !strcmp(v[1], "narrow")) narrow(atoi(v[2]), atoi(v[3]));
    if (c > 1 && !strcmp(v[1], "scroll")) { scrollmap(); maskwidth(); }
    if (c > 3 && !strcmp(v[1], "large")) large(atoi(v[2]), atoi(v[3]));
    if (c > 1 && !strcmp(v[1], "speed")) { if (c > 2) loops = atoi(v[2]); speed(); }
    SIDE(0); WaitBlit(); for (i = 0; i < 2; i++) { FreeMem(S[i].mem, SIZE); FreeMem(S[i].smem, SIZE); FreeMem(S[i].supmem, SIZE); FreeMem(S[i].mask, SIZE); FreeMem(S[i].pat, 256); }
    printf("ended\n"); return 0;
}
