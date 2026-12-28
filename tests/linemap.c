/* SPDX-License-Identifier: MPL-2.0 */
/* linemap: which pixels 3.1's lines, ellipses and areas have, against simple models. To find out; linecmp compares */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/rastport.h>
#include <graphics/gfxmacros.h>
#include <graphics/layers.h>
#include <graphics/clip.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/layers.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define W 320
#define H 128
struct GfxBase *GfxBase; struct Library *LayersBase; static struct BitMap bm; static struct RastPort rp; static UBYTE *mem, want[H][W / 8], *ras; static WORD vec[500];
static ULONG seed = 7; static LONG rn(LONG n) { seed = seed * 1103515245 + 12345; return (LONG)((seed >> 16 & 0x7fff) * (ULONG)n >> 15); }
static int get(int x, int y) { return x >= 0 && y >= 0 && x < W && y < H && mem[y * (W / 8) + (x >> 3)] & 128 >> (x & 7); }
static void set(int x, int y) { if (x >= 0 && y >= 0 && x < W && y < H) want[y][x >> 3] |= 128 >> (x & 7); }
static void clear(void) { WaitBlit(); memset(mem, 0, W / 8 * H); memset(want, 0, sizeof(want)); }
static int differ(void) { int x, y, n = 0; WaitBlit(); if (!memcmp(mem, want, sizeof(want))) return 0; for (y = 0; y < H; y++) if (memcmp(mem + y * (W / 8), want[y], W / 8)) for (x = 0; x < W; x++) if (!get(x, y) != !(want[y][x >> 3] & 128 >> (x & 7))) n++; return n; }
static void fresh(void) { InitRastPort(&rp); rp.BitMap = &bm; SetAPen(&rp, 1); SetDrMd(&rp, JAM1); }
/* the blitter's way: the error is 4*min-2*max; how = 1: from the other end; 2: a tie goes straight on */
static void model(int x, int y, int X, int Y, int how)
{
    int dx, dy, sx, sy, mx, mn, e, n, steep; if (how & 1) { n = x; x = X; X = n; n = y; y = Y; Y = n; } dx = abs(X - x); dy = abs(Y - y); sx = X < x ? -1 : 1; sy = Y < y ? -1 : 1; steep = dy > dx; mx = steep ? dy : dx; mn = steep ? dx : dy; e = 4 * mn - 2 * mx;
    for (n = mx + 1; n; n--) { set(x, y); if (e < 0 || (how & 2 && e == 0)) e += 4 * mn; else { e += 4 * (mn - mx); if (steep) x += sx; else y += sy; } if (steep) y += sy; else x += sx; }
}
static void show(const char *n, int y0, int y1, int x1) { int x, y; WaitBlit(); printf("%s\n", n); for (y = y0; y <= y1; y++) { printf("   "); for (x = 0; x <= x1; x++) putchar(get(x, y) ? '#' : '.'); putchar('\n'); } }
static void state(const char *n) { printf("%s: at %d,%d linpatcnt %d flags %x\n", n, rp.cp_x, rp.cp_y, rp.linpatcnt, rp.Flags); }
static void lines(void)
{
    int how, dx, dy, i, bad[4] = { 0 }, n = 0, oct[4][8]; memset(oct, 0, sizeof(oct)); fresh();
    for (dx = -8; dx <= 8; dx++) for (dy = -8; dy <= 8; dy++) { n++; for (how = 0; how < 4; how++) { clear(); model(40, 40, 40 + dx, 40 + dy, how); Move(&rp, 40, 40); Draw(&rp, 40 + dx, 40 + dy); if (differ()) { bad[how]++; oct[how][(dx < 0) | (dy < 0) << 1 | (abs(dy) > abs(dx)) << 2]++; } } }
    for (how = 0; how < 4; how++) { printf("model %d: %d of %d differ; by octant", how, bad[how], n); for (i = 0; i < 8; i++) printf(" %d", oct[how][i]); printf("\n"); }
    clear(); fresh(); rp.LinePtrn = 0xf0c1; state("start"); Move(&rp, 2, 0); state("move"); Draw(&rp, 30, 0); state("drawn 28"); Draw(&rp, 30, 9); state("drawn 9"); Draw(&rp, 4, 9); state("back 26"); Draw(&rp, 4, 9); state("0"); show("pattern f0c1", 0, 9, 40);
    clear(); fresh(); SetDrPt(&rp, 0xf0c1); SetDrMd(&rp, COMPLEMENT); Move(&rp, 2, 0); Draw(&rp, 30, 0); state("complement"); Draw(&rp, 30, 9); Draw(&rp, 4, 3); state("then"); show("complement f0c1", 0, 9, 40);
    clear(); fresh(); SetDrMd(&rp, COMPLEMENT); Move(&rp, 2, 0); Draw(&rp, 20, 0); Draw(&rp, 20, 5); Draw(&rp, 2, 0); state("closed"); show("complement solid", 0, 5, 30);
    clear(); fresh(); SetDrPt(&rp, 0xf0c1); rp.Flags |= ONE_DOT; Move(&rp, 2, 0); Draw(&rp, 30, 7); state("one dot"); show("one dot f0c1", 0, 7, 40);
    clear(); fresh(); rp.Flags |= ONE_DOT; Move(&rp, 2, 0); Draw(&rp, 30, 7); show("one dot solid", 0, 7, 40); clear(); Move(&rp, 2, 0); Draw(&rp, 9, 7); Move(&rp, 20, 0); Draw(&rp, 24, 7); Move(&rp, 30, 3); Draw(&rp, 39, 3); state("one dot steep"); show("one dot steep, flat", 0, 7, 40);
    clear(); fresh(); rp.LinePtrn = 0; Move(&rp, 2, 0); Draw(&rp, 30, 0); show("pattern 0", 0, 0, 40); state("p0");
    memset(mem, 255, W / 8 * H); fresh(); SetAPen(&rp, 0); rp.LinePtrn = 0xf0c1; Move(&rp, 2, 0); Draw(&rp, 30, 0); show("pen 0 jam1", 0, 0, 40); memset(mem, 255, W / 8 * H); fresh(); SetABPenDrMd(&rp, 1, 0, JAM2); rp.LinePtrn = 0xf0c1; Move(&rp, 2, 0); Draw(&rp, 30, 0); show("jam2", 0, 0, 40);
    clear(); fresh(); rp.LinePtrn = 0xf0c1; SetDrMd(&rp, JAM1 | INVERSVID); Move(&rp, 2, 0); Draw(&rp, 30, 0); show("jam1 inverse", 0, 0, 40); clear(); fresh(); rp.LinePtrn = 0xf0c1; Move(&rp, 2, 0); rp.linpatcnt = 5; Draw(&rp, 30, 0); state("cnt was 5"); show("linpatcnt 5", 0, 0, 40);
    clear(); fresh(); Move(&rp, 2, 0); rp.Flags &= ~FRST_DOT; Draw(&rp, 10, 0); state("no first dot"); show("no first dot", 0, 0, 20); { WORD p[] = { 10, 0, 10, 6, 3, 6, 3, 2 }; clear(); fresh(); SetDrMd(&rp, COMPLEMENT); Move(&rp, 2, 0); PolyDraw(&rp, 4, p); state("poly"); show("polydraw complement", 0, 7, 20); }
}
/* clipping: does a line in a layer hit the same pixels as without; how does the pattern go on */
static void clipped(void)
{
    struct Layer_Info *li = NewLayerInfo(); struct Layer *l = CreateUpfrontLayer(li, &bm, 40, 30, 139, 69, LAYERSIMPLE, NULL); int i, how, bad[2][4], cnt = 0, k; struct RastPort *r = l->rp; memset(bad, 0, sizeof(bad)); SetABPenDrMd(r, 1, 0, JAM1);
    for (i = 0; i < 120; i++) { int x = rn(200) - 50, y = rn(90) - 25, X = rn(200) - 50, Y = rn(90) - 25; int x0, y0; for (how = 0; how < 4; how++) { clear(); model(x + 40, y + 30, X + 40, Y + 30, how); for (y0 = 0; y0 < H; y0++) for (x0 = 0; x0 < W; x0++) if (want[y0][x0 >> 3] && (x0 < 40 || x0 > 139 || y0 < 30 || y0 > 69)) want[y0][x0 >> 3] &= ~(128 >> (x0 & 7)); Move(r, x, y); Draw(r, X, Y); k = differ(); if (k) { bad[0][how]++; if (how < 1 && cnt++ < 6) printf("  %d,%d to %d,%d: %d pixels, linpatcnt %d\n", x, y, X, Y, k, r->linpatcnt); } } }
    printf("clipped: differ from model %d %d %d %d of 120\n", bad[0][0], bad[0][1], bad[0][2], bad[0][3]);
    for (i = 0; i < 8; i++) { static const WORD at[][4] = { { -5, 2, 20, 2 }, { 20, 2, -5, 2 }, { -20, 2, 20, 2 }, { 3, -7, 3, 12 }, { -9, -9, 12, 12 }, { -20, -4, 25, 9 }, { 2, 2, 130, 2 }, { -40, -40, -30, 5 } }; const WORD *a = at[i]; int x; clear(); r->LinePtrn = 0xf0c1; Move(r, a[0], a[1]); Draw(r, a[2], a[3]); WaitBlit(); printf("pattern %d,%d to %d,%d:", a[0], a[1], a[2], a[3]); for (x = 0; x < 100 * 40; x++) if (get(40 + x % 100, 30 + x / 100) && x % 100 < 26) printf(" %d,%d", x % 100, x / 100); printf(" cnt %d flags %x at %d,%d\n", r->linpatcnt, r->Flags, r->cp_x, r->cp_y); }
    DeleteLayer(0, l); DisposeLayerInfo(li);
}
static void ellipses(void)
{
    int a, b; static struct AreaInfo ai; static struct TmpRas tr; fresh(); InitArea(&ai, vec, 90); rp.AreaInfo = &ai; rp.TmpRas = InitTmpRas(&tr, ras, W / 8 * H);
    for (a = 1; a < 6; a++) { clear(); for (b = 1; b < 6; b++) DrawEllipse(&rp, b * 13 - 5, 6, a, b); printf("a %d\n", a); show("ellipses, b 1 to 5", 0, 12, 70); }
    clear(); DrawEllipse(&rp, 20, 10, 18, 9); DrawEllipse(&rp, 60, 10, 9, 9); DrawEllipse(&rp, 80, 10, 5, 10); state("ellipse"); show("larger", 0, 20, 90);
    clear(); AreaEllipse(&rp, 20, 10, 18, 9); AreaEllipse(&rp, 60, 10, 9, 9); AreaEllipse(&rp, 80, 10, 5, 10); printf("count %d of %d:", ai.Count, ai.MaxCount); for (a = 0; a < ai.Count * 2; a++) printf(" %d", vec[a]); printf(" flags"); for (a = 0; a < ai.Count; a++) printf(" %x", (UBYTE)ai.FlagTbl[a]); printf("\n"); printf("end %ld\n", AreaEnd(&rp)); state("area"); show("filled", 0, 20, 90);
    clear(); SetDrPt(&rp, 0xf0c1); DrawEllipse(&rp, 20, 10, 18, 9); state("pattern"); show("with a pattern", 0, 20, 50); clear(); DrawEllipse(&rp, 20, 10, 0, 5); DrawEllipse(&rp, 30, 10, 5, 0); DrawEllipse(&rp, 50, 10, 0, 0); show("radius 0", 0, 20, 60);
}
static void areas(void)
{
    static struct AreaInfo ai; static struct TmpRas tr; int i, k; fresh(); InitArea(&ai, vec, 20); rp.AreaInfo = &ai; rp.TmpRas = InitTmpRas(&tr, ras, W / 8 * H);
#define VEC(n) printf("%s: count %d first %d,%d at %d,%d ptr %d flg %d:", n, ai.Count, ai.FirstX, ai.FirstY, rp.cp_x, rp.cp_y, (int)(ai.VctrPtr - ai.VctrTbl), (int)(ai.FlagPtr - ai.FlagTbl)); for (i = 0; i < ai.Count; i++) printf(" %d,%d/%x", vec[i * 2], vec[i * 2 + 1], (UBYTE)ai.FlagTbl[i]); printf("\n")
    clear(); VEC("empty"); printf("draw first %ld\n", AreaDraw(&rp, 1, 2)); VEC("draw first"); ai.Count = 0; ai.VctrPtr = ai.VctrTbl; ai.FlagPtr = ai.FlagTbl;
    printf("%ld", AreaMove(&rp, 3, 1)); VEC(" move"); AreaDraw(&rp, 40, 6); AreaDraw(&rp, 22, 18); VEC("two"); AreaMove(&rp, 50, 2); VEC("move again"); AreaMove(&rp, 52, 2); VEC("and again"); AreaDraw(&rp, 80, 2); AreaDraw(&rp, 80, 15); AreaDraw(&rp, 52, 2); VEC("closed"); printf("end %ld\n", AreaEnd(&rp)); VEC("ended"); state("area"); show("two triangles", 0, 20, 90);
    for (k = 0; k < 3; k++) { clear(); SetDrMd(&rp, k == 1 ? COMPLEMENT : JAM1); rp.Flags &= ~AREAOUTLINE; if (k == 2) { BNDRYOFF(&rp); } AreaMove(&rp, 3, 1); AreaDraw(&rp, 30, 1); AreaDraw(&rp, 30, 12); AreaDraw(&rp, 3, 12); AreaMove(&rp, 10, 4); AreaDraw(&rp, 20, 4); AreaDraw(&rp, 20, 9); AreaDraw(&rp, 10, 9); AreaMove(&rp, 40, 1); AreaDraw(&rp, 60, 12); AreaDraw(&rp, 60, 1); AreaDraw(&rp, 40, 12); AreaMove(&rp, 70, 1); AreaDraw(&rp, 71, 14); AreaMove(&rp, 75, 5); AreaDraw(&rp, 75, 5); printf("end %ld\n", AreaEnd(&rp)); show(k == 1 ? "complement" : k ? "no outline flag" : "hole, bow, line, dot", 0, 15, 90); }
}
static void full(void)
{
    static struct AreaInfo ai; static struct TmpRas tr; int i; fresh(); InitArea(&ai, vec, 20); rp.AreaInfo = &ai; rp.TmpRas = InitTmpRas(&tr, ras, W / 8 * H); clear();
    AreaMove(&rp, 1, 1); AreaDraw(&rp, 9, 1); AreaDraw(&rp, 9, 5); AreaEllipse(&rp, 30, 9, 5, 3); VEC("ellipse after lines"); AreaDraw(&rp, 50, 9); VEC("draw after ellipse"); AreaMove(&rp, 60, 2); VEC("move"); AreaDraw(&rp, 60, 2); VEC("same point"); AreaMove(&rp, 61, 3); VEC("move"); AreaEnd(&rp); VEC("end"); show("mixed", 0, 14, 70); clear(); AreaEllipse(&rp, 2, 2, 5, 5); VEC("ellipse, negative"); AreaMove(&rp, 30, 2); AreaMove(&rp, 30, 2); AreaDraw(&rp, 40, 2); AreaDraw(&rp, 40, 2); VEC("x"); AreaEllipse(&rp, 50, 5, 0, 3); VEC("radius 0"); { LONG q = AreaEllipse(&rp, 50, 5, -3, 3); printf("%ld ", q); } VEC("radius -3"); AreaEnd(&rp); show("mixed 2", 0, 9, 70);
    for (i = 0; i < 20; i++) { LONG r = i ? AreaDraw(&rp, i * 3 + 2, i & 1 ? 9 : 1) : AreaMove(&rp, 2, 1); if (r) { printf("full at %d\n", i); break; } } VEC("full"); printf("move %ld", AreaMove(&rp, 1, 1)); printf(" ellipse %ld\n", AreaEllipse(&rp, 9, 9, 3, 3)); VEC("still"); clear(); printf("end %ld\n", AreaEnd(&rp)); show("comb", 0, 12, 70);
    printf("end of nothing %ld\n", AreaEnd(&rp)); AreaMove(&rp, 5, 5); printf("end of a move %ld\n", AreaEnd(&rp)); show("move only", 4, 6, 20); { UWORD n = 0; WaitBlit(); for (i = 0; i < W / 8 * H; i++) n += ras[i] != 0; printf("tmpras: %d bytes not 0\n", n); }
}
static void floods(void)
{
    int k; static struct TmpRas tr; fresh(); rp.TmpRas = InitTmpRas(&tr, ras, W / 8 * H); for (k = 0; k < 4; k++) { clear(); Move(&rp, 2, 1); Draw(&rp, 30, 1); Draw(&rp, 30, 10); Draw(&rp, 2, 10); Draw(&rp, 2, 1); Move(&rp, 10, 1); Draw(&rp, 14, 5); Draw(&rp, 14, 8); WritePixel(&rp, 20, 5); rp.AOlPen = 1; if (k > 1) { static UWORD pt[] = { 0xaaaa, 0x5555 }; SetAfPt(&rp, pt, 1); } printf("mode %d: %ld\n", k & 1, Flood(&rp, k & 1, 5, 3)); state("flood"); show("flood", 0, 11, 40); }
    printf("on the border, mode 0: %ld, mode 1: %ld, outside %ld\n", Flood(&rp, 0, 2, 1), Flood(&rp, 1, 2, 1), Flood(&rp, 0, 400, 4)); show("after", 0, 11, 40);
}
/* the point whose error is the least of the three next ones; how: bits for ties and for the start */
static void emodel(int cx, int cy, int a, int b, int how)
{
    LONG A = a * a, B = b * b, e, f, g; int x = 0, y = b, side = how & 4; if (side) { x = a; y = 0; }
#define ERR(x, y) (B * (x) * (x) + A * (y) * (y) - A * B)
#define ABS(v) ((v) < 0 ? -(v) : (v))
    for (;;) { set(cx + x, cy + y); set(cx - x, cy + y); set(cx + x, cy - y); set(cx - x, cy - y); if (side ? x <= 0 : y <= 0) break;
        if (side) { e = ABS(ERR(x, y + 1)); f = ABS(ERR(x - 1, y + 1)); g = ABS(ERR(x - 1, y)); } else { e = ABS(ERR(x + 1, y)); f = ABS(ERR(x + 1, y - 1)); g = ABS(ERR(x, y - 1)); }
        if (ERR(side ? x - 1 : x + 1, side ? y + 1 : y - 1) < 0) { if (how & 1 ? e < f : e <= f) { if (side) y++; else x++; } else { if (side) y++, x--; else x++, y--; } }
        else { if (how & 2 ? g < f : g <= f) { if (side) x--; else y--; } else { if (side) y++, x--; else x++, y--; } } }
    if (side ? y < b : x < a) for (; side ? y <= b : x <= a; side ? y++ : x++) { set(cx + x, cy + y); set(cx - x, cy + y); set(cx + x, cy - y); set(cx - x, cy - y); }
}
static void emodels(void)
{
    int a, b, how, bad[8] = { 0 }, n = 0, said = 0; fresh(); for (a = 1; a < 60; a += 1 + (a > 12) * 5) for (b = 1; b < 60; b += 1 + (b > 12) * 6) { n++; clear(); DrawEllipse(&rp, 100, 62, a, b); WaitBlit(); for (how = 0; how < 8; how++) { int d; memset(want, 0, sizeof(want)); emodel(100, 62, a, b, how); d = differ(); if (d) { bad[how]++; if (how == 0 && said++ < 14) printf("  a %d b %d: %d pixels\n", a, b, d); } } }
    for (how = 0; how < 8; how++) printf("ellipse model %d: %d of %d differ\n", how, bad[how], n);
}
/* which calls of the library a call uses */
static const struct { char *n; WORD off; } spy[] = { { "BltBitMap", 0x1e }, { "BltTemplate", 0x24 }, { "Move", 0xf0 }, { "Draw", 0xf6 }, { "AreaMove", 0xfc }, { "AreaDraw", 0x102 }, { "AreaEnd", 0x108 }, { "WaitBlit", 0xe4 }, { "SetRast", 0xea }, { "BltClear", 0x12c }, { "RectFill", 0x132 }, { "BltPattern", 0x138 }, { "ReadPixel", 0x13e }, { "WritePixel", 0x144 }, { "PolyDraw", 0x150 }, { "SetAPen", 0x156 }, { "SetDrMd", 0x162 }, { "InitRastPort", 0xc6 }, { "ClipBlit", 0x228 }, { "BltBitMapRastPort", 0x25e }, { "OwnBlitter", 0x1c8 }, { "LockLayerRom", 0x1b0 }, { "DrawEllipse", 0xb4 }, { "InitBitMap", 0x186 }, { "ReadPixelLine8", 0x300 }, { "WaitTOF", 0x10e } }; static ULONG regs[40][8]; static WORD cnt[40]; static ULONG log_[60][9]; static UWORD nlog;
void note(ULONG i, ULONG *r);
static void spies(int on)
{
    static UWORD *code; static APTR was[40]; int i, n = sizeof(spy) / sizeof(spy[0]); if (!code) code = AllocMem(4000, MEMF_PUBLIC); (void)regs;
    if (on) { UWORD *p = code; for (i = 0; i < n; i++) { was[i] = *(APTR *)((UBYTE *)GfxBase - spy[i].off + 2); cnt[i] = 0; SetFunction((struct Library *)GfxBase, -spy[i].off, (APTR)p); *p++ = 0x48e7; *p++ = 0xfffe; *p++ = 0x486f; *p++ = 0; *p++ = 0x4878; *p++ = i; *p++ = 0x4eb9; *(APTR *)p = note; p += 2; *p++ = 0x508f; *p++ = 0x4cdf; *p++ = 0x7fff; *p++ = 0x4ef9; *(APTR *)p = was[i]; p += 2; } CacheClearU(); nlog = 0; }
    else for (i = 0; i < n; i++) SetFunction((struct Library *)GfxBase, -spy[i].off, was[i]);
}
void note(ULONG i, ULONG *r) { cnt[i]++; if (nlog < 60 && i != 7 && i != 20) { ULONG *l = log_[nlog++]; int k; l[0] = i; for (k = 0; k < 6; k++) l[1 + k] = r[k]; l[7] = r[8]; l[8] = r[9]; } }
static void told(const char *w) { int i, k; WaitBlit(); spies(0); printf("%s:", w); for (i = 0; i < 26; i++) if (cnt[i]) printf(" %s %d", spy[i].n, cnt[i]); printf("\n"); for (i = 0; i < nlog && i < 14; i++) { printf("    %-12s", spy[log_[i][0]].n); for (k = 1; k < 7; k++) printf(" %d", (WORD)log_[i][k]); printf(" a0 %s%lx a1 %s\n", log_[i][7] == (ULONG)ras ? "tmpras " : "", log_[i][7], log_[i][8] == (ULONG)&rp ? "rp" : "other"); } }
static void calls(void)
{
    static struct AreaInfo ai; static struct TmpRas tr; static struct RastPort k; int i; fresh(); InitArea(&ai, vec, 20); rp.AreaInfo = &ai; rp.TmpRas = InitTmpRas(&tr, ras, W / 8 * H); clear();
    spies(1); Move(&rp, 3, 3); Draw(&rp, 30, 9); told("line"); spies(1); Draw(&rp, 3, 9); told("flat line"); { WORD p[] = { 9, 9, 20, 3 }; spies(1); PolyDraw(&rp, 2, p); told("polydraw"); }
    spies(1); DrawEllipse(&rp, 40, 20, 9, 5); told("ellipse"); AreaMove(&rp, 21, 3); AreaDraw(&rp, 60, 9); AreaDraw(&rp, 30, 20); spies(1); AreaEnd(&rp); told("area 21,3 60,9 30,20"); SetOPen(&rp, 1); AreaMove(&rp, 21, 3); AreaDraw(&rp, 60, 9); AreaDraw(&rp, 30, 20); spies(1); AreaEnd(&rp); told("area with outline"); BNDRYOFF(&rp); AreaEllipse(&rp, 40, 20, 9, 5); spies(1); AreaEnd(&rp); told("area ellipse"); clear(); DrawEllipse(&rp, 40, 20, 9, 5); spies(1); Flood(&rp, 1, 40, 20); told("flood"); (void)k;
    { struct Layer_Info *li = NewLayerInfo(); struct Layer *l = CreateUpfrontLayer(li, &bm, 40, 30, 139, 69, LAYERSIMPLE, NULL); struct RastPort *r = l->rp; r->AreaInfo = &ai; r->TmpRas = &tr; SetAPen(r, 1); spies(1); Move(r, 3, 3); Draw(r, 30, 9); told("line in a layer"); spies(1); DrawEllipse(r, 20, 20, 9, 5); told("ellipse in a layer"); spies(1); Flood(r, 1, 20, 20); told("flood in a layer"); AreaMove(r, 21, 3); AreaDraw(r, 60, 9); AreaDraw(r, 30, 20); spies(1); AreaEnd(r); told("area in a layer"); DeleteLayer(0, l); DisposeLayerInfo(li); }
    for (i = 40; i < 400; i += 40) { LONG r; clear(); InitTmpRas(&tr, ras, i); memset(ras, 0, 1000); AreaMove(&rp, 21, 3); AreaDraw(&rp, 60, 9); AreaDraw(&rp, 30, 20); r = AreaEnd(&rp); WaitBlit(); { int j, n = 0, m = 0; for (j = 0; j < 1000; j++) if (ras[j]) m = j; for (j = 0; j < W / 8 * H; j++) if (mem[j]) n++; printf("tmpras of %d: %ld, %d bytes drawn, last byte used %d\n", i, r, n, m); } }
}
/* the first dot: which pixels a line has with and without FRST_DOT, and what becomes of the flag */
static void ends(const char *w, struct RastPort *r, int ox, int oy)
{
    static const WORD to[][2] = { { 9, 0 }, { 9, 4 }, { 4, 9 }, { 0, 9 }, { -4, 9 }, { -9, 4 }, { -9, 0 }, { -9, -4 }, { -4, -9 }, { 0, -9 }, { 4, -9 }, { 9, -4 }, { 9, 9 }, { 1, 0 }, { 0, 0 } }; int i, f, m;
    for (m = 0; m < 3; m++) for (f = 0; f < 3; f++) { printf("%s %s flags %d: ", w, m == 2 ? "one dot, complement" : m ? "complement" : "jam1", f); for (i = 0; i < 15; i++) { int n = 0, x, y, X = 40 + to[i][0], Y = 20 + to[i][1]; SetRast(&rp, 0); SetAPen(r, 1); SetDrMd(r, m ? COMPLEMENT : JAM1); Move(r, 40, 20); r->Flags &= ~3; if (f == 1) r->Flags |= 1; if (m == 2) r->Flags |= 2; r->LinePtrn = 0xffff; r->linpatcnt = 15; if (f == 2) { Move(r, 40, 20); r->Flags |= 1; Move(r, 40, 20); }
        Draw(r, X, Y); WaitBlit(); for (y = 0; y < 60; y++) for (x = 0; x < 100; x++) n += ReadPixel(&rp, x + ox - 0, y + oy) == 1; printf(" %c%c%d/%d", ReadPixel(&rp, 40 + ox, 20 + oy) ? 'F' : '-', ReadPixel(&rp, X + ox, Y + oy) ? 'L' : '-', n, r->Flags & 3); } printf("\n"); }
    r->Flags &= ~3;
}
static void firsts(void)
{
    struct Layer_Info *li; struct Layer *l, *q; fresh(); ends("plain", &rp, 0, 0); li = NewLayerInfo(); l = CreateUpfrontLayer(li, &bm, 16, 8, 200, 100, LAYERSIMPLE, NULL); ends("layer", l->rp, 16, 8); q = CreateUpfrontLayer(li, &bm, 58, 20, 90, 60, LAYERSIMPLE, NULL); ends("half hidden layer", l->rp, 16, 8); DeleteLayer(0, q); MoveLayer(0, l, 0, 0);
    { struct RastPort *r = l->rp; int i; static const WORD p[][4] = { { 10, 10, 20, 20 }, { 10, 10, 300, 20 }, { -10, 10, 20, 20 }, { -10, 10, 300, 10 }, { -10, -10, -20, -30 }, { 300, 10, 310, 20 }, { 10, -5, 30, -5 } }; for (i = 0; i < 7; i++) { SetDrMd(r, JAM1); Move(r, p[i][0], p[i][1]); r->Flags |= 1; Draw(r, p[i][2], p[i][3]); printf("%d,%d to %d,%d: flags %d", p[i][0], p[i][1], p[i][2], p[i][3], r->Flags & 3); Move(r, 5, 5); printf(" after Move %d\n", r->Flags & 3); } }
    WaitBlit(); DeleteLayer(0, l); DisposeLayerInfo(li);
}
/* BltPattern with a mask of ones: the columns that are drawn, for each number of bytes in a row of the mask */
static void widths(void)
{
    static const WORD xs[] = { 16, 21, 31 }, Xs[] = { 22, 31, 32, 47, 48, 60, 63, 64, 70 }, bs[] = { 2, 4, 6, 8, 10, 44 }; int i, j, k, m, x; struct Layer_Info *li; struct Layer *l = 0; struct RastPort *r = &rp; fresh(); memset(ras, 255, 2000); li = NewLayerInfo();
    for (m = 0; m < 3; m++) { int ox = m == 2 ? 24 : 0; if (m) { l = CreateUpfrontLayer(li, &bm, ox, 0, ox + 200, 90, LAYERSIMPLE, NULL); r = l->rp; SetAPen(r, 1); } printf("%s\n", m == 2 ? "layer at 24" : m ? "layer at 0" : "plain");
        for (i = 0; i < 3; i++) for (j = 0; j < 9; j++) { printf(" %d-%d:", xs[i], Xs[j]); for (k = 0; k < 6; k++) { int a = -1, b = -1, n = 0; SetRast(&rp, 0); BltPattern(r, (APTR)ras, xs[i], 2, Xs[j], 4, bs[k]); WaitBlit(); for (x = 0; x < 250; x++) if (ReadPixel(&rp, x, 3)) { if (a < 0) a = x; b = x; n++; } printf(" b%d %d-%d%s", bs[k], a - ox, b - ox, n == b - a + 1 ? "" : "!"); } printf("\n"); }
        if (l) { WaitBlit(); DeleteLayer(0, l); l = 0; } }
    DisposeLayerInfo(li);
}
/* whose outline is drawn: that of points added while the outline was on, or of all if it is on at the end? */
static void outlines(void)
{
    static struct AreaInfo ai; static struct TmpRas tr; int i, j; fresh(); InitArea(&ai, vec, 20); rp.AreaInfo = &ai; rp.TmpRas = InitTmpRas(&tr, ras, W / 8 * H);
    for (i = 0; i < 8; i++) { clear(); SetRast(&rp, 0); rp.AOlPen = 1; SetAPen(&rp, 0); SetDrMd(&rp, JAM1); 
#define ON(b) if (i & (b)) rp.Flags |= AREAOUTLINE; else rp.Flags &= ~AREAOUTLINE
        ON(1); AreaMove(&rp, 3, 1); ON(2); AreaDraw(&rp, 20, 1); ON(1); AreaDraw(&rp, 20, 6); AreaEllipse(&rp, 40, 4, 6, 3); ON(4); for (j = 0; j < ai.Count; j++) printf(" %x", (UBYTE)ai.FlagTbl[j]); AreaEnd(&rp); printf("  move/other points %d, first draw %d, end %d\n", i & 1, i >> 1 & 1, i >> 2); show("", 0, 8, 50); }
}
int main(int c, char **v)
{
    const char *w = c > 1 ? v[1] : ""; setvbuf(stdout, NULL, _IOLBF, 0); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); LayersBase = OpenLibrary("layers.library", 39); mem = AllocMem(W / 8 * H, MEMF_CHIP | MEMF_CLEAR); ras = AllocMem(W / 8 * H, MEMF_CHIP | MEMF_CLEAR); InitBitMap(&bm, 1, W, H); bm.Planes[0] = mem;
    if (!strcmp(w, "lines")) lines(); if (!strcmp(w, "clip")) clipped(); if (!strcmp(w, "ellipse")) ellipses(); if (!strcmp(w, "area")) areas(); if (!strcmp(w, "flood")) floods(); if (!strcmp(w, "emodel")) emodels(); if (!strcmp(w, "calls")) calls(); if (!strcmp(w, "full")) full(); if (!strcmp(w, "firsts")) firsts(); if (!strcmp(w, "outlines")) outlines(); if (!strcmp(w, "widths")) widths();
    WaitBlit(); FreeMem(mem, W / 8 * H); FreeMem(ras, W / 8 * H); printf("ended\n"); return 0;
}
