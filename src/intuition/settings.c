/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: the settings that IPrefs reads from the disk and hands over: which mode, font, colours and pens the Workbench has, how large the visible part of a monitor is, what the pointer looks like.
 * They come by a call of their own, i_SetIPrefs(data, length, kind). Programs do not know it; what is in the data is that of the files (prefs/ of the NDK) */
#include "intuition.h"
#include "screen.h"
#include "window.h"
#include "input.h"
#include <graphics/gfxbase.h>

static WORD least(WORD a, WORD b) { return a < b ? a : b; }
static WORD most(WORD a, WORD b) { return a > b ? a : b; }

/* 1. for the next Workbench that opens. IPrefs closes the old one */
static void mode(struct IntBase *ib, const UBYTE *data, ULONG n)
{
    struct wbmode m = ib->set.mode; struct DimensionInfo d; CopyMem(data, &m, n > sizeof(m) ? sizeof(m) : n); if (!FindDisplayInfo(m.id) || ModeNotAvailable(m.id) || !GetDisplayInfoData(NULL, &d, sizeof(d), DTAG_DIMS, m.id) || m.depth > d.MaxDepth) return; if (!m.depth) m.depth = 1; ib->set.mode = m;
}
/* 2. data: struct TextAttr with the name behind it, then 0: for everything, 1: for the Workbench. The font stays open, so it stays in memory */
struct fontset { struct TextAttr ta; char name[36]; UWORD which; };
static LONG font(struct IntBase *ib, const struct fontset *f, ULONG n)
{
    struct setup *s = &ib->set; struct TextFont *t, *old; WORD i; if (n < sizeof(*f) || !(t = OpenFont((struct TextAttr *)&f->ta))) return FALSE;
    if (f->which) { old = s->open; s->open = t; for (i = 0; i < sizeof(s->name) - 1 && f->ta.ta_Name[i]; i++) s->name[i] = f->ta.ta_Name[i]; s->name[i] = 0; s->font = f->ta; s->font.ta_Name = (STRPTR)s->name; if (old) CloseFont(old); }
    else ib->deflt = ib->gfx->DefaultFont = t;               /* windows and screens keep pointers to the old one */
    return TRUE;
}
/* 3. where the picture begins, how large text and standard overscan are: counted in points of that mode, for all modes of its monitor */
/* a call of graphics.library that is not for programs: the counterpart of GetDisplayInfoData() */
static void setinfo(struct IntBase *ib, APTR data, ULONG n, ULONG tag, ULONG mode)
{
    register APTR a0 __asm("a0") = NULL; register APTR a1 __asm("a1") = data; register ULONG d0 __asm("d0") = n; register ULONG d1 __asm("d1") = tag; register ULONG d2 __asm("d2") = mode; register APTR a6 __asm("a6") = ib->gfx;
    __asm volatile ("jsr -0x2ee(a6)" : "+r" (a0), "+r" (a1), "+r" (d0), "+r" (d1) : "r" (d2), "r" (a6) : "cc", "memory");
}
struct overset { ULONG id; Point pos, text; struct Rectangle std; };
static ULONG monitor(struct IntBase *ib, ULONG id) { ULONG m = id & MONITOR_ID_MASK; return m ? m : ib->gfx->DisplayFlags & PAL ? PAL_MONITOR_ID : NTSC_MONITOR_ID; }
static void overscan(struct IntBase *ib, const struct overset *o)
{
    struct MonitorInfo m; struct DimensionInfo d; ULONG mon = monitor(ib, o->id); if (!GetDisplayInfoData(NULL, &m, sizeof(m), DTAG_MNTR, o->id)) return;
    { Point p = o->pos; const struct Rectangle *q = &m.ViewPositionRange; if (q->MaxX > q->MinX) p.x = most(q->MinX, least(q->MaxX, p.x)); if (q->MaxY > q->MinY) p.y = most(q->MinY, least(q->MaxY, p.y)); m.ViewPosition = p; } setinfo(ib, &m, sizeof(m), DTAG_MNTR, o->id);                          /* what the monitor can show at most then lies elsewhere; graphics.library sees to that */
    if (!GetDisplayInfoData(NULL, &d, sizeof(d), DTAG_DIMS, o->id)) return;
    { const struct Rectangle *l = &d.MaxOScan, *n = &d.Nominal; d.TxtOScan.MinX = d.TxtOScan.MinY = 0; d.TxtOScan.MaxX = most(n->MaxX, least(l->MaxX, o->text.x - 1)); d.TxtOScan.MaxY = most(n->MaxY, least(l->MaxY, o->text.y - 1));
      d.StdOScan.MinX = most(l->MinX, least(0, o->std.MinX)); d.StdOScan.MinY = most(l->MinY, least(0, o->std.MinY)); d.StdOScan.MaxX = most(n->MaxX, least(l->MaxX, o->std.MaxX)); d.StdOScan.MaxY = most(n->MaxY, least(l->MaxY, o->std.MaxY)); }
    setinfo(ib, &d, sizeof(d), DTAG_DIMS, o->id); if (mon == monitor(ib, 0)) { ib->prefs.ViewXOffset = m.ViewPosition.x - ib->prefs.ViewInitX; ib->prefs.ViewYOffset = m.ViewPosition.y - ib->prefs.ViewInitY; if (GetDisplayInfoData(NULL, &d, sizeof(d), DTAG_DIMS, HIRES_KEY)) { ib->prefs.RowSizeChange = d.TxtOScan.MaxY - d.Nominal.MaxY; ib->prefs.ColumnSizeChange = d.TxtOScan.MaxX - d.Nominal.MaxX; } } ib->monitor = 0; if (ib->pub.FirstScreen) i_rethink(ib, TRUE);
}
/* also from struct Preferences: only the place */
void i_oldplace(struct IntBase *ib) { struct MonitorInfo m; if (!GetDisplayInfoData(NULL, &m, sizeof(m), DTAG_MNTR, 0)) return; m.ViewPosition.x = ib->prefs.ViewInitX + ib->prefs.ViewXOffset; m.ViewPosition.y = ib->prefs.ViewInitY + ib->prefs.ViewYOffset; setinfo(ib, &m, sizeof(m), DTAG_MNTR, 0); }
/* 8. 0 to 3: the first four of every screen, 4 to 7: the last four of one with more, 8 to 10: the pointer. Those that are on show change at once */
struct colour { WORD n; UWORD rgb[3]; };
static ULONG wide(UWORD c) { return (ULONG)c << 16 | c; }
void i_colour(struct IntBase *ib, struct ColorMap *cm, struct ViewPort *v, WORD to, WORD n) { const UWORD *c = ib->set.rgb[n]; if (v) SetRGB32(v, to, wide(c[0]), wide(c[1]), wide(c[2])); else SetRGB32CM(cm, to, wide(c[0]), wide(c[1]), wide(c[2])); }
static void colours(struct IntBase *ib, const struct colour *c, ULONG n)
{
    struct Screen *s; for (; n >= sizeof(*c) && c->n != -1; c++, n -= sizeof(*c)) {
        WORD k = c->n; if (k < 0 || k > 10) continue; CopyMem(c->rgb, ib->set.rgb[k], 6);
        for (s = ib->pub.FirstScreen; s; s = s->NextScreen) if (k > 7) i_colour(ib, NULL, &s->ViewPort, 9 + k, k); else if ((s->Flags & SCREENTYPE) == WBENCHSCREEN) { if (k < 4) i_colour(ib, NULL, &s->ViewPort, k, k); else if (SCR(s)->di.dri_Depth > 2) i_colour(ib, NULL, &s->ViewPort, (1 << SCR(s)->di.dri_Depth) - 8 + k, k); }
    }
}
/* from the 12 bits of struct Preferences; `all`: also what did not change */
void i_oldcolours(struct IntBase *ib, const struct Preferences *was)
{
    const UWORD *c = &ib->prefs.color0, *o = &was->color0; WORD i, k; for (i = 0; i < 7; i++) { UWORD *t; if (i == 4) { c = &ib->prefs.color17 - 4; o = &was->color17 - 4; } if (c[i] == o[i]) continue; t = ib->set.rgb[i < 4 ? i : i + 4]; for (k = 0; k < 3; k++) t[k] = (c[i] >> (8 - 4 * k) & 15) * 0x1111; }
}
/* 9. the pens of a Workbench with up to four colours, and of one with more */
static void pens(struct IntBase *ib, const UWORD *p, ULONG n) { WORD k = p[1] != 0, i; UWORD *t = ib->set.pens[k]; for (i = 0; i < PENS && 10 + 2 * i <= n; i++) t[i] = p[4 + i]; if (i == PENS) ib->set.haspens[k] = TRUE; }

