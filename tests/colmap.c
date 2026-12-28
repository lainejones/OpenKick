/* SPDX-License-Identifier: MPL-2.0 */
/* colmap [maps|sets|pens|best|nodes|copper|views]: measures 3.1's colour maps, pens, extended nodes, copper list parts */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxnodes.h>
#include <graphics/view.h>
#include <graphics/copper.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <stdio.h>
#include <string.h>
struct GfxBase *GfxBase; static ULONG pub, chp;
static void before(void) { Forbid(); chp = AvailMem(MEMF_CHIP); pub = AvailMem(MEMF_FAST); }
static void after(const char *what) { ULONG c = chp - AvailMem(MEMF_CHIP), f = pub - AvailMem(MEMF_FAST); Permit(); printf("%s: chip %ld fast %ld\n", what, c, f); }
static void dump(const char *n, void *p, int len) { UWORD *w = p; int i; if (!p) { printf("  %s NULL\n", n); return; } printf("  %s", n); for (i = 0; i < len / 2; i++) { if (i && !(i & 15)) printf("\n   "); printf(" %04x", w[i]); } printf("\n"); }
static void maps(void)
{
    static const int n[] = { 0, 1, 2, 4, 16, 17, 31, 32, 33, 64, 200, 256, 257, 300 }; int i, k; for (i = 0; i < 14; i++) { struct ColorMap *c; char t[40]; before(); c = GetColorMap(n[i]); sprintf(t, "GetColorMap %d", n[i]); after(t); dump("map", c, sizeof(struct ColorMap)); if (!c) continue; if (i == 1 || i == 7 || i == 11) { dump("table", c->ColorTable, n[i] > 36 ? 72 : n[i] * 2); dump("low", c->LowColorBits, n[i] > 36 ? 72 : n[i] * 2); } if (i == 11) { dump("whole table", c->ColorTable, 512); } before(); FreeColorMap(c); after(" free"); }
}
static void sets(void)
{
    struct ColorMap *c = GetColorMap(8); ULONG t[12]; int i; UWORD *h = c->ColorTable, *l = c->LowColorBits; memset(h, 0, 16); if (l) memset(l, 0, 16);
    SetRGB4CM(c, 1, 0x1f, 0x2e, 0x3d); SetRGB4CM(c, 7, 1, 2, 3); SetRGB32CM(c, 2, 0x12345678, 0x89abcdef, 0xfedcba98); SetRGB32CM(c, 3, 0xffffffff, 0x0fffffff, 0x80000000); h[4] = 0xffff; if (l) l[4] = 0xffff; dump("high", h, 16); if (l) dump("low", l, 16);
    printf("  GetRGB4:"); for (i = -1; i < 10; i++) printf(" %lx", GetRGB4(c, i)); printf("\n"); memset(t, 0x55, 48); GetRGB32(c, 1, 3, t); for (i = 0; i < 12; i++) printf(" %08lx", t[i]); printf("\n"); memset(t, 0x55, 48); GetRGB32(c, 6, 4, t); printf(" beyond the end:"); for (i = 0; i < 12; i++) printf(" %08lx", t[i]); printf("\n"); memset(t, 0x55, 48); GetRGB32(c, 0, 0, t); printf(" none: %08lx\n", t[0]); FreeColorMap(c);
}
static void pal(struct ColorMap *c, int n) { struct PaletteExtra *p = c->PalExtra; if (!p) { printf("  no PalExtra\n"); return; } printf("  first free %d, free %d, first shared %d, shared %d, sharable %d; size of lists %d\n", (WORD)p->pe_FirstFree, p->pe_NFree, (WORD)p->pe_FirstShared, p->pe_NShared, p->pe_SharableColors, (int)(p->pe_AllocList - p->pe_RefCnt)); dump("count", p->pe_RefCnt, n + 1); dump("list", p->pe_AllocList, n + 1); }
static void pens(void)
{
    static struct ViewPort vp; static struct RasInfo ri; static struct BitMap bm; int d, e, i; InitVPort(&vp); vp.RasInfo = &ri; ri.BitMap = &bm;
    for (d = 1; d <= 8; d += d < 4 ? 1 : 2) for (e = 0; e < 5; e++) { static const UWORD modes[] = { 0, DUALPF, HAM, EXTRA_HALFBRITE, HIRES | DUALPF }; struct ColorMap *c = GetColorMap(e == 0 && d == 4 ? 8 : 256); LONG r; if (e && d < 2) { FreeColorMap(c); continue; } InitBitMap(&bm, d, 320, 200); vp.Modes = modes[e]; vp.ColorMap = c; before(); r = AttachPalExtra(c, &vp); { char t[60]; sprintf(t, "depth %d modes %x colours %d result %ld", d, vp.Modes, c->Count, r); after(t); } if (c->PalExtra) printf("  sharable %d free %d first %d shared %d %d\n", c->PalExtra->pe_SharableColors, c->PalExtra->pe_NFree, (WORD)c->PalExtra->pe_FirstFree, (WORD)c->PalExtra->pe_FirstShared, c->PalExtra->pe_NShared); FreeColorMap(c); }
    { struct ColorMap *c = GetColorMap(32); LONG r; printf("without PalExtra: ObtainPen %ld, find %ld\n", ObtainPen(c, -1, 0, 0, 0, 0), FindColor(c, 0, 0, 0, -1)); InitBitMap(&bm, 3, 320, 200); vp.Modes = 0; r = AttachPalExtra(c, &vp); dump("PalExtra", c->PalExtra, 68); printf("  back %d, vp in map %d, again %ld\n", c->PalExtra->pe_ViewPort == &vp, c->cm_vp == &vp, AttachPalExtra(c, &vp)); pal(c, 8);
#define OB(n, f) r = ObtainPen(c, n, 0x11000000 * (i + 1), 0x22000000, 0x33000000, f); printf("ObtainPen %d flags %d: %ld, colour %lx\n", n, f, r, r >= 0 ? GetRGB4(c, r) : 0); pal(c, 8); i++
        i = 0; OB(-1, 0); OB(-1, 1); OB(-1, 3); OB(3, 0); OB(3, 0); OB(3, 1); OB(0, 1); OB(9, 0); OB(8, 0); OB(-2, 0); ReleasePen(c, 3); printf("release 3\n"); pal(c, 8); ReleasePen(c, 3); printf("release 3\n"); pal(c, 8); ReleasePen(c, 3); printf("release 3 once more\n"); pal(c, 8); OB(-1, 0); ReleasePen(c, 0); printf("release 0\n"); pal(c, 8); ReleasePen(c, -1); for (i = 0; i < 6; i++) { OB(-1, 0); } FreeColorMap(c); }
}
static void nodes(void)
{
    int t; for (t = 1; t < 5; t++) { struct ExtendedNode *n; char s[40]; int len; before(); n = GfxNew(t); sprintf(s, "GfxNew %d", t); after(s); if (!n) { printf("  NULL\n"); continue; } len = *((ULONG *)n - 1); (void)len; dump("node", n, 64); { static ULONG key; struct ExtendedNode *l = GfxLookUp(&key); printf("  look up before %lx", l ? 1 : 0); GfxAssociate(&key, n); l = GfxLookUp(&key); printf(" after %d, same %d, hash table %d\n", l != NULL, l == n, GfxBase->hash_table != NULL); dump("node", n, 20); dump("key", &key, 4); printf("  key at %lx, base %lx\n", (ULONG)&key, (ULONG)GfxBase); before(); GfxFree(n); after("GfxFree"); printf("  look up %lx\n", (ULONG)GfxLookUp(&key)); } }
}
static void ucl(const char *n, struct UCopList *u) { struct CopList *c; printf(" %s: next %lx first %lx now %lx\n", n, (ULONG)u->Next, (ULONG)u->FirstCopList, (ULONG)u->CopList); for (c = u->FirstCopList; c; c = c->Next) { printf("  %lx:", (ULONG)c); dump("list", c, sizeof(struct CopList)); dump("instructions", c->CopIns, c->MaxCount * 6 > 60 ? 60 : c->MaxCount * 6); } }
static void copper(void)
{
    static struct UCopList u; struct CopList *c; int i; LONG r; memset(&u, 0, sizeof(u)); before(); c = UCopperListInit(&u, 4); after("UCopperListInit 4"); printf("  result is first %d\n", c == u.FirstCopList); ucl("new", &u); before(); c = UCopperListInit(&u, 9); after("again 9"); ucl("again", &u);
    r = CWait(&u, 10, 20); printf("CWait %ld\n", r); CBump(&u); r = CMove(&u, (APTR)0xdff180, 0xabc); printf("CMove %ld\n", r); CBump(&u); CMove(&u, (APTR)0x182, 0xfff); CBump(&u); ucl("three", &u); before(); CWait(&u, 300, 255); CBump(&u); after("CBump at the end"); ucl("full", &u); for (i = 0; i < 6; i++) { CMove(&u, (APTR)(0x184 + 2 * i), i); CBump(&u); } CWait(&u, 10000, 255); ucl("more", &u); before(); FreeCopList(u.FirstCopList); after("FreeCopList");
    memset(&u, 0, sizeof(u)); before(); c = UCopperListInit(&u, 0); after("UCopperListInit 0"); printf("  %lx\n", (ULONG)c); if (c) { ucl("none", &u); FreeCopList(c); } printf("NULL: %lx\n", (ULONG)UCopperListInit(NULL, 4));
}
static void views(void)
{
    static struct View v; static struct ViewPort vp; struct DBufInfo *d; int i; memset(&v, 0x55, sizeof(v)); InitView(&v); dump("InitView", &v, sizeof(v)); memset(&vp, 0x55, sizeof(vp)); InitVPort(&vp); dump("InitVPort", &vp, sizeof(vp)); for (i = 0; i < 3; i++) { static struct BitMap bm; static struct RasInfo ri; vp.ColorMap = i ? GetColorMap(4) : NULL; vp.RasInfo = &ri; ri.BitMap = &bm; InitBitMap(&bm, 2, 320, 200); before(); d = AllocDBufInfo(&vp); after("AllocDBufInfo"); if (d) { dump("info", d, 100); printf("  vp %lx\n", (ULONG)&vp); before(); FreeDBufInfo(d); after("FreeDBufInfo"); } else printf("  NULL\n"); }
    printf("VBeamPos:"); for (i = 0; i < 10; i++) { Forbid(); printf(" %ld", VBeamPos()); Permit(); } printf("\n");
}
/* two colours: up to which x is 0x808080 + x * (kr, kg, kb) nearer than 0x808080 + (a, b, c)? */
#define C8(v) ((ULONG)(UBYTE)(v) * 0x01010101)
static int edge(struct ColorMap *c, int a, int b, int d, int kr, int kg, int kb, int first) { int x, best = -1; int far = first, near = !first; SetRGB32CM(c, far, C8(128 + a), C8(128 + b), C8(128 + d)); for (x = 0; x < 128; x++) { SetRGB32CM(c, near, C8(128 + x * kr), C8(128 + x * kg), C8(128 + x * kb)); if (FindColor(c, C8(128), C8(128), C8(128), 1) == near) best = x; else break; } return best; }
static void find(void)
{
    static const int from[][3] = { { 40, 0, 0 }, { 0, 40, 0 }, { 0, 0, 40 }, { -40, 0, 0 }, { 40, 40, 0 }, { 40, 40, 40 }, { 40, 20, 0 }, { 80, 0, 0 }, { 40, -40, 0 }, { 100, 50, 20 }, { 15, 0, 0 }, { 40, 10, 10 } }; static const int dir[][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 1, 0 }, { 0, 1, 1 }, { 1, 0, 1 }, { 1, 1, 1 }, { -1, 0, 0 }, { 1, -1, 0 } }; struct ColorMap *c = GetColorMap(2); int i, k; printf("to the direction:"); for (k = 0; k < 9; k++) printf(" %d,%d,%d", dir[k][0], dir[k][1], dir[k][2]); printf("\n");
    for (i = 0; i < 12; i++) { printf("%4d %4d %4d:", from[i][0], from[i][1], from[i][2]); for (k = 0; k < 9; k++) printf("  %d/%d", edge(c, from[i][0], from[i][1], from[i][2], dir[k][0], dir[k][1], dir[k][2], 0), edge(c, from[i][0], from[i][1], from[i][2], dir[k][0], dir[k][1], dir[k][2], 1)); printf("\n"); } FreeColorMap(c);
}
/* one shared colour, how far away may the wanted one be before a new pen is taken? */
static void best(void)
{
    static const LONG prec[] = { PRECISION_EXACT, PRECISION_IMAGE, PRECISION_ICON, PRECISION_GUI, 100, 200 }; static struct ViewPort vp; static struct RasInfo ri; static struct BitMap bm; int d, p, dirn, x, used; InitVPort(&vp); vp.RasInfo = &ri; ri.BitMap = &bm;
    for (d = 2; d <= 8; d += 3) for (used = 0; used < (1 << d) - 1; used = used * 2 + 1) for (dirn = 0; dirn < 2; dirn++) { printf("depth %d, %d taken, direction %d:", d, used, dirn); for (p = 0; p < 6; p++) { struct ColorMap *c = GetColorMap(256); struct TagItem t[2]; LONG lim = -1, own, r; int i; InitBitMap(&bm, d, 320, 200); vp.ColorMap = c; t[0].ti_Tag = OBP_Precision; t[0].ti_Data = prec[p]; t[1].ti_Tag = TAG_DONE; AttachPalExtra(c, &vp); for (i = 0; i < used; i++) ObtainPen(c, -1, 0, 0, 0, PEN_EXCLUSIVE); own = ObtainPen(c, -1, C8(100), C8(100), C8(100), 0);
        for (x = 0; x < 150; x++) { r = ObtainBestPenA(c, C8(100 + x), C8(100 + (dirn ? x : 0)), C8(100 + (dirn ? x : 0)), t); if (r == own) { lim = x; ReleasePen(c, r); } else { if (r >= 0) ReleasePen(c, r); break; } } printf(" %ld:%ld", prec[p], lim); FreeColorMap(c); } printf("\n"); }
}
/* the largest distance (4 * max + 2 * mid + min) for which no new pen is taken: depth, exclusive pens, shared pens, precision */
static LONG limit(int d, int excl, int shared, LONG prec, LONG *f)
{
    static struct ViewPort vp; static struct RasInfo ri; static struct BitMap bm; struct ColorMap *c = GetColorMap(256); struct TagItem t[2]; int i, lo = 0, hi = 1785; LONG own, r; InitVPort(&vp); vp.RasInfo = &ri; ri.BitMap = &bm; InitBitMap(&bm, d, 320, 200); vp.ColorMap = c; t[0].ti_Tag = OBP_Precision; t[0].ti_Data = prec; t[1].ti_Tag = TAG_DONE; AttachPalExtra(c, &vp); for (i = 0; i < excl; i++) ObtainPen(c, -1, 0, 0, 0, PEN_EXCLUSIVE); own = ObtainPen(c, -1, 0, 0, 0, 0); for (i = 1; i < shared; i++) ObtainPen(c, -1, ~0, ~0, ~0, 0); *f = c->PalExtra->pe_NFree; if (*f == 0) { FreeColorMap(c); return -1; }
    while (lo < hi) { int m = (lo + hi + 1) / 2, a = m / 4, b = 0, e; if (a > 255) a = 255; e = m - 4 * a; if (e > 255 * 2) { b = 255; e -= 510; } else { b = e / 2; e -= 2 * b; } if (shared > 1 && m > 800) { hi = m - 1; continue; } r = ObtainBestPenA(c, C8(a), C8(b), C8(e), t); if (r == own) { lo = m; ReleasePen(c, r); } else { if (r >= 0) ReleasePen(c, r); hi = m - 1; } }
    FreeColorMap(c); return lo;
}
static void limits(void) { static const LONG prec[] = { 0, 1, 8, 16, 32, 64, 100, 200, 400 }; int d, e, p, s; for (d = 1; d <= 8; d++) for (e = 0; e < (1 << d) - 1; e += d < 5 ? 1 : (1 << d - 4) - (d == 8 && e & 32)) for (s = 1; s < 4; s++) { LONG f = 0; printf("%d %d %d", d, e, s); for (p = 0; p < 9; p++) { LONG l = limit(d, e, s, prec[p], &f); if (!p) printf(" f%ld", f); printf(" %ld", l); } printf("\n"); } }
static void more(void)
{
    int i, n, d; static struct ViewPort vp; static struct RasInfo ri; static struct BitMap bm; struct ColorMap *c; static struct UCopList u; struct CopList *l;
    for (n = 1; n <= 16; n += n < 4 ? 1 : 3) for (d = 1; d < 9; d += 2) { InitVPort(&vp); vp.RasInfo = &ri; ri.BitMap = &bm; bm.Depth = d; c = GetColorMap(n); vp.ColorMap = c; AttachPalExtra(c, &vp); printf("colours %d depth %d:", n, d); pal(c, 8); FreeColorMap(c); }
    c = GetColorMap(8); { UWORD *h = c->ColorTable, *w = c->LowColorBits; static const UBYTE t[][3] = { { 1, 2, 3 }, { 0x1f, 0, 0 }, { 0, 0x1e, 0 }, { 0, 0, 0x1d }, { 0xff, 0, 0 }, { 0, 0xff, 0 }, { 0, 0, 0xff } }; for (i = 0; i < 7; i++) { SetRGB4CM(c, 1, t[i][0], t[i][1], t[i][2]); printf("rgb4 %x %x %x: %x %x\n", t[i][0], t[i][1], t[i][2], h[1], w[1]); }
        for (i = 0; i < 3; i++) { SetRGB32CM(c, 1, i ? 0 : 0x12345678, i == 1 ? 0x12345678 : 0, i == 2 ? 0x12345678 : 0); printf("rgb32: %x %x\n", h[1], w[1]); } SetRGB32CM(c, 1, 0x9724b147, 0x2d31b3aa, 0x8b54d68b); printf("rgb32 random: %x %x\n", h[1], w[1]); }
    UCopperListInit(&u, 4); for (i = 0; i < 8; i++) { int j; for (j = 0; j < 2; j++) { LONG r = 0; if (!j) r = CMove(&u, (APTR)0x180, i); else CBump(&u); l = u.CopList; printf("%s %d: %ld first %d/%d next %d, now %s %d/%d at %d\n", j ? "bump" : "move", i, r & 0xffff, u.FirstCopList->Count, u.FirstCopList->MaxCount, u.FirstCopList->Next != 0, l == u.FirstCopList ? "first" : "other", l->Count, l->MaxCount, (int)(l->CopPtr - l->CopIns)); } }
    UCopperListInit(&u, 2); l = u.CopList; printf("again 2: %s %d/%d next %d\n", l == u.FirstCopList ? "first" : "other", l->Count, l->MaxCount, l->Next != 0);
}
/* what comes out for a wanted colour at distance m from the only different shared one: s that one, n a new pen, - none; runs of equal answers. Depth, how many pens stay free, FailIfBad */
static void fail(void)
{
    static const LONG prec[] = { -2, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 }; static struct ViewPort vp; static struct RasInfo ri; static struct BitMap bm; int d, fr, p, fl, m; for (d = 2; d < 4; d++) for (fr = 0; fr < 2 && fr < (1 << d) - 1 + (d == 1); fr++) for (fl = 1; fl < 2; fl++) for (p = 0; p < 16; p++) { struct ColorMap *c = GetColorMap(16); struct TagItem t[3]; int i, last = 0, own; InitVPort(&vp); vp.RasInfo = &ri; ri.BitMap = &bm; InitBitMap(&bm, d, 320, 200); vp.ColorMap = c; AttachPalExtra(c, &vp); t[0].ti_Tag = OBP_Precision; t[0].ti_Data = prec[p]; t[1].ti_Tag = OBP_FailIfBad; t[1].ti_Data = fl; t[2].ti_Tag = TAG_DONE;
        own = ObtainPen(c, -1, 0, 0, 0, 0); for (i = 1; i < (1 << d) - fr; i++) ObtainPen(c, -1, 0, 0, 0, PEN_EXCLUSIVE); printf("depth %d free %d fail %d precision %ld:", d, c->PalExtra->pe_NFree, fl, prec[p]);
        for (m = 0; m < 1786; m++) { int a = m / 4, b = 0, e, w; LONG r; if (a > 255) a = 255; e = m - 4 * a; if (e > 510) { b = 255; e -= 510; } else { b = e / 2; e -= 2 * b; } r = ObtainBestPenA(c, C8(a), C8(b), C8(e), t); w = r < 0 ? '-' : r == own ? 's' : 'n'; if (r >= 0) ReleasePen(c, r); if (w != last) printf(" %d%c", m, w); last = w; } printf("\n"); FreeColorMap(c); }
}
/* how fine FindColor() looks: 0x80000000 wanted, one colour at 0x81 (distance 4 * 0x100), the other one 0x7f, wanted moved by x */
static void fine(void)
{
    static const struct { UBYTE a[3], b[3]; } t[] = { { { 0x80, 0, 0 }, { 0x81, 0, 0 } }, { { 0x80, 0, 0 }, { 0x82, 0, 0 } }, { { 0x80, 0, 0 }, { 0x84, 0, 0 } }, { { 0x80, 0, 0 }, { 0x90, 0, 0 } }, { { 0x80, 0, 1 }, { 0x82, 0, 0 } }, { { 0x80, 0, 1 }, { 0x84, 0, 0 } }, { { 0x80, 0, 2 }, { 0x84, 0, 0 } }, { { 0x80, 0, 3 }, { 0x84, 0, 0 } }, { { 0x80, 1, 0 }, { 0x84, 0, 0 } }, { { 0x80, 0, 1 }, { 0x90, 0, 0 } }, { { 0x80, 0, 2 }, { 0x90, 0, 0 } }, { { 0x80, 0, 4 }, { 0x90, 0, 0 } }, { { 0x80, 0, 8 }, { 0x90, 0, 0 } }, { { 0x80, 1, 0 }, { 0x90, 0, 0 } }, { { 0x80, 4, 0 }, { 0x90, 0, 0 } }, { { 0x80, 0, 0 }, { 0x90, 0, 4 } }, { { 0x80, 0, 0 }, { 0x90, 4, 0 } } };
    struct ColorMap *c = GetColorMap(2); int i, k; ULONG x; for (i = 0; i < sizeof(t) / sizeof(*t); i++) { printf("%x,%x,%x %x,%x,%x:", t[i].a[0], t[i].a[1], t[i].a[2], t[i].b[0], t[i].b[1], t[i].b[2]); for (k = 0; k < 2; k++) { int last = -1, r; SetRGB32CM(c, k, C8(t[i].a[0]), C8(t[i].a[1]), C8(t[i].a[2])); SetRGB32CM(c, !k, C8(t[i].b[0]), C8(t[i].b[1]), C8(t[i].b[2])); for (x = 0x7f000000; x < 0x91000000; x += 0x8000) if ((r = FindColor(c, x, 0, 0, 1)) != last) { printf(" %lx:%s", x, r == k ? "a" : "b"); last = r; } printf(k ? "\n" : "  | a last:"); } }
}
int main(int c, char **v)
{
    setvbuf(stdout, NULL, _IONBF, 0); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); if (c < 2 || !strcmp(v[1], "maps")) maps(); else if (!strcmp(v[1], "sets")) sets(); else if (!strcmp(v[1], "pens")) pens(); else if (!strcmp(v[1], "nodes")) nodes(); else if (!strcmp(v[1], "find")) find(); else if (!strcmp(v[1], "best")) best(); else if (!strcmp(v[1], "limits")) limits(); else if (!strcmp(v[1], "more")) more(); else if (!strcmp(v[1], "fail")) fail(); else if (!strcmp(v[1], "fine")) fine(); else if (!strcmp(v[1], "copper")) copper(); else views(); printf("ended\n"); return 0;
}
