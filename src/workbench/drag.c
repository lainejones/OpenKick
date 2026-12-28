/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library: icons that follow the mouse, and where they are dropped
 *
 * The pictures go straight onto the screen, with what was there kept beside them. The layers are locked for each step only and never for the whole drag, so a program that draws meanwhile does not
 * have to wait for the button. Whatever the Workbench draws itself comes after w_dragshow(FALSE) */
#include "workbench.h"
#define EDGEX 4
#define EDGEY 3
#define MOST 64     /* so many are shown */

struct Part { WORD x, y, w, h, row; };
struct Drag { struct Ico **l; LONG n; struct Screen *s; struct BitMap *bm; WORD rows, parts, mx, my, dx, dy; BOOL shown; struct RastPort rp; struct Part p[1]; };

static struct Rectangle org(struct Dir *d) { struct Rectangle r; w_inner(d, &r); r.MinX += d->w->LeftEdge; r.MinY += d->w->TopEdge; return r; }

/* between the screen and the part's row, with only what is on the screen */
static void blit(W, struct Drag *g, struct Part *p, LONG row, BOOL out)
{
    LONG x = p->x + g->dx, y = p->y + g->dy, w = p->w, h = p->h, a = 0; struct BitMap *s = g->s->RastPort.BitMap;
    if (x < 0) a = -x, w += x, x = 0; if (y < 0) row -= y, h += y, y = 0; if (x + w > g->s->Width) w = g->s->Width - x; if (y + h > g->s->Height) h = g->s->Height - y; if (w <= 0 || h <= 0) return;
    if (out) BltBitMap(g->bm, a, row, s, x, y, w, h, 0xc0, 0xff, NULL); else BltBitMap(s, x, y, g->bm, a, row, w, h, 0xc0, 0xff, NULL);
}
void w_dragshow(W, BOOL on)
{
    struct Drag *g = wb->drag; LONG k; WORD dx, dy; if (!g || !g->bm) return; dx = g->mx - wb->gx; dy = g->my - wb->gy;
    if (on ? g->shown && dx == g->dx && dy == g->dy : !g->shown) return;
    LockLayers(&g->s->LayerInfo);
    if (g->shown) for (k = g->parts - 1; k >= 0; k--) blit(wb, g, &g->p[k], g->p[k].row + g->rows, TRUE);
    if (on) { g->dx = dx; g->dy = dy; for (k = 0; k < g->parts; k++) { blit(wb, g, &g->p[k], g->p[k].row + g->rows, FALSE); blit(wb, g, &g->p[k], g->p[k].row, TRUE); } }
    g->shown = on; UnlockLayers(&g->s->LayerInfo); if (on) WaitBlit();
}
static LONG reach(struct Image *i, BOOL v) { LONG m = 0, e; for (; i; i = i->NextImage) { if (i->LeftEdge < 0 || i->TopEdge < 0) return 20000; e = v ? i->TopEdge + i->Height : i->LeftEdge + i->Width; if (e > m) m = e; } return m; }
static void start(W)
{
    struct Drag *g; LONG n, k, w = 0, a, b; struct Ico **l = w_selected(wb, &n), *i; if (!l) return;
    if (!(g = AllocVec(sizeof(*g) + (n < MOST ? n : MOST) * sizeof(struct Part), MEMF_PUBLIC | MEMF_CLEAR))) { FreeVec(l); return; }
    g->l = l; g->n = n; g->s = wb->scr; ObtainSemaphore(&wb->sem);
    for (k = 0; k < n && g->parts < MOST; k++) {
        struct Rectangle o; struct Part *p = &g->p[g->parts]; struct Gadget *q; if ((i = l[k])->app && i->app->gone) continue;
        q = &i->d->do_Gadget; o = org(i->in); p->x = o.MinX + i->x - i->in->ox + EDGEX; p->y = o.MinY + i->y - i->in->oy + EDGEY; p->w = q->Width; p->h = q->Height - 1; p->row = g->rows;
        a = reach(q->GadgetRender, FALSE); b = reach(q->SelectRender, FALSE); if (b > a) a = b; if (p->w > a) a = p->w; if (a > w && a < 2000) w = a; if (a >= 2000) continue;
        a = reach(q->GadgetRender, TRUE); b = reach(q->SelectRender, TRUE); if (b > a) a = b; if (q->Height > a) a = q->Height; if (g->rows + a > 8000) break;
        g->rows += a; l[k]->drawn = 2 + 0; g->parts++; g->p[g->parts - 1].row = g->rows - a;
    }
    if (g->parts && (g->bm = AllocBitMap(w, 2 * g->rows, GetBitMapAttr(g->s->RastPort.BitMap, BMA_DEPTH), BMF_CLEAR, g->s->RastPort.BitMap))) {
        LONG part = 0; InitRastPort(&g->rp); g->rp.BitMap = g->bm;
        for (k = 0; k < n && part < g->parts; k++) if (l[k]->drawn == 2) {
            struct Part *p = &g->p[part++]; struct Gadget *q = &l[k]->d->do_Gadget; struct Image *im = q->GadgetRender; BOOL sel = (q->Flags & GFLG_GADGHIGHBITS) == GFLG_GADGHIMAGE && q->SelectRender; l[k]->drawn = 1;
            if (sel) im = q->SelectRender; if (im) DrawImage(&g->rp, im, 0, p->row);
            if (!sel) { SetDrMd(&g->rp, COMPLEMENT); RectFill(&g->rp, 0, p->row, p->w - 1, p->row + p->h - 1); SetDrMd(&g->rp, JAM1); }
        }
        WaitBlit();
    }
    for (k = 0; k < n; k++) if (l[k]->drawn == 2) l[k]->drawn = 1;
    ReleaseSemaphore(&wb->sem); wb->drag = g;
}
/* the mouse is at x, y of the screen, with an icon grabbed at wb->gx, wb->gy */
void w_dragto(W, LONG x, LONG y)
{
    LONG a = x - wb->gx, b = y - wb->gy; if (!wb->grab) return;
    if (!wb->drag && (a > 2 || a < -2 || b > 1 || b < -1)) { wb->last = NULL; start(wb); }       /* a hand that shakes while it clicks moves nothing */
    if (wb->drag) { wb->drag->mx = x; wb->drag->my = y; }
}