/* the start: what is so without IPrefs */
void i_settings(struct IntBase *ib)
{
    static const UWORD more[] = { 0xe44, 0x5d5, 0x04d, 0xe90 }; struct setup *s = &ib->set; WORD i, k; struct Preferences none; CopyMem(&ib->prefs, &none, sizeof(none)); for (i = 0; i < 4; i++) { (&none.color0)[i] ^= 1; if (i < 3) (&none.color17)[i] ^= 1; for (k = 0; k < 3; k++) s->rgb[4 + i][k] = (more[i] >> (8 - 4 * k) & 15) * 0x1111; }
    i_oldcolours(ib, &none); s->mode.id = HIRES_KEY; s->mode.w = s->mode.h = (UWORD)-1; s->mode.depth = ib->prefs.wb_Depth ? ib->prefs.wb_Depth : 2; CopyMem("topaz.font", s->name, 11); s->font.ta_Name = (STRPTR)s->name; s->font.ta_YSize = 8;
    s->ctl.patience = 30; s->ctl.flags = 0x24; s->ctl.key[0] = 'n'; s->ctl.key[1] = 'm'; s->ctl.key[2] = 'v'; s->ctl.key[3] = 'b';
}
ULONG i_SetIPrefs(register const UBYTE *data R(a0), register ULONG n R(d0), register ULONG kind R(d1), IB)
{
    ULONG r = TRUE; LOCK; switch (kind) {
    case 1: mode(ib, data, n); break; case 2: r = font(ib, (APTR)data, n); break; case 3: if (n >= sizeof(struct overset)) overscan(ib, (APTR)data); break;
    case 4: CopyMem(data, &ib->set.ctl, n > sizeof(ib->set.ctl) ? sizeof(ib->set.ctl) : n); break;
    case 7: r = n >= 16 ? i_newpointer(ib, (APTR)data) : 0; break; case 8: colours(ib, (APTR)data, n); break; case 9: if (n >= 10) pens(ib, (APTR)data, n); break; default: r = FALSE;
    } UNLOCK; return r;
}
