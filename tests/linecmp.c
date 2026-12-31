/* SPDX-License-Identifier: MPL-2.0 */
/* linecmp rnd FROM TO [KIND]   lines, ellipses, areas and Flood: 3.1's and ours, the same random calls in two equal worlds
 * linecmp rnd FROM TO KIND 100...   ours against ours with a TmpRas of that many bytes
 * linecmp speed                the time of both */
#include "gfxworld.h"
static const char *names[] = { "Draw", "Draw out", "PolyDraw", "DrawEllipse", "area lines", "area ellipses", "area mixed", "Flood 0", "Flood 1" };
static int only = -1, shown, tell, strips;       /* strips: ours with plenty of TmpRas against ours with that many bytes */ static WORD pts[2][80], vec[2][200]; static struct AreaInfo ai[2]; static struct TmpRas tr[2]; static UBYTE *ras[2]; enum { RAS = 30000 };
static UBYTE fl[2][41];
static LONG call(int k, int op, const int *n, int c)
{
    struct RastPort *rp = &S[k].rp; int i, j; LONG r = 0; const WORD *p = pts[k]; SIDE(k || strips);
    switch (op) {
        case 0: case 1: Move(rp, p[0], p[1]); for (i = 1; i < c; i++) Draw(rp, p[2 * i], p[2 * i + 1]); break;
        case 2: Move(rp, p[0], p[1]); PolyDraw(rp, c - 1, pts[k] + 2); break;
        case 3: for (i = 0; i + 1 < c && i < 4; i += 2) DrawEllipse(rp, p[2 * i], p[2 * i + 1], n[2 * i], n[2 * i + 1]); break;
        case 4: case 5: case 6: for (i = 0; i < c; i++) { if (op == 5 || op == 6 && i > c / 2) r = r << 1 ^ AreaEllipse(rp, p[2 * i], p[2 * i + 1], n[i] % 23, n[i] % 17); else if (!i || !(n[i] % 5))        /* nothing after an ellipse: 3.1 would add a line to an old point, and paint what that encloses */
                 r = r << 1 ^ AreaMove(rp, p[2 * i], p[2 * i + 1]); else r = r << 1 ^ AreaDraw(rp, p[2 * i], p[2 * i + 1]); }
            for (j = 0; j < ai[k].Count; j++) fl[k][j] = ai[k].FlagTbl[j]; fl[k][40] = ai[k].Count; r = r << 1 ^ AreaEnd(rp); break;
        case 7: case 8: r = Flood(rp, op - 7, p[0], p[1]); break;
    }
    WaitBlit(); return r;
}
/* few pixels in the way: for Flood */
static void lines(void)
{
    int i, k, n = 3 + rn(12); for (i = 0; i < n; i++) { int a = rn(LW), b = rn(LH), c = rn(LW), d = rn(LH), p = rnd(); for (k = 0; k < 2; k++) { SIDE(0); if (!i) { UBYTE m = S[k].rp.Mask; S[k].rp.Mask = 255; SetRast(&S[k].rp, p); S[k].rp.Mask = m; } SetAPen(&S[k].rp, p); Move(&S[k].rp, a, b); Draw(&S[k].rp, c, d); } } WaitBlit();
}
static void picture(void)
{
    int k, x, y, n = 0, x0 = LW; for (k = 0; k < 2; k++) image(k, new_[k]); for (y = 0; y < LH; y++) for (x = 0; x < x0; x++) if (new_[0][y][x] != new_[1][y][x]) x0 = x; x0 = x0 > 20 ? x0 - 20 : 0; printf("from column %d\n", x0); for (y = 0; y < LH && n < 24; y++) { for (x = 0; x < LW && new_[0][y][x] == new_[1][y][x]; x++) ; if (x == LW) continue; n++; printf("%3d ", y); for (x = x0; x < LW && x < x0 + 110; x++) { int a = new_[0][y][x], b = new_[1][y][x]; putchar(a == 255 ? ' ' : a == b ? a == old[y][x] ? '.' : '#' : a == old[y][x] ? 'o' : b == old[y][x] ? 'r' : 'X'); } printf("\n"); }
}
/* lines by the known rule, whole: how many pixels of the layer are not as they should be */
static UBYTE want[100][400];
static void drawn(const struct RastPort *rp, int c, int cnt, int dotted)
{
    int i, first = 1, D1 = (1 << D) - 1; const WORD *p = pts[0]; memcpy(want, old, sizeof(want)); cnt = 15;           /* Move */
    for (i = 1; i < c; i++, p += 2) { LONG x = p[0], y = p[1], dx = p[2] - x, dy = p[3] - y, sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, max = ax > ay ? ax : ay, min = ax > ay ? ay : ax, e = 4 * min - 2 * max, k, row = 1; BOOL steep = ay > ax;
        if (!first && (rp->DrawMode & 3) == 2 && x >= 0 && y >= 0 && x < LW && y < LH && want[y][x] != 255) { int q, v = want[y][x]; for (q = 0; q < D; q++) if (rp->Mask >> q & 1) v = v & ~(1 << q) | (rp->minterms[q] >> (6 + (v >> q & 1)) & 1) << q; want[y][x] = v; }      /* the dot that two lines share: once more, as if the pattern were set */
        for (k = 0; k <= max; k++) { if (row | !dotted && x >= 0 && y >= 0 && x < LW && y < LH && want[y][x] != 255) { int b = rp->LinePtrn >> (cnt - k & 15) & 1, q, v = want[y][x], w = 0; for (q = 0; q < D; q++) { int o = v >> q & 1; if (rp->Mask >> q & 1) o = rp->minterms[q] >> (4 + (b << 1 | o)) & 1; w |= o << q; } want[y][x] = w; }
            row = 0; if (e < 0) e += 4 * min; else { e += 4 * (min - max); if (steep) x += sx; else y += sy, row = 1; } if (steep) y += sy, row = 1; else x += sx; }
        cnt -= max; first = 0; }
    (void)D1;
}
static LONG wrong(int k) { int x, y; LONG n = 0; image(k, new_[k]); for (y = 0; y < LH; y++) for (x = 0; x < LW; x++) n += new_[k][y][x] != want[y][x]; return n; }
static LONG romwrong, romlines;
/* Flood by the rule: what hangs together with the start pixel, sideways and up and down. The picture is as wide as its memory (kind 0) */
static UBYTE was[100][400], reg[100][400]; static int FW;
static void full(int k, UBYTE m[100][400]) { int x, y; if (kind) { image(k, m); return; } for (y = 0; y < LH; y++) for (x = 0; x < FW; x++) m[y][x] = pix(&S[k].bm, x, y); }
static BOOL flooded(int x, int y, int mode, int border)
{
    int c, X, Y; BOOL more = TRUE; memset(reg, 0, sizeof(reg)); c = was[y][x]; border &= (1 << D) - 1; if (c == 255 && mode) return FALSE;
/* what is hidden and not kept: colour 0 */
#define CAN(X, Y) (mode ? was[Y][X] == c : (was[Y][X] == 255 ? 0 : was[Y][X]) != border)
    if (!CAN(x, y)) return TRUE; reg[y][x] = 1;
#define GO(X, Y, X2, Y2) if (!reg[Y][X] && reg[Y2][X2] && CAN(X, Y)) reg[Y][X] = 1, more = TRUE
    while (more) { more = FALSE; for (Y = 0; Y < LH; Y++) { for (X = 0; X < FW; X++) { if (X) GO(X, Y, X - 1, Y); if (Y) GO(X, Y, X, Y - 1); } for (X = FW - 1; X >= 0; X--) { if (X < FW - 1) GO(X, Y, X + 1, Y); } }
        for (Y = LH - 1; Y >= 0; Y--) { for (X = 0; X < FW; X++) { if (X) GO(X, Y, X - 1, Y); if (Y < LH - 1) GO(X, Y, X, Y + 1); } for (X = FW - 1; X >= 0; X--) { if (X < FW - 1) GO(X, Y, X + 1, Y); } } }
    return TRUE;
}
/* without a pattern: how many pixels are not what the region should have become */
static LONG unlike(int k, const struct RastPort *rp) { int x, y, q; LONG n = 0; full(k, new_[k]); for (y = 0; y < LH; y++) for (x = 0; x < FW; x++) { int v = was[y][x], w = 0; if (v == 255) continue; if (reg[y][x]) { for (q = 0; q < D; q++) { int o = v >> q & 1; if (rp->Mask >> q & 1) o = rp->minterms[q] >> (6 | o) & 1; w |= o << q; } v = w; } n += new_[k][y][x] != v; } return n; }
/* who wrote outside the picture (kind 0) */
static UBYTE before[SIZE];
static LONG stray(int k, BOOL say) { LONG i, n = 0, size = S[k].bm.pad == 0x805c ? (LONG)S[k].bm.BytesPerRow * H : (LONG)S[k].bm.BytesPerRow * H * D; for (i = 0; i < SIZE; i++) if ((i < GUARD || i >= GUARD + size) && S[k].mem[i] != before[i] && ++n < 5 && say) printf("  %s wrote at byte %ld of %ld: %x to %x\n", k ? "OURS" : "rom", i - GUARD, size, before[i], S[k].mem[i]); return n; }
/* does 3.1 paint outside the box of the points, where ours leaves all as it was? */
static BOOL beside(int c, const int *n)
{
    int i, x, y, x0 = 32767, y0 = 32767, x1 = -32768, y1 = -32768; LONG o = 0; for (i = 0; i < c; i++) { int a = n[2 * i] > n[2 * i + 1] ? n[2 * i] : n[2 * i + 1], X = pts[0][2 * i], Y = pts[0][2 * i + 1]; (void)a; if (X < x0) x0 = X; if (X > x1) x1 = X; if (Y < y0) y0 = Y; if (Y > y1) y1 = Y; }
    if (only != 4) x0 -= 23, x1 += 23, y0 -= 17, y1 += 17; for (i = 0; i < 2; i++) image(i, new_[i]);
    for (y = 0; y < LH; y++) for (x = 0; x < LW; x++) if (new_[0][y][x] != new_[1][y][x]) { if (x >= x0 && x <= x1 && y >= y0 && y <= y1 || new_[1][y][x] != old[y][x]) return FALSE; o++; }
    return o > 0;
}
static void test(int t)
{
    static const int kinds[] = { 0, 0, LAYERSIMPLE, LAYERSMART, LAYERSUPER }; int i, j, k, n[24], c; LONG r[2]; seed = t * 7919 + 3; for (j = 0; j < 5; j++) rnd(); kind = kinds[t % 5]; if (!world()) { gone(); return; }
    for (k = 0; k < 2; k++) { SIDE(0); InitArea(&ai[k], vec[k], 40); InitTmpRas(&tr[k], ras[k], k && strips ? strips : RAS); S[k].rp.AreaInfo = &ai[k]; S[k].rp.TmpRas = &tr[k]; }
    for (j = 0; j < 12; j++) { static const UBYTE modes[] = { 1, 0, 1, 2, 3, 4, 5, 6, 7 }; int op = only >= 0 ? only : rn(9), pat = rn(3) ? 0xffff : rnd() * 2 + rn(2), f = rnd(), g = rnd(), o = rnd(), m = modes[rn(9)], mk = rn(3) ? 255 : rnd(), dot = !rn(6), cnt = rn(3) ? 15 : rn(16), ap = rn(3) ? 0 : 1 + rn(3), ol = op > 3 && op < 7 && !rn(3), big = op > 6 ? 0 : kind == LAYERSIMPLE || kind == LAYERSMART ? rn(3) * 20 : 0;
        if (op == 1) { if (kind != LAYERSIMPLE && kind != LAYERSMART) op = 0; else big = rn(2) ? 200 : 9000; } c = op < 3 ? 2 + rn(6) : op == 3 ? 2 : 1 + rn(9);
        for (i = 0; i < c; i++) { int x = rn(LW + 2 * big) - big, y = rn(LH + 2 * big) - big, rr = 1 + rn(3) * 9; if (rn(6) == 0 && i) x = pts[0][2 * i - 2]; if (rn(6) == 0 && i) y = pts[0][2 * i - 1]; n[2 * i] = rn(40); n[2 * i + 1] = rn(20);
            if (op == 3 || op == 5 || op == 6) { n[2 * i] = rn(rr * 3); n[2 * i + 1] = rn(rr * 2); if (!big) { int a = op == 3 ? n[2 * i] : 23, b = op == 3 ? n[2 * i + 1] : 17; if (a > (LW - 1) / 2) a = n[2 * i] = (LW - 1) / 2; if (b > (LH - 1) / 2) b = n[2 * i + 1] = (LH - 1) / 2; x = a + rn(LW - 2 * a); y = b + rn(LH - 2 * b); } }
            pts[0][2 * i] = pts[1][2 * i] = x; pts[0][2 * i + 1] = pts[1][2 * i + 1] = y; }
        if ((op == 5 || op == 6) && !big && (LW < 47 || LH < 35)) op = 4;
        if (tell == 20) ol = dot = 1, ap = 0; else if (tell > 1) { m = 0; ol = dot = 0; ap = tell > 8 ? 2 : tell - 1; }
        if (kind && op < 3 && m & COMPLEMENT) c = 2; if (kind && ol) m &= ~COMPLEMENT, dot = 0;       /* 3.1 draws clipped lines wrongly with ONE_DOT */ if (op > 6) lines(); for (k = 0; k < 2; k++) { struct RastPort *rp = &S[k].rp; SIDE(0); SetABPenDrMd(rp, f, g, m); rp->Mask = mk; rp->AOlPen = o; if (ol) rp->Flags |= AREAOUTLINE; else rp->Flags &= ~AREAOUTLINE; rp->Flags &= ~(ONE_DOT | FRST_DOT); if (dot) rp->Flags |= ONE_DOT; rp->Flags |= FRST_DOT; rp->LinePtrn = pat; rp->linpatcnt = cnt; rp->AreaPtrn = ap ? S[0].pat : NULL; rp->AreaPtSz = ap; if (tell == 9) rp->AreaPtrn = NULL, rp->AreaPtSz = 2; if (tell == 10) rp->AreaPtSz = -2, rp->AreaPtrn = S[0].pat; if (op == 7 && rn(2)) rp->AOlPen = o; }
        if (S[0].rp.AOlPen != S[1].rp.AOlPen) S[1].rp.AOlPen = S[0].rp.AOlPen; seed = t * 7919 + 3 + j * 131071;
        image(0, old); FW = kind ? LW : LW + 15 & ~15; if (op > 6) { full(0, was); for (k = 0; k < 2; k++) S[k].rp.AreaPtrn = NULL; if (flooded(pts[0][0], pts[0][1], op - 7, S[0].rp.AOlPen)) ; } memset(fl, 0, sizeof(fl)); if (!kind) CopyMem(S[0].mem, before, SIZE); r[0] = call(0, op, n, c); r[1] = call(1, op, n, c); looks++; quiet = TRUE; S[0].rp.Flags &= ~FRST_DOT; S[1].rp.Flags &= ~FRST_DOT; if (op > 3 && op < 7 && fl[0][40] < 2) r[0] = r[1];
        if (op < 3) { LONG a, b; drawn(&S[0].rp, c, cnt, dot); a = wrong(0); b = wrong(1); romlines++; if (b) { printf("OURS WRONG: %ld pixels, rom %ld\n", b, a); } else if (a) { romwrong++; if (kind || (m == 2 || m == 6) && pat != 0xffff) { if (romwrong < 4) printf("rom wrong: %ld pixels, pat %x mode %d %d,%d %d,%d\n", a, pat, m, pts[0][0], pts[0][1], pts[0][2], pts[0][3]); break; } } }
        if (op > 6) { LONG a = unlike(0, &S[0].rp), b = unlike(1, &S[1].rp); romlines++; if (b) printf("OURS WRONG: %ld pixels, rom %ld, kind %d mode %d mask %x at %d,%d pen %x o %x was %x\n", b, a, kind, m, mk & 255, pts[0][0], pts[0][1], f & 255, S[0].rp.AOlPen & 255, was[pts[0][1]][pts[0][0]]); else if (a) { if (romwrong++ < 5) printf("rom wrong: %ld pixels, kind %d mode %d at %d,%d\n", a, kind, m, pts[0][0], pts[0][1]); break; } }
        if (!kind && stray(1, TRUE)) printf("OURS WRITES OUTSIDE\n"); else if (!kind && stray(0, romwrong < 4)) { romwrong++; break; }
        if (kind && op > 3 && op < 7 && beside(c, n)) { romwrong++; break; }
        if (tell && op > 3 && op < 7) { BOOL d; quiet = TRUE; d = compare(); printf("%d/%d %s ap %d mode %d fg %x bg %x o %x mask %x depth %d inter %d flags %x terms %x %x kind %d last op %d\n", t, j, d ? "BAD" : "ok ", ap, m, f & 255, g & 255, o & 255, mk & 255, D, S[0].bm.pad != 0, S[0].rp.Flags, S[0].rp.minterms[0], S[0].rp.minterms[1], kind, c); if (d) break; continue; }
        if (compare() | (r[0] != r[1]) || op > 3 && op < 7 && memcmp(fl[0], fl[1], 41)) { bad++; shown++; quiet = FALSE; printf("DIFFERS %d/%d %s kind %d mode %d pens %x %x o %x mask %x pat %x cnt %d dot %d areapt %d outline %d size %dx%dx%d results %ld %ld count %d %d%s:", t, j, names[op], kind, m, f & 255, g & 255, o & 255, mk & 255, pat, cnt, dot, ap, ol, LW, LH, D, r[0], r[1], fl[0][40], fl[1][40], op > 3 && op < 7 && memcmp(fl[0], fl[1], 41) ? " FLAGS" : ""); if (op > 3 && op < 7) for (i = 0; i < fl[0][40]; i++) if (fl[0][i] != fl[1][i]) printf(" [%d:%x/%x]", i, fl[0][i], fl[1][i]); for (i = 0; i < c; i++) { printf(" %d,%d", pts[0][2 * i], pts[0][2 * i + 1]); if (op > 2) printf("(%d,%d)", n[2 * i], n[2 * i + 1]); } printf("\n"); compare(); if (shown < 6) picture(); break; }
    }
    gone();
}
static ULONG now(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }
static void speed(int which)
{
    int k, i, n; for (n = which & 1; n <= (which & 1); n++) { seed = 5; kind = n ? LAYERSMART : 0; do { seed++; for (i = 0; i < 5; i++) rnd(); } while (!world() || W < 200 || H < 50 || D < 3 || LW < 100 || LH < 45 ? gone(), 1 : 0);
        for (k = 0; k < 2; k++) { ULONG t; struct RastPort *rp = &S[k].rp; SIDE(0); InitArea(&ai[k], vec[k], 40); InitTmpRas(&tr[k], ras[k], RAS); rp->AreaInfo = &ai[k]; rp->TmpRas = &tr[k]; SIDE(k); printf("%s %s %dx%dx%d:", n ? "layer" : "plain", k ? "ours" : "rom ", LW, LH, D);
#define T(name, count, what) t = now(); for (i = 0; i < count; i++) { what; } WaitBlit(); printf(" %s %ld", name, now() - t)
            if (which & 2) { rp->Mask = 0; T("own", 4000, OwnBlitter(); DisownBlitter()); T("fill", 4000, RectFill(rp, 5, 5, 12, 9)); T("waitblit", 4000, WaitBlit()); T("no plane", 4000, Move(rp, 5, 5); Draw(rp, 12, 9)); T("no plane flat", 4000, Move(rp, 5, 5); Draw(rp, 12, 5)); rp->Mask = 1; T("one", 4000, Move(rp, 5, 5); Draw(rp, 12, 9)); T("one, only moves", 4000, Move(rp, 5, 5)); rp->Mask = 3; T("two", 4000, Move(rp, 5, 5); Draw(rp, 12, 9)); rp->Mask = 15; T("four", 4000, Move(rp, 5, 5); Draw(rp, 12, 9)); T("one pixel", 4000, Move(rp, 5, 5); Draw(rp, 5, 5)); printf("\n"); continue; }
            T("short", 4000, Move(rp, 5, 5); Draw(rp, 12, 9)); T("long", 2000, Move(rp, 2, 2); Draw(rp, 95, 40)); T("flat", 4000, Move(rp, 2, 2); Draw(rp, 95, 2)); T("upright", 3000, Move(rp, 2, 2); Draw(rp, 2, 40)); T("ellipse", 100, DrawEllipse(rp, 45, 20, 40, 18)); T("small ellipse", 300, DrawEllipse(rp, 45, 20, 5, 4));
            T("triangle", 500, AreaMove(rp, 2, 2); AreaDraw(rp, 90, 10); AreaDraw(rp, 30, 40); AreaEnd(rp)); T("disc", 50, AreaEllipse(rp, 45, 20, 40, 18); AreaEnd(rp)); SetRast(rp, 0); SetAPen(rp, 1); DrawEllipse(rp, 45, 20, 40, 18); T("flood", 20, SetAPen(rp, 2 + (i & 1)); Flood(rp, 1, 45, 20)); printf("\n"); }
        gone(); }
}
void __chkabort(void) { }
int main(int c, char **v)
{
    int i; setvbuf(stdout, NULL, _IOLBF, 0); rom = GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); LayersBase = OpenLibrary("layers.library", 39); dirty = c > 1 && !strcmp(v[1], "rnd"); ours = copy();
    for (i = 0; i < 2; i++) { S[i].mem = AllocMem(SIZE, MEMF_CHIP); S[i].smem = AllocMem(SIZE, MEMF_CHIP); S[i].supmem = AllocMem(SIZE, MEMF_CHIP); S[i].mask = AllocMem(SIZE, MEMF_CHIP); S[i].pat = AllocMem(256, MEMF_CHIP); ras[i] = AllocMem(RAS, MEMF_CHIP); if (!S[i].pat || !S[i].mask || !ras[i]) { printf("no memory\nended\n"); return 20; } }
    if (c > 3 && !strcmp(v[1], "rnd")) { ULONG m = 0, t0 = now(); if (c > 4) only = atoi(v[4]); if (c > 5) tell = atoi(v[5]); if (tell >= 100) strips = tell, tell = 0; for (i = atoi(v[2]); i < atoi(v[3]) && shown < 12 && now() - t0 < 2000; i++) { test(i); if (i == atoi(v[2]) + 5) m = AvailMem(0); } if (m && AvailMem(0) + 200 < m) printf("%ld bytes less\n", m - AvailMem(0)); printf("%ld differences, %ld looks, %ld lines, rom wrong in %ld\n", bad, looks, romlines, romwrong); }
    if (c > 1 && !strcmp(v[1], "speed")) speed(c > 2 ? v[2][0] == 'l' ? 1 : v[2][0] == 'd' ? 2 : 0 : 0);
    SIDE(0); WaitBlit(); for (i = 0; i < 2; i++) { FreeMem(S[i].mem, SIZE); FreeMem(S[i].smem, SIZE); FreeMem(S[i].supmem, SIZE); FreeMem(S[i].mask, SIZE); FreeMem(S[i].pat, 256); FreeMem(ras[i], RAS); }
    printf("ended\n"); return 0;
}