static BOOL holds(struct Ico *i) { return i->type == WBDISK || i->type == WBDRAWER || i->type == WBGARBAGE; }
/* an icon goes from one window to the other as it is */
static void change(W, struct Ico *i, struct Dir *to, struct Put *p)
{
    struct Dir *d = i->in; Remove((struct Node *)i); if (d->view > V_ICON) w_show(wb, d); else { w_patch(wb, d, i, i->x, i->y); w_extent(d); w_scrollbars(wb, d); } w_unlist(wb, i);
    if (p) AddHead((struct List *)&to->icons, (struct Node *)i); else AddTail((struct List *)&to->icons, (struct Node *)i); i->in = to; if (i->win) i->win->up = to; if (p) i->x = p->x, i->y = p->y, i->placed = 1; else i->placed = 0;
    if (to->view > V_ICON) { w_show(wb, to); return; } w_place(wb, to); w_extent(to); w_scrollbars(wb, to); w_patch(wb, to, i, i->x, i->y);
}
static void out(W, struct Ico *i, struct Put *p) { struct Dir *r = w_root(wb); BPTR l; if (!r || i->app || i->type == WBDISK || i->lock || !(l = DupLock(i->in->lock))) return; i->lock = l; change(wb, i, r, p); }
static void back(W, struct Ico *i, struct Put *p)
{
    struct Dir *d, *h = NULL; BPTR l = i->lock; if (!l) return; EACH(d, &wb->dirs) if (d->lock && SameLock(d->lock, l) == LOCK_SAME) h = d;
    w_backdrop(wb, l, i->name, 2); if (h) { i->lock = 0; UnLock(l); change(wb, i, h, p); return; }
    d = i->in; if (i->win) { i->win->from = NULL; i->win->up = NULL; i->win = NULL; } Remove((struct Node *)i); w_patch(wb, d, i, i->x, i->y); AddTail((struct List *)&d->icons, (struct Node *)i); w_drop(wb, i); w_extent(d); w_scrollbars(wb, d);
}
/* menu Leave Out and Put Away */
void w_leave(W)
{
    LONG n, k; struct Ico **l = w_selected(wb, &n); if (!l) return;
    for (k = 0; k < n; k++) if (l[k]->bare || w_nodisk(l[k])) w_say(wb, w_text(wb, 169)); else if (!l[k]->app && l[k]->type != WBDISK) { w_backdrop(wb, w_home(l[k]), l[k]->name, 1); out(wb, l[k], NULL); } FreeVec(l); w_menustate(wb);
}
void w_putaway(W) { LONG n, k; struct Ico **l = w_selected(wb, &n); if (!l) return; for (k = 0; k < n; k++) back(wb, l[k], NULL); FreeVec(l); w_menustate(wb); }

