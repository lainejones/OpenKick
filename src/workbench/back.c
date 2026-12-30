/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library: what lies behind the icons. IPrefs reads ENV:sys/wbpattern.prefs, loads or paints the picture for the screen and hands it over with a call without a name, -84:
 * d0 1 the Workbench window, 2 the drawers; d1 the picture or NULL (tests/wbspat.c). The picture stays IPrefs's; it is let go before the next one comes, so nobody may still be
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
/* the Workbench's own process: the windows get the new one */
void w_refill(W)
{
    struct Dir *d; UBYTE which; Forbid(); which = wb->refill; wb->refill = 0; Permit(); if (which) EACH(d, &wb->dirs) if (which & 1 << kind(d)) w_draw(wb, d);
}
/* -84 */
LONG w_SetBack(register LONG which R(d0), register struct Back *b R(d1), BASE)
{
    APTR old; if (which != 1 && which != 2) return 0; which--;
    ObtainSemaphore(&wb->fillsem); old = wb->fill[which]; wb->fill[which] = b; ReleaseSemaphore(&wb->fillsem);
    if (old || b) { Forbid(); wb->refill |= 1 << which; Permit(); w_wake(wb); }
    return 0;
}
