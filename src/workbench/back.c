/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library: what lies behind the icons. IPrefs reads ENV:sys/wbpattern.prefs, loads or paints the picture for the screen and hands it over with a call without a name, -84:
 * d0 1 the Workbench window, 2 the drawers; d1 the picture or NULL (tests/wbspat.c); 3 and 4: the fonts, see below. What the call gives back is the record of the call before with that d0 (tests/fontspy.c). The picture stays IPrefs's; it is let go before the next one comes, so nobody may still be
 * drawing with the old one when the call returns: wb->fillsem.
 *
 * It starts at the window's corner and stays there when the icons are scrolled, as in 3.1 (tests/wbtest.py, set epat) */
#include "workbench.h"

struct Back { struct BitMap *bm; UWORD w, h; };
struct BackMsg { struct Layer *l; struct Rectangle r; LONG x, y; };

static ULONG paint(register struct Hook *h R(a0), register struct RastPort *rp R(a2), register struct BackMsg *m R(a1))
{
    struct WB *wb = (struct WB *)h->h_SubEntry; struct Back *b; struct Rectangle r = m->r; struct RastPort q = *rp; LONG x, y, w, n, sx, sy, sy0, sx0; q.Layer = NULL;
    ObtainSemaphoreShared(&wb->fillsem); b = wb->fill[(LONG)h->h_Data];
    if (!b || !b->bm || !b->w || !b->h || GetBitMapAttr(b->bm, BMA_DEPTH) < GetBitMapAttr(q.BitMap, BMA_DEPTH)) { SetDrMd(&q, JAM1); SetWrMsk(&q, 0xff); q.AreaPtrn = NULL; q.Flags &= ~AREAOUTLINE; SetAPen(&q, 0); RectFill(&q, r.MinX, r.MinY, r.MaxX, r.MaxY); }
    if (b && b->bm && b->w && b->h) {
        w = b->w; n = b->h; sx0 = m->x % w; if (sx0 < 0) sx0 += w; sy0 = m->y % n; if (sy0 < 0) sy0 += n;
        for (y = r.MinY, sy = sy0; y <= r.MaxY; y += n - sy, sy = 0) for (x = r.MinX, sx = sx0; x <= r.MaxX; x += w - sx, sx = 0) {
            LONG dw = w - sx, dh = n - sy; if (dw > r.MaxX - x + 1) dw = r.MaxX - x + 1; if (dh > r.MaxY - y + 1) dh = r.MaxY - y + 1;
            BltBitMap(b->bm, sx, sy, q.BitMap, x, y, dw, dh, 0xc0, 0xff, NULL);
        }
    }
    ReleaseSemaphore(&wb->fillsem); return 0;
}
static LONG kind(struct Dir *d) { return d->lock ? 1 : 0; }

void w_backs(W) { LONG k; InitSemaphore(&wb->fillsem); for (k = 0; k < 2; k++) { wb->back[k].h_Entry = (APTR)paint; wb->back[k].h_SubEntry = (APTR)wb; wb->back[k].h_Data = (APTR)k; } }
/* lists have none, as in 3.1 */
struct Hook *w_backhook(W, struct Dir *d) { return wb->fill[kind(d)] && d->view <= V_ICON ? &wb->back[kind(d)] : LAYERS_BACKFILL; }
void w_backset(W, struct Dir *d) { struct Hook *h = w_backhook(wb, d); if (d->w && d->w->WLayer->BackFill != h) InstallLayerHook(d->w->WLayer, h); }
/* Font prefs, by the same call: d0 3 the font of the icons' names with its pens, 4 the system font, for the lists; the columns behind the names there have the icon font's pens.
 * IPrefs forgets a record once it has handed it over: it takes the one that comes back, closes its font and frees it; without that both stay for good. So the font is held here by its use count until the process has changed over (tests/wbtest.py, set F) */
struct FontMsg { struct TextAttr *attr; struct TextFont *font; UWORD mode; UBYTE front, back; };
static void hold(W, struct TextFont **to, struct TextFont *f) { struct TextFont *old; Forbid(); f->tf_Accessors++; old = *to; *to = f; Permit(); if (old) CloseFont(old); }
/* what has been handed over so far; before that the default font */
void w_fonts(W)
{
    struct TextFont *n[2]; LONG k; Forbid(); for (k = 0; k < 2; k++) { n[k] = wb->newfont[k]; wb->newfont[k] = NULL; } if (n[0]) { wb->front = wb->nfront; wb->behind = wb->nback; wb->mode = wb->nmode; wb->pens = 1; } Permit();
    for (k = 0; k < 2; k++) { struct TextFont **f = k ? &wb->lfont : &wb->font; if (n[k]) { hold(wb, f, n[k]); CloseFont(n[k]); } else if (!*f) hold(wb, f, wb->gfx->DefaultFont); }
}
void w_namepens(W, struct RastPort *r) { SetAPen(r, wb->pens ? wb->front : wb->di->dri_Pens[TEXTPEN]); SetBPen(r, wb->pens ? wb->behind : 0); SetDrMd(r, wb->pens ? wb->mode : JAM2); }
static LONG pens(W) { return wb->pens ? wb->front << 16 | wb->behind << 8 | wb->mode : -1; }
/* the Workbench's own process: the windows get the new one */
void w_refill(W)
{
    if (wb->newfont[0] || wb->newfont[1]) {      /* another font for the icons, or other pens: 3.1 cleans up all windows */
        struct Dir *e; struct Ico *i; struct TextFont *f = wb->font; LONG p = pens(wb); w_fonts(wb);
        EACH(e, &wb->dirs) { EACH(i, &e->icons) w_measure(wb, i); if (f != wb->font || p != pens(wb)) w_cleanup(wb, e); else w_show(wb, e); }
    }
    struct Dir *d; UBYTE which; Forbid(); which = wb->refill; wb->refill = 0; Permit(); if (which & 4) w_newlanguage(wb); if (which & 3) EACH(d, &wb->dirs) if (which & 1 << kind(d)) w_draw(wb, d);
}
/* -84 */
LONG w_SetBack(register LONG which R(d0), register struct Back *b R(d1), BASE)
{
    struct FontMsg *m = (struct FontMsg *)b; struct Back *old; if (which == 5) { Forbid(); wb->refill |= 4; Permit(); w_wake(wb); return 0; }      /* the language: tests/deutsch.py */
    if ((ULONG)--which > 3 || (which > 1 && (!m || !m->font))) return 0;
    ObtainSemaphore(&wb->fillsem); Forbid(); old = wb->fill[which]; wb->fill[which] = b;
    if (which < 2) { if (old || b) wb->refill |= 1 << which; } else { if (which == 2) { wb->nfront = m->front; wb->nback = m->back; wb->nmode = m->mode; } hold(wb, &wb->newfont[which - 2], m->font); }
    Permit(); ReleaseSemaphore(&wb->fillsem); if (old || b) w_wake(wb); return (LONG)old;
}