static void drop(W, struct Ico **l, LONG n, LONG x, LONG y)
{
    struct Layer *la; struct Window *w; struct Dir *d, *to = NULL; struct Ico *hit = NULL, *i; struct App *a; struct Put *p; struct Rectangle o; LONG k, dx = x - wb->gx, dy = y - wb->gy; BPTR t = 0;
    LockLayerInfo(&wb->scr->LayerInfo); la = WhichLayer(&wb->scr->LayerInfo, x, y); w = la ? la->Window : NULL; UnlockLayerInfo(&wb->scr->LayerInfo); if (!w) return;
    EACH(d, &wb->dirs) if (d->w == w) to = d;
    if (!to) {
        ObtainSemaphore(&wb->sem); EACH(a, &wb->apps) if (a->type == AMTYPE_APPWINDOW && !a->gone && a->w == w) { w_send(wb, a, l, n, x - w->LeftEdge, y - w->TopEdge); break; } ReleaseSemaphore(&wb->sem); return;
    }
    hit = w_at(wb, to, x - w->LeftEdge, y - w->TopEdge); for (k = 0; k < n; k++) if (l[k] == hit) hit = NULL;
    if (hit && hit->app) { w_send(wb, hit->app, l, n, 0, 0); return; }
    if (hit && holds(hit)) {
        if (hit->type == WBDISK && l[0]->type == WBDISK) { w_diskcopy(wb, l[0], hit); return; }
        if (w_nodisk(hit)) { w_say(wb, w_text(wb, 14)); return; }
        if (hit->type == WBDISK) { char b[44]; w_print(b, 44, "%s:", hit->name); t = Lock(b, ACCESS_READ); } else { BPTR old = CurrentDir(w_home(hit)); t = Lock(hit->name, ACCESS_READ); CurrentDir(old); }
        if (!t) { w_say(wb, w_text(wb, 14)); return; }
        for (k = 0; k < n; k++) w_into(wb, l[k], t, NULL); UnLock(t); w_menustate(wb); return;
    }
    if (!(p = AllocVec(n * sizeof(*p), MEMF_PUBLIC))) return;
    for (k = 0; k < n; k++) { struct Rectangle q; i = l[k]; o = org(i->in); q = org(to); p[k].x = o.MinX + i->x - i->in->ox + dx - q.MinX + to->ox; p[k].y = o.MinY + i->y - i->in->oy + dy - q.MinY + to->oy; }
    for (k = 0; k < n; k++) {
        LONG ox, oy; struct Put *at = to->view > V_ICON ? NULL : &p[k]; i = l[k]; if (i->in == to && !at) continue; if (!to->lock && i->bare) { w_say(wb, w_text(wb, 169)); continue; }
        if (i->in == to) { ox = i->x; oy = i->y; i->x = p[k].x; i->y = p[k].y; Remove((struct Node *)i); AddHead((struct List *)&to->icons, (struct Node *)i); w_patch(wb, to, i, ox, oy); w_patch(wb, to, i, i->x, i->y); }
        else if (!to->lock) out(wb, i, at);
        else if (i->lock && SameLock(i->lock, to->lock) == LOCK_SAME) back(wb, i, at);
        else if ((i = w_into(wb, i, to->lock, at))) w_select(wb, to, i, TRUE);
    }
    w_extent(to); w_scrollbars(wb, to); w_menustate(wb); FreeVec(p);
}
/* the button is up, or something came between */
void w_dragend(W, BOOL drp)
{
    struct Drag *g = wb->drag; WORD x, y; wb->grab = NULL; if (!g) return;
    w_dragshow(wb, FALSE); wb->drag = NULL; if (g->bm) { WaitBlit(); FreeBitMap(g->bm); } x = g->mx; y = g->my; if (drp) drop(wb, g->l, g->n, x, y); FreeVec(g->l); FreeVec(g);
}
