/* SPDX-License-Identifier: MPL-2.0 */
/* setcmp SCENE...   what the settings do that IPrefs hands to intuition.library, by the call at -0x240: (data a0, length d0, kind d1). Runs against the ROM's intuition; tests/settest.py starts it under two ROMs.
 * No shell window may be open, it would hold the Workbench */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <intuition/intuitionbase.h>
#include <intuition/pointerclass.h>
#include <graphics/gfxbase.h>
#include <graphics/displayinfo.h>
#include <stdio.h>
#include <string.h>
static ULONG set(APTR p, ULONG n, ULONG k) { register ULONG d0 __asm("d0") = n; register ULONG d1 __asm("d1") = k; register APTR a0 __asm("a0") = p; register APTR a6 __asm("a6") = IntuitionBase; __asm volatile ("jsr -0x240(a6)" : "+r" (d0), "+r" (d1), "+r" (a0) : "r" (a6) : "a1", "cc", "memory"); return d0; }
static void rect(const char *n, const struct Rectangle *r) { printf(" %s %d,%d-%d,%d", n, r->MinX, r->MinY, r->MaxX, r->MaxY); }
static void one(const char *n, struct Screen *s, int full)
{
    struct DrawInfo *d; int i; struct ColorMap *c; ULONG t[3]; struct Rectangle r; if (!s) { printf(" %s: none\n", n); return; } d = GetScreenDrawInfo(s); c = s->ViewPort.ColorMap;
    printf(" %s: %d,%d %dx%dx%d flags %x id %lx font %s %d/%x bar %d vp %d,%d", n, s->LeftEdge, s->TopEdge, s->Width, s->Height, d->dri_Depth, s->Flags, GetVPModeID(&s->ViewPort), s->Font->ta_Name, s->Font->ta_YSize, s->Font->ta_Style, s->BarHeight, s->ViewPort.DxOffset, s->ViewPort.DyOffset); rect("clip", &c->cm_vpe->DisplayClip); printf("\n");
    if (full) { printf("  pens"); for (i = 0; i <= d->dri_NumPens; i++) printf(" %x", d->dri_Pens[i]); printf(" flags %x colours", d->dri_Flags); for (i = 0; i < c->Count && i < 256; i++) { GetRGB32(c, i, 1, t); if (i < 32 || i > 251) printf(" %d:%04lx%04lx%04lx", i, t[0] >> 16, t[1] >> 16, t[2] >> 16); } printf("\n"); } FreeScreenDrawInfo(s, d);
}
static struct Screen *own(int depth, ULONG tag, ULONG v) { static UWORD none[] = { 0xffff }; ULONG t[] = { SA_Depth, depth, SA_Quiet, TRUE, SA_DisplayID, 0x29000, SA_Pens, (ULONG)none, tag, v, TAG_DONE }; return OpenScreenTagList(NULL, (struct TagItem *)t); }
static void prefs(void) { struct Preferences p; int i; GetPrefs(&p, sizeof(p)); printf(" prefs"); for (i = 0; i < (int)sizeof(p); i++) printf("%s%02x", i & 3 ? "" : " ", ((UBYTE *)&p)[i]); printf("\n"); }
static void over(ULONG id) { struct Rectangle r; int i; struct DimensionInfo d; struct MonitorInfo m; printf(" overscan %lx:", id); for (i = 1; i < 5; i++) if (QueryOverscan(id, &r, i)) rect("", &r); if (GetDisplayInfoData(NULL, (UBYTE *)&d, sizeof(d), DTAG_DIMS, id)) { rect("gfx", &d.TxtOScan); rect("", &d.StdOScan); rect("", &d.MaxOScan); } if (GetDisplayInfoData(NULL, (UBYTE *)&m, sizeof(m), DTAG_MNTR, id)) { printf(" pos %d,%d pref %d", m.ViewPosition.x, m.ViewPosition.y, m.PreferredModeID != 0); rect("", &m.ViewPositionRange); } printf("\n"); }
static void all(const char *n)
{
    struct Screen *s; int i; printf("-- %s\n", n); s = (struct Screen *)OpenWorkBench(); one("workbench", s, 1); for (i = 1; i < 5; i++) { s = own(i == 4 ? 8 : i, TAG_IGNORE, 0); one("own", s, 1); if (s) CloseScreen(s); }
    s = own(3, SA_FullPalette, TRUE); one("full palette", s, 1); if (s) CloseScreen(s); s = own(3, SA_LikeWorkbench, TRUE); one("like workbench", s, 1); if (s) CloseScreen(s); s = own(3, SA_SysFont, 1); one("sysfont 1", s, 0); if (s) CloseScreen(s); { ULONG t[] = { SA_LikeWorkbench, TRUE, TAG_DONE }; s = OpenScreenTagList(NULL, (struct TagItem *)t); one("only like", s, 1); if (s) CloseScreen(s); } s = own(8, SA_FullPalette, TRUE); one("full palette 8", s, 1); if (s) CloseScreen(s);
    printf(" default font %s %d, view %d,%d modes %x\n", GfxBase->DefaultFont->tf_Message.mn_Node.ln_Name, GfxBase->DefaultFont->tf_YSize, IntuitionBase->ViewLord.DxOffset, IntuitionBase->ViewLord.DyOffset, IntuitionBase->ViewLord.Modes); over(0x21000); over(0x29000); over(0x11000); over(0x8000); prefs(); printf(" close %ld\n", CloseWorkBench()); fflush(stdout);
}
#define SCENE(n) if (!strcmp(w, n)) { printf("== %s\n", w);
struct mode { ULONG id; WORD w, h, d, ctl; };
static void mode(const char *n, ULONG id, int w, int h, int d, int c, int len) { struct mode m; struct Screen *s; ULONG r; m.id = id; m.w = w; m.h = h; m.d = d; m.ctl = c; r = set(&m, len, 1); printf("-- mode %s: %lx\n", n, r); s = (struct Screen *)OpenWorkBench(); one("workbench", s, 1); printf(" close %ld\n", CloseWorkBench()); fflush(stdout); }
struct cs { WORD i; UWORD r, g, b; };
int main(int c, char **v)
{
    int k, i; struct Screen *s; ULONG r; Delay(25);
    for (k = 1; k < c; k++) { const char *w = v[k];
    SCENE("start") all("start"); }
    SCENE("mode") mode("as IPrefs", 0x8000, -1, -1, 2, 2, 12); mode("pal 700x300x3", 0x29000, 700, 300, 3, 3, 12); mode("ctl 0", 0x29000, 700, 300, 3, 0, 12); mode("ctl 1", 0x29000, 700, 300, 1, 1, 12); mode("ctl 4", 0x29000, 700, 300, 2, 4, 12); mode("ctl ffff", 0x29000, 700, 300, 2, -1, 12); mode("depth 9", 0x29000, 700, 300, 9, 2, 12); mode("small", 0x29000, 100, 50, 2, 2, 12); mode("lores", 0x21000, -1, -1, 4, 2, 12); mode("none such", 0x12345678, -1, -1, 2, 2, 12); mode("depth 0", 0x29000, -1, -1, 0, 2, 12); mode("depth 9", 0x29000, -1, -1, 9, 2, 12); mode("depth -1", 0x29000, -1, -1, -1, 2, 12); mode("laced", 0x29004, -1, -1, 3, 2, 12);
        { struct mode m = { 0x29000, -1, -1, 3, 2 }; s = (struct Screen *)OpenWorkBench(); one("open", s, 0); r = set(&m, 12, 1); printf(" with it open: %lx\n", r); one("now", IntuitionBase->FirstScreen, 0); { struct Window *x; ULONG t[] = { WA_Width, 200, WA_Height, 80, WA_CustomScreen, (ULONG)IntuitionBase->FirstScreen, TAG_DONE }; x = OpenWindowTagList(NULL, (struct TagItem *)t); m.d = 1; r = set(&m, 12, 1); printf(" with a window on it: %lx\n", r); one("now", IntuitionBase->FirstScreen, 0); CloseWindow(x); } CloseWorkBench(); } all("after"); mode("pal 700x300x3", 0x29000, 700, 300, 3, 3, 12); all("large"); mode("lores", 0x21000, -1, -1, 3, 0, 12); all("lores"); }
    SCENE("font") { static struct { struct TextAttr a; char n[38]; } f; int j; strcpy(f.n, "topaz.font"); f.a.ta_Name = (STRPTR)f.n; for (i = 0; i < 2; i++) for (j = 0; j < 2; j++) { f.a.ta_YSize = j ? 8 : 9; f.a.ta_Flags = 0; f.n[37] = i; r = set(&f, 46, 2); printf("screen %d size %d: %lx\n", i, f.a.ta_YSize, r); all("then"); } strcpy(f.n, "nosuch.font"); r = set(&f, 46, 2); printf("no such: %lx\n", r); s = (struct Screen *)OpenWorkBench(); one("workbench", s, 0); CloseWorkBench(); } }
    SCENE("overscan") { static WORD o[][10] = { { 2, 0x1000, 0x7d, 0x2b, 660, 270, -4, -5, 670, 280 }, { 2, 0x9000, 0x85, 0x30, 648, 260, -2, -3, 690, 270 }, { 1, 0x1000, 0x70, 0x2a, 640, 210, 0, 0, 660, 215 }, { 0, 0, 0x77, 0x2f, 656, 262, -8, -4, 680, 272 }, { 2, 0x1000, 0x7d, 0x2b, 100, 20, 0, 0, 90, 10 }, { 2, 0x1000, 0x7d, 0x2b, 5000, 5000, -900, -900, 4000, 4000 } }; for (i = 0; i < 6; i++) { r = set(o[i], 20, 3); printf("-- overscan %d: %lx\n", i, r); over(0); over(0x8000); over(0x8004); over(0x21000); over(0x29000); over(0x29004); over(0x29020); over(0x11000); over(0x19004); over(0x39024); printf(" view %d,%d\n", IntuitionBase->ViewLord.DxOffset, IntuitionBase->ViewLord.DyOffset); prefs(); s = (struct Screen *)OpenWorkBench(); one("workbench", s, 0); CloseWorkBench(); } } }
    SCENE("colours") { static struct cs a[] = { { 0, 0x9999, 0x8888, 0x7777 }, { 1, 0x1111, 0x2222, 0x3333 }, { 3, 0x5555, 0x6666, 0xaaaa }, { -1 } }, b[] = { { 8, 0x1212, 0x2323, 0x3434 }, { 9, 0x4545, 0x5656, 0x6767 }, { 10, 0x7878, 0x8989, 0x9a9a }, { -1 } }, d[] = { { 4, 0xabab, 0x1010, 0 }, { 5, 0xcdcd, 0x2020, 0 }, { 6, 0xefef, 0x3030, 0 }, { 7, 0xfefe, 0x4040, 0 }, { 11, 0xaaaa, 0xbbbb, 0xcccc }, { 17, 0xdddd, 0xeeee, 0 }, { 31, 0x1234, 0x5678, 0x9abc }, { -1 } };
        s = (struct Screen *)OpenWorkBench(); r = set(a, sizeof(a), 8); printf("a: %lx\n", r); one("open one", s, 1); prefs(); r = set(b, sizeof(b), 8); printf("b: %lx\n", r); one("open one", s, 1); prefs(); CloseWorkBench(); all("a b"); s = (struct Screen *)OpenWorkBench(); r = set(d, sizeof(d), 8); printf("d: %lx\n", r); one("open one", s, 1); CloseWorkBench(); all("d"); } }
    SCENE("pens") { static UWORD p[][18] = { { 13, 0, 0, 0, 1, 2, 3, 1, 2, 3, 1, 0, 2, 1, 2, 1, 0xffff }, { 13, 1, 0, 0, 4, 5, 6, 1, 2, 3, 1, 0, 2, 1, 2, 1, 0xffff }, { 13, 2, 0, 0, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 0xffff }, { 4, 0, 0, 0, 0, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 0xffff, 0 } }; for (i = 0; i < 4; i++) { r = set(p[i], 36, 9); printf("pens %d: %lx\n", i, r); all("then"); } } }
    SCENE("icontrol") { static struct { UWORD to; WORD meta; ULONG flags; UBYTE k[4]; } p[] = { { 77, 2, 0x25, "qwe" }, { 50, 0, 0x24, "nmv" }, { 0, 0, 0, "" } }; for (i = 0; i < 3; i++) { r = set(&p[i], 12, 4); printf("icontrol %d: %lx\n", i, r); } all("then"); } }
    SCENE("pointer") { static struct { APTR p; WORD x, y, words, size; LONG which; ULONG z; } p; static struct BitMap bm, bn; UWORD *m = AllocMem(400, MEMF_CHIP | MEMF_CLEAR); for (i = 0; i < 200; i++) m[i] = 0xaa55 + i * 77; InitBitMap(&bm, 2, 16, 16); bm.Planes[0] = (PLANEPTR)m; bm.Planes[1] = (PLANEPTR)(m + 50); bn = bm;
        for (i = 0; i < 6; i++) { p.p = &bm; p.x = -3; p.y = -2; p.words = 1; p.size = 0; p.which = i & 1; if (i == 4) p.p = NULL; r = set(&p, 20, 7); printf("pointer %d which %ld: %s\n", i, p.which, r == (ULONG)&bm ? "the same" : r == (ULONG)&bn ? "the second" : r == ~0UL ? "-1" : r ? "other" : "0"); } p.which = 5; p.p = &bm; r = set(&p, 20, 7); printf("which 5: %s\n", r ? "not 0" : "0"); for (i = 0; i < 8; i++) { p.p = i & 2 ? &bn : &bm; p.which = i < 4; r = set(&p, 20, 7); printf("two %d which %ld gave %s: %s\n", i, p.which, i & 2 ? "second" : "first", r == (ULONG)&bm ? "first" : r == (ULONG)&bn ? "second" : r == ~0UL ? "-1" : r ? "other" : "0"); } prefs(); }
    }
    SCENE("more") { static struct { struct TextAttr a; char n[40]; } f; strcpy(f.n, "topaz.font"); f.a.ta_Name = (STRPTR)f.n; f.a.ta_YSize = 9; for (i = 10; i < 16; i++) { r = set(&f, 46, i); printf("kind %d: %lx\n", i, r); s = (struct Screen *)OpenWorkBench(); one("workbench", s, 0); CloseWorkBench(); } }
    }
    SCENE("oldfont") struct Preferences p; static WORD h[] = { 9, 8, 0, 11, 9 }; for (i = 0; i < 5; i++) { GetPrefs(&p, sizeof(p)); p.FontHeight = h[i]; SetPrefs(&p, i == 4 ? 1 : sizeof(p), FALSE); GetPrefs(&p, sizeof(p)); printf("height %d, now %d, ", h[i], p.FontHeight); printf("default %d\n", GfxBase->DefaultFont->tf_YSize); s = own(2, TAG_IGNORE, 0); one("own", s, 0); if (s) CloseScreen(s); s = own(2, SA_SysFont, 1); one("sysfont 1", s, 0); if (s) CloseScreen(s); s = (struct Screen *)OpenWorkBench(); one("workbench", s, 0); CloseWorkBench(); }
        { struct Preferences q, d; int k; GetPrefs(&q, sizeof(q)); GetDefPrefs(&d, sizeof(d)); for (k = 0; k < (int)sizeof(q); k++) if ((k < 28 || k > 99) && ((UBYTE *)&q)[k] != ((UBYTE *)&d)[k]) printf("byte %d: %x default %x\n", k, ((UBYTE *)&q)[k], ((UBYTE *)&d)[k]); }
    }
    SCENE("errors") { static ULONG z[20]; for (i = 0; i < 14; i++) { if (i == 1 || i == 2 || i == 7) continue; r = set(z, 0, i); printf("kind %d length 0: %lx\n", i, r); } } } }
    return 0;
}
