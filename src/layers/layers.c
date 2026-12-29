/* SPDX-License-Identifier: MPL-2.0 */
/* layers.library: overlapping layers in one bitmap.
 *
 * A layer owns a list of ClipRects that cover its bounds: visible ones, and hidden ones (obscured set) that have a bitmap of their own when the layer keeps
 * its contents (smart, super). Everything that changes the arrangement goes through change(): it first builds the new lists of all layers concerned and
 * takes all the memory needed, and only then touches the picture. If memory runs out nothing has happened.
 *
 * With a clip region or between BeginUpdate and EndUpdate the ClipRect list is a cut-out; the whole list waits in Undamaged meanwhile. */
#define __NOLIBBASE__
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/libraries.h>
#include <exec/execbase.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/clip.h>
#include <graphics/layers.h>
#include <graphics/regions.h>
#include <graphics/rastport.h>
#include <utility/hooks.h>

struct Base { struct Library lib; struct ExecBase *sys; struct GfxBase *gfx; };
register struct Base *b __asm("a4");
#define EXEC_BASE_NAME b->sys
#define GRAPHICS_BASE_NAME b->gfx
#include <proto/exec.h>
#include <proto/graphics.h>

#define R(r) __asm(#r)
typedef struct Layer Layer; typedef struct ClipRect CR; typedef struct Rectangle Rect; typedef struct Layer_Info Info;
#define CRSIZE 40		/* 3.1's had one more long than the present header says */
#define CACHE 100		/* free ClipRects that a Layer_Info keeps */
#define ncache PrivateReserve3
#define DAMAGED (LAYERREFRESH | LAYERIREFRESH | LAYERIREFRESH2)
#define STORES (LAYERSMART | LAYERSUPER)
extern void l_hook(struct Hook *, APTR, APTR); extern const char l_gfxname[];

/* graphics.library works through gb_LayersBase, and opening it while that is empty starts this library: so we go in there before anything else, and open it later, in gfx() */
struct Library *l_init(register struct Base *base R(d0), register struct ExecBase *sys R(a6))
{
    struct Base *was = b; struct GfxBase *g;
    b = base; base->sys = sys; base->lib.lib_Revision = 100;
    Forbid(); if ((g = (struct GfxBase *)FindName(&sys->LibList, (STRPTR)l_gfxname)) && !g->gb_LayersBase) g->gb_LayersBase = (ULONG *)base; Permit();
    b = was; return &base->lib;
}
static BOOL gfx(void) { if (!b->gfx) b->gfx = (struct GfxBase *)OpenLibrary((STRPTR)l_gfxname, 39); return b->gfx != NULL; }

/* ---- rectangles ---- */
static BOOL cross(const Rect *p, const Rect *q, Rect *r)
{
    r->MinX = p->MinX > q->MinX ? p->MinX : q->MinX; r->MaxX = p->MaxX < q->MaxX ? p->MaxX : q->MaxX; if (r->MinX > r->MaxX) return FALSE;
    r->MinY = p->MinY > q->MinY ? p->MinY : q->MinY; r->MaxY = p->MaxY < q->MaxY ? p->MaxY : q->MaxY; return r->MinY <= r->MaxY;
}
static void shift(Rect *r, WORD dx, WORD dy) { r->MinX += dx; r->MaxX += dx; r->MinY += dy; r->MaxY += dy; }
static BOOL same(const Rect *p, const Rect *q) { return ((ULONG *)p)[0] == ((ULONG *)q)[0] && ((ULONG *)p)[1] == ((ULONG *)q)[1]; }
static void extent(struct BitMap *bm, Rect *r) { r->MinX = r->MinY = 0; r->MaxX = GetBitMapAttr(bm, BMA_WIDTH) - 1; r->MaxY = bm->Rows - 1; }

/* ---- ClipRects ---- */
static CR *newcr(Info *li, const Rect *r)
{
    CR *c; ULONG *p; WORD i;
    Forbid(); if ((c = li->FreeClipRects)) { li->FreeClipRects = c->Next; li->ncache--; } Permit();
    if (!c && !(c = AllocMem(CRSIZE, MEMF_PUBLIC))) return NULL;
    for (p = (ULONG *)c, i = CRSIZE / 4; i--; ) *p++ = 0;
    if (r) c->bounds = *r; return c;
}
static void freecr(Info *li, CR *c)
{
    if (c->BitMap) { FreeBitMap(c->BitMap); c->BitMap = NULL; }
    Forbid(); if (li->Flags & NEWLAYERINFO_CALLED && li->ncache < CACHE) { c->Next = li->FreeClipRects; li->FreeClipRects = c; li->ncache++; c = NULL; } Permit();
    if (c) FreeMem(c, CRSIZE);
}
static void freelist(Info *li, CR *c) { CR *n; for (; c; c = n) { n = c->Next; freecr(li, c); } }
static void settle(CR *c) { for (; c; c = c->Next) if (c->BitMap) { WaitBlit(); return; } }	/* before stores are freed */

/* takes what cover hides out of the list; *hidden (if asked for) gets those parts. FALSE: no memory, the list is still a proper list */
static BOOL cut(Info *li, CR **list, const Rect *cover, CR **hidden, APTR by)
{
    CR *c, *n, **p = list; Rect x, r; WORD i;
    while ((c = *p)) {
        if (!cross(&c->bounds, cover, &x)) { p = &c->Next; continue; }
        *p = c->Next;
        for (i = 0; i < 4; i++) {
            r = c->bounds;
            if (i == 0) r.MaxY = x.MinY - 1; else if (i == 1) r.MinY = x.MaxY + 1; else { r.MinY = x.MinY; r.MaxY = x.MaxY; if (i == 2) r.MaxX = x.MinX - 1; else r.MinX = x.MaxX + 1; }
            if (r.MinX > r.MaxX || r.MinY > r.MaxY) continue;
            if (!(n = newcr(li, &r))) { freecr(li, c); return FALSE; }
            n->obscured = c->obscured; n->Next = *p; *p = n; p = &n->Next;
        }
        if (hidden) { c->bounds = x; c->obscured = (LONG)by; c->Next = *hidden; *hidden = c; } else freecr(li, c);
    }
    return TRUE;
}
/* neighbours that make one rectangle become one */
static void join(Info *li, CR *list)
{
    CR *c, *d, **p; BOOL again;
    for (c = list; c; c = c->Next) do {
        again = FALSE;
        for (p = &list; (d = *p); p = &d->Next) if (d != c && d != list && d->obscured == c->obscured) {
            Rect *r = &c->bounds, *q = &d->bounds;
            if (r->MinX == q->MinX && r->MaxX == q->MaxX && (r->MaxY + 1 == q->MinY || q->MaxY + 1 == r->MinY)) { if (q->MinY < r->MinY) r->MinY = q->MinY; else r->MaxY = q->MaxY; }
            else if (r->MinY == q->MinY && r->MaxY == q->MaxY && (r->MaxX + 1 == q->MinX || q->MaxX + 1 == r->MinX)) { if (q->MinX < r->MinX) r->MinX = q->MinX; else r->MaxX = q->MaxX; }
            else continue;
            *p = d->Next; freecr(li, d); again = TRUE; break;
        }
    } while (again);
}
static struct BitMap *store(Layer *l, const Rect *r)
{
    struct BitMap *bm = l->rp->BitMap; return AllocBitMap((r->MinX & 15) + r->MaxX - r->MinX + 1, r->MaxY - r->MinY + 1, GetBitMapAttr(bm, BMA_DEPTH), 0, bm);
}

/* ---- pixels ---- */
/* the bitmap with the contents of c, and where the screen's 0,0 is in it */
static struct BitMap *where(Layer *l, CR *c, LONG *x, LONG *y)
{
    if (!c || !c->BitMap) { *x = *y = 0; return l->rp->BitMap; }
    *x = -(c->bounds.MinX & ~15); *y = -c->bounds.MinY; return c->BitMap;
}
static void blit(struct BitMap *s, LONG sx, LONG sy, struct BitMap *d, LONG dx, LONG dy, const Rect *r, UBYTE minterm)
{
    BltBitMap(s, r->MinX + sx, r->MinY + sy, d, r->MinX + dx, r->MinY + dy, r->MaxX - r->MinX + 1, r->MaxY - r->MinY + 1, minterm, 0xff, NULL);
}
/* r of the new place n comes from the old place o, which lies dx, dy before it */
static void bring(Layer *l, CR *o, CR *n, const Rect *r, WORD dx, WORD dy)
{
    LONG sx, sy, x, y; struct BitMap *s = where(l, o, &sx, &sy), *d = where(l, n, &x, &y); blit(s, sx - dx, sy - dy, d, x, y, r, 0xC0);
}
/* r (on the screen, or in the store of c) through a backfill hook; ox, oy: what the layer calls the screen's 0,0 */
static void fill(Layer *l, struct RastPort *rp, struct Hook *h, CR *c, const Rect *r, LONG ox, LONG oy)
{
    LONG x, y; struct BitMap *bm; struct RastPort t; struct { Layer *layer; Rect r; LONG x, y; } m;
    if (h == LAYERS_NOBACKFILL) return;
    if (c && c->BitMap) bm = where(l, c, &x, &y); else { bm = rp->BitMap; x = y = 0; }
    if (h == LAYERS_BACKFILL) { blit(bm, x, y, bm, x, y, r, 0); return; }
    m.layer = l; m.r = *r; shift(&m.r, x, y); m.x = r->MinX + ox; m.y = r->MinY + oy;
    t = *rp; t.Layer = NULL; t.BitMap = bm; l_hook(h, &t, &m);
}
/* between a super bitmap and the layer's parts; only: this rectangle of the screen */
static void super(Layer *l, CR *list, const Rect *only, BOOL out)
{
    Rect e, r; LONG x, y; WORD dx = l->Scroll_X - l->bounds.MinX, dy = l->Scroll_Y - l->bounds.MinY; struct BitMap *bm;
    if (!l->SuperBitMap) return;
    extent(l->SuperBitMap, &e); shift(&e, -dx, -dy); if (only && !cross(&e, only, &e)) return;
    for (; list; list = list->Next) if ((!list->obscured || list->BitMap) && cross(&list->bounds, &e, &r)) {
        bm = where(l, list, &x, &y); if (out) blit(bm, x, y, l->SuperBitMap, dx, dy, &r, 0xC0); else blit(l->SuperBitMap, dx, dy, bm, x, y, &r, 0xC0);
    }
}
/* the parts of the super bitmap that are not in the window: graphics.library draws into them too */
static void superrects(Layer *l)
{
    Info *li = l->LayerInfo; Rect e, w;
    if (!l->SuperBitMap) return;
    freelist(li, l->SuperClipRect); freelist(li, l->SuperSaveClipRects); extent(l->SuperBitMap, &e); w = l->bounds; shift(&w, l->Scroll_X - l->bounds.MinX, l->Scroll_Y - l->bounds.MinY);
    if ((l->SuperClipRect = newcr(li, &e))) cut(li, &l->SuperClipRect, &w, NULL, NULL);
    if ((l->SuperSaveClipRects = newcr(li, &w))) l->SuperSaveClipRects->obscured = (LONG)l;
}

/* ---- the cut-out for a clip region and for an update ---- */
static CR *within(Info *li, CR *list, struct Region *g, Layer *l, BOOL *ok)
{
    CR *c, *n, *out = NULL, **p = &out; struct RegionRectangle *q; Rect a, r;
    for (c = list; c; c = c->Next) for (q = g->RegionRectangle; q; q = q->Next) {
        a = q->bounds; shift(&a, g->bounds.MinX + l->bounds.MinX, g->bounds.MinY + l->bounds.MinY); if (!cross(&a, &c->bounds, &r)) continue;
        if (!(n = newcr(li, &r))) { *ok = FALSE; return out; }
        n->obscured = c->obscured; n->vlink = c->vlink ? c->vlink : c; *p = n; p = &n->Next;
    }
    return out;
}
static BOOL clip(Layer *l)
{
    Info *li = l->LayerInfo; CR *c, *n, **p; BOOL ok = TRUE, upd = l->Flags & LAYERUPDATING;
    if (l->Undamaged || (!upd && !l->ClipRegion)) return TRUE;
    for (c = l->ClipRect; c; c = c->Next) c->vlink = NULL;
    c = within(li, l->ClipRect, upd ? l->DamageList : l->ClipRegion, l, &ok);
    if (ok && upd && l->ClipRegion) { n = within(li, c, l->ClipRegion, l, &ok); freelist(li, c); c = n; }
    for (p = &c; ok && (n = *p); ) {
        if (!n->obscured) { p = &n->Next; continue; }
        if (!n->vlink->BitMap) { *p = n->Next; freecr(li, n); continue; }
        if (!(n->BitMap = store(l, &n->bounds))) { ok = FALSE; break; }
        bring(l, n->vlink, n, &n->bounds, 0, 0); p = &n->Next;
    }
    if (!ok) { settle(c); freelist(li, c); c = NULL; }
    l->Undamaged = l->ClipRect; l->ClipRect = c; return ok;
}
static void unclip(Layer *l)
{
    CR *c; if (!l->Undamaged) return;
    for (c = l->ClipRect; c; c = c->Next) if (c->BitMap) bring(l, c, c->vlink, &c->bounds, 0, 0);
    settle(l->ClipRect); freelist(l->LayerInfo, l->ClipRect); l->ClipRect = l->Undamaged; l->Undamaged = NULL;
}

/* ---- a new arrangement ---- */
/* the new list of k into OnScreen. The old one is ClipRect; d: how far the layer has moved. OffScreen: the parts that nothing old belongs to; vlink says in which new part */
static BOOL plan(Info *li, Layer *k, WORD dx, WORD dy, const Rect *screen, Layer *last)
{
    CR *vis, *hid = NULL, *n, *o, *w, **p; Layer *f; Rect r; BOOL late = FALSE;
    if (!(vis = newcr(li, &k->bounds))) return FALSE;
    k->OnScreen = vis;
    /* the layer that changes comes last: what the others hide keeps its shape, and so its store */
    for (f = li->top_layer; f != k; f = f->back) if (f == last && k->Flags & STORES) late = TRUE; else if (!cut(li, &k->OnScreen, &f->bounds, &hid, f)) goto bad;
    if (late && !cut(li, &k->OnScreen, &last->bounds, &hid, last)) goto bad;
    if (k->bounds.MinX < 0 || k->bounds.MinY < 0 || k->bounds.MaxX > screen->MaxX || k->bounds.MaxY > screen->MaxY) {	/* what is off the bitmap counts as covered */
        for (n = k->OnScreen, k->OnScreen = NULL; n; n = w) {
            w = n->Next; n->Next = NULL;
            if (!cross(&n->bounds, screen, &r)) { n->obscured = (LONG)k; n->Next = hid; hid = n; continue; }
            if (!same(&r, &n->bounds)) { o = newcr(li, &r); if (!o || !cut(li, &n, &r, NULL, NULL)) { if (o) freecr(li, o); freelist(li, n); freelist(li, w); goto bad; }
                while (n) { CR *x = n->Next; n->obscured = (LONG)k; n->Next = hid; hid = n; n = x; } n = o; }
            n->Next = k->OnScreen; k->OnScreen = n;
        }
    }
    join(li, k->OnScreen); join(li, hid);
    for (p = &k->OnScreen; *p; p = &(*p)->Next); *p = hid; hid = NULL;
    /* the same as before? */
    if (!dx && !dy) {
        for (o = k->ClipRect, n = k->OnScreen; o && n && same(&o->bounds, &n->bounds) && !o->obscured == !n->obscured; o = o->Next, n = n->Next);
        if (!o && !n) { for (o = k->ClipRect, n = k->OnScreen; o; o = o->Next, n = n->Next) o->obscured = n->obscured; freelist(li, k->OnScreen); k->OnScreen = NULL; return TRUE; }
    }
    for (n = k->OnScreen; n; n = n->Next) {
        if (n->obscured) {
            if (!(k->Flags & STORES)) continue;
            for (o = k->ClipRect; o; o = o->Next) if (o->BitMap && !((dx & 15))) { r = o->bounds; shift(&r, dx, dy); if (same(&r, &n->bounds)) break; }
            if (o) { n->BitMap = o->BitMap; n->vlink = o; continue; }
            if (!(n->BitMap = store(k, &n->bounds))) goto bad;
        }
        if (!(w = newcr(li, &n->bounds))) goto bad;
        for (o = k->ClipRect; o && w; o = o->Next) if (!o->obscured || o->BitMap) { r = o->bounds; shift(&r, dx, dy); if (!cut(li, &w, &r, NULL, NULL)) { freelist(li, w); goto bad; } }
        while (w) { o = w->Next; w->vlink = n; w->Next = k->OffScreen; k->OffScreen = w; w = o; }
    }
    return TRUE;
bad:
    freelist(li, hid); return FALSE;
}
static void forget(Info *li, Layer *k)
{
    CR *n; for (n = k->OnScreen; n; n = n->Next) if (n->vlink) n->BitMap = NULL;
    freelist(li, k->OnScreen); freelist(li, k->OffScreen); k->OnScreen = k->OffScreen = NULL;
}
/* The order and l->bounds are the new ones already; was: where l was, NULL for a new layer. gone: l has left the list. All layers are locked. */
static BOOL change(Info *li, Layer *l, const Rect *was, BOOL gone)
{
    Layer *k; CR *o, *n, *w, *moves = NULL, *ground = NULL, **p; Rect r, screen; WORD dx = 0, dy = 0; BOOL ok = TRUE, freed = FALSE, sized = FALSE;
    if (was && !gone) { dx = l->bounds.MinX - was->MinX; dy = l->bounds.MinY - was->MinY; sized = l->bounds.MaxX - was->MaxX != dx || l->bounds.MaxY - was->MaxY != dy; }
    extent(l->rp->BitMap, &screen);
    for (k = li->top_layer; k && ok; k = k->back) if (k == l || cross(&k->bounds, &l->bounds, &r) || (was && cross(&k->bounds, was, &r))) { unclip(k); ok = plan(li, k, k == l ? dx : 0, k == l ? dy : 0, &screen, l); }
    if (gone) unclip(l);
    if (ok && (dx || dy)) for (n = l->OnScreen; n && ok; n = n->Next) if (!n->obscured) for (o = l->ClipRect; o; o = o->Next) if (!o->obscured) {
        r = o->bounds; shift(&r, dx, dy); if (!cross(&r, &n->bounds, &r)) continue;
        if (!(w = newcr(li, &r))) { ok = FALSE; break; } w->Next = moves; moves = w;
    }
    if (ok && was && (gone || dx || dy || sized)) { if (!(ground = newcr(li, was))) ok = FALSE; for (k = li->top_layer; k && ok; k = k->back) ok = cut(li, &ground, &k->bounds, NULL, NULL); }
    if (!ok) { freelist(li, ground); freelist(li, moves); for (k = li->top_layer; k; k = k->back) forget(li, k); return FALSE; }	/* the caller puts order and bounds back and calls clipall() */

    if (gone || sized) { Rect now = l->bounds; l->bounds = *was; super(l, l->ClipRect, NULL, TRUE); l->bounds = now; }
    /* what goes into stores first, then what moves on the screen, then what comes out of stores */
    for (k = li->top_layer; k; k = k->back) for (n = k->OnScreen; n; n = n->Next) if (n->BitMap && !n->vlink) for (o = k->ClipRect; o; o = o->Next) if (!o->obscured || o->BitMap) {
        r = o->bounds; if (k == l) shift(&r, dx, dy); if (cross(&r, &n->bounds, &r)) bring(k, o, n, &r, k == l ? dx : 0, k == l ? dy : 0); }
    while (moves) {
        for (p = &moves; (n = *p); p = &n->Next) {	/* one that is not in the way of another */
            for (o = moves; o; o = o->Next) if (o != n) { r = o->bounds; shift(&r, -dx, -dy); if (cross(&r, &n->bounds, &r)) break; }
            if (!o) break;
        }
        if (!n) { p = &moves; n = moves; }
        bring(l, NULL, NULL, &n->bounds, dx, dy); *p = n->Next; freecr(li, n);
    }
    for (k = li->top_layer; k; k = k->back) for (n = k->OnScreen; n; n = n->Next) if (!n->obscured) for (o = k->ClipRect; o; o = o->Next) if (o->BitMap) {
        r = o->bounds; if (k == l) shift(&r, dx, dy); if (cross(&r, &n->bounds, &r)) bring(k, o, n, &r, k == l ? dx : 0, k == l ? dy : 0); }
    /* what is new */
    for (k = li->top_layer; k; k = k->back) {
        for (w = k->OffScreen, k->OffScreen = NULL; w; w = o) {
            o = w->Next; w->Next = NULL; fill(k, k->rp, k->BackFill, w->vlink, &w->bounds, k->Scroll_X - k->bounds.MinX, k->Scroll_Y - k->bounds.MinY); super(k, w->vlink, &w->bounds, FALSE);
            if ((was || k != l) && k->Flags & (LAYERSIMPLE | LAYERSMART)) { r = w->bounds; shift(&r, -k->bounds.MinX, -k->bounds.MinY); OrRectRegion(k->DamageList, &r); k->Flags |= DAMAGED; }
            freecr(li, w);
        }
        if (!k->OnScreen) continue;
        for (n = k->OnScreen; n; n = n->Next) if (n->vlink) { n->vlink->BitMap = NULL; n->vlink = NULL; }
        if (!freed) { WaitBlit(); freed = TRUE; }
        freelist(li, k->ClipRect); k->ClipRect = k->OnScreen; k->OnScreen = NULL;
    }
    /* the ground that has come out */
    for (n = ground; n; n = n->Next) if (cross(&n->bounds, &screen, &r)) fill(l, l->rp, li->BlankHook, NULL, &r, (gone ? l->Scroll_X : 0) - was->MinX, (gone ? l->Scroll_Y : 0) - was->MinY);
    freelist(li, ground);
    if (sized) superrects(l);
    return TRUE;
}
static void clipall(Info *li) { Layer *k; for (k = li->top_layer; k; k = k->back) clip(k); }

/* ---- locks ---- */
static void lock(Info *li)
{
    Layer *k; ObtainSemaphore(&li->Lock); li->LockLayersCount++; for (k = li->top_layer; k; k = k->back) ObtainSemaphore(&k->Lock);
}
static void unlock(Info *li)
{
    Layer *k; for (k = li->top_layer; k; k = k->back) ReleaseSemaphore(&k->Lock); li->LockLayersCount--; ReleaseSemaphore(&li->Lock);
}
void l_LockLayers(register Info *li R(a0)) { lock(li); }
void l_UnlockLayers(register Info *li R(a0)) { unlock(li); }

/* ---- Layer_Info ---- */
void l_InitLayers(register Info *li R(a0))
{
    UBYTE *p = (UBYTE *)li; WORD n = sizeof(Info); while (n--) *p++ = 0;
    InitSemaphore(&li->Lock); li->gs_Head.mlh_Head = (struct MinNode *)&li->gs_Head.mlh_Tail; li->gs_Head.mlh_TailPred = (struct MinNode *)&li->gs_Head.mlh_Head;
}
Info *l_NewLayerInfo(void) { Info *li = AllocMem(sizeof(Info), MEMF_PUBLIC); if (li) { l_InitLayers(li); li->Flags = NEWLAYERINFO_CALLED; } return li; }
LONG l_FattenLayerInfo(register Info *li R(a0)) { li->Flags |= NEWLAYERINFO_CALLED; return TRUE; }
void l_ThinLayerInfo(register Info *li R(a0)) { CR *c; Forbid(); li->Flags &= ~NEWLAYERINFO_CALLED; c = li->FreeClipRects; li->FreeClipRects = NULL; li->ncache = 0; Permit(); freelist(li, c); }
void l_DisposeLayerInfo(register Info *li R(a0)) { if (li) { l_ThinLayerInfo(li); FreeMem(li, sizeof(Info)); } }

/* ---- order ---- */
static void unlink(Info *li, Layer *l) { if (l->front) l->front->back = l->back; else li->top_layer = l->back; if (l->back) l->back->front = l->front; l->front = l->back = NULL; }
static void insert(Info *li, Layer *l, Layer *before)
{
    Layer *f; if (before) f = before->front; else for (f = li->top_layer; f && f->back; f = f->back);
    l->front = f; l->back = before; if (f) f->back = l; else li->top_layer = l; if (before) before->front = l;
}
/* The layer that l comes to lie in front of; l can be in the list. A backdrop layer goes up to the first of its kind and never down, another one goes behind all layers up to the next backdrop. */
static Layer *place(Info *li, Layer *l, BOOL front)
{
    Layer *k; BOOL drop = !!(l->Flags & LAYERBACKDROP);
    if (front != drop) return front ? li->top_layer : NULL;
    for (k = front || !l->rp->Layer ? li->top_layer : l->back; k && !(k->Flags & LAYERBACKDROP); k = k->back); return k;
}
static LONG order(Info *li, Layer *l, Layer *before)
{
    Layer *old = l->back; LONG ok; Rect was = l->bounds;
    if (before == l || before == old) return TRUE;
    unlink(li, l); insert(li, l, before);
    if (!(ok = change(li, l, &was, FALSE))) { unlink(li, l); insert(li, l, old); } clipall(li); return ok;
}
static LONG raise(Layer *l, BOOL front) { Info *li = l->LayerInfo; LONG ok; lock(li); ok = order(li, l, place(li, l, front)); unlock(li); return ok; }
LONG l_UpfrontLayer(register Layer *l R(a1)) { return raise(l, TRUE); }
LONG l_BehindLayer(register Layer *l R(a1)) { return raise(l, FALSE); }
LONG l_MoveLayerInFrontOf(register Layer *l R(a0), register Layer *t R(a1)) { Info *li = l->LayerInfo; LONG ok; lock(li); ok = order(li, l, t); unlock(li); return ok; }

/* ---- layers come, go and move ---- */
static void dispose(Info *li, Layer *l)
{
    settle(l->ClipRect); freelist(li, l->ClipRect); freelist(li, l->SuperClipRect); freelist(li, l->SuperSaveClipRects);
    if (l->DamageList) DisposeRegion(l->DamageList); if (l->rp) FreeMem(l->rp, sizeof(struct RastPort)); FreeMem(l, sizeof(Layer));
}
static Layer *create(Info *li, struct BitMap *bm, LONG x0, LONG y0, LONG x1, LONG y1, LONG flags, struct Hook *h, struct BitMap *sup, BOOL front)
{
    Layer *l; WORD i; BOOL ok = FALSE;
    if (!gfx() || x1 < x0 || y1 < y0 || (flags & LAYERSUPER && !sup) || !(l = AllocMem(sizeof(Layer), MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
    l->rp = AllocMem(sizeof(struct RastPort), MEMF_PUBLIC); l->DamageList = NewRegion(); if (!l->rp || !l->DamageList) { dispose(li, l); return NULL; }
    InitRastPort(l->rp); l->rp->BitMap = bm; InitSemaphore(&l->Lock); l->LayerInfo = li; l->Flags = flags; l->BackFill = h; if (flags & LAYERSUPER) l->SuperBitMap = sup;
    l->bounds.MinX = x0; l->bounds.MinY = y0; l->bounds.MaxX = x1; l->bounds.MaxY = y1; l->Width = x1 - x0 + 1; l->Height = y1 - y0 + 1;
    lock(li); for (i = li->LockLayersCount; i--; ) ObtainSemaphore(&l->Lock);
    insert(li, l, place(li, l, front)); l->rp->Layer = l; if ((ok = change(li, l, NULL, FALSE))) superrects(l); else unlink(li, l);
    clipall(li); unlock(li); if (ok) return l; dispose(li, l); return NULL;
}
#define CREATE(name, front) Layer *name(register Info *li R(a0), register struct BitMap *bm R(a1), register LONG x0 R(d0), register LONG y0 R(d1), register LONG x1 R(d2), register LONG y1 R(d3), \
    register LONG flags R(d4), register struct Hook *h R(a3), register struct BitMap *sup R(a2)) { return create(li, bm, x0, y0, x1, y1, flags, h, sup, front); }
CREATE(l_CreateUpfrontHookLayer, TRUE)
CREATE(l_CreateBehindHookLayer, FALSE)

LONG l_DeleteLayer(register Layer *l R(a1))
{
    Info *li = l->LayerInfo; Layer *old; Rect was = l->bounds; LONG ok;
    lock(li); old = l->back; unlink(li, l);
    if (!(ok = change(li, l, &was, TRUE))) insert(li, l, old);
    clipall(li); unlock(li); if (ok) dispose(li, l); return ok;
}
static LONG resize(Layer *l, LONG dx, LONG dy, LONG dw, LONG dh)
{
    Info *li = l->LayerInfo; Rect was; LONG ok = FALSE;
    lock(li); was = l->bounds;
    if (was.MaxX + dw >= was.MinX && was.MaxY + dh >= was.MinY) {
        shift(&l->bounds, dx, dy); l->bounds.MaxX += dw; l->bounds.MaxY += dh;
        if (same(&was, &l->bounds)) ok = TRUE;
        else { if (!(ok = change(li, l, &was, FALSE))) l->bounds = was; clipall(li); }
        l->Width = l->bounds.MaxX - l->bounds.MinX + 1; l->Height = l->bounds.MaxY - l->bounds.MinY + 1;
    }
    unlock(li); return ok;
}
LONG l_MoveLayer(register Layer *l R(a1), register LONG dx R(d0), register LONG dy R(d1)) { return resize(l, dx, dy, 0, 0); }
LONG l_SizeLayer(register Layer *l R(a1), register LONG dw R(d0), register LONG dh R(d1)) { return resize(l, 0, 0, dw, dh); }
LONG l_MoveSizeLayer(register Layer *l R(a0), register LONG dx R(d0), register LONG dy R(d1), register LONG dw R(d2), register LONG dh R(d3)) { return resize(l, dx, dy, dw, dh); }

/* ---- inside one layer ---- */
void l_ScrollLayer(register Layer *l R(a1), register LONG dx R(d0), register LONG dy R(d1))
{
    ObtainSemaphore(&l->Lock);
    if (l->SuperBitMap) { unclip(l); super(l, l->ClipRect, NULL, TRUE); }
    l->Scroll_X += dx; l->Scroll_Y += dy;
    if (l->SuperBitMap) { super(l, l->ClipRect, NULL, FALSE); superrects(l); clip(l); }
    ReleaseSemaphore(&l->Lock);
}
LONG l_BeginUpdate(register Layer *l R(a0)) { ObtainSemaphore(&l->Lock); unclip(l); l->Flags |= LAYERUPDATING; return clip(l); }
void l_EndUpdate(register Layer *l R(a0), register UWORD done R(d0))
{
    unclip(l); l->Flags &= ~LAYERUPDATING; if (done) ClearRegion(l->DamageList); clip(l); ReleaseSemaphore(&l->Lock);
}
struct Region *l_InstallClipRegion(register Layer *l R(a0), register struct Region *g R(a1))
{
    struct Region *old; ObtainSemaphore(&l->Lock); unclip(l); old = l->ClipRegion; l->ClipRegion = g; clip(l); ReleaseSemaphore(&l->Lock); return old;
}
struct Hook *l_InstallLayerHook(register Layer *l R(a0), register struct Hook *h R(a1)) { struct Hook *old; ObtainSemaphore(&l->Lock); old = l->BackFill; l->BackFill = h; ReleaseSemaphore(&l->Lock); return old; }
struct Hook *l_InstallLayerInfoHook(register Info *li R(a0), register struct Hook *h R(a1)) { struct Hook *old; ObtainSemaphore(&li->Lock); old = li->BlankHook; li->BlankHook = h; ReleaseSemaphore(&li->Lock); return old; }
Layer *l_WhichLayer(register Info *li R(a0), register LONG x R(d0), register LONG y R(d1))
{
    Layer *k; for (k = li->top_layer; k; k = k->back) if ((WORD)x >= k->bounds.MinX && (WORD)x <= k->bounds.MaxX && (WORD)y >= k->bounds.MinY && (WORD)y <= k->bounds.MaxY) break; return k;
}
void l_SwapBits(register struct RastPort *rp R(a0), register CR *c R(a1))
{
    LONG x = -(c->bounds.MinX & ~15), y = -c->bounds.MinY; struct BitMap *bm = rp->BitMap; Rect e, r; if (!gfx()) return; extent(bm, &e);
    if (cross(&c->bounds, &e, &r)) { blit(bm, 0, 0, c->BitMap, x, y, &r, 0x60); blit(c->BitMap, x, y, bm, 0, 0, &r, 0x60); blit(bm, 0, 0, c->BitMap, x, y, &r, 0x60); }
}
/* for copying inside a layer by dx, dy: a part comes before the ones that it takes its contents from */
void l_SortLayerCR(register Layer *l R(a0), register WORD dx R(d0), register WORD dy R(d1))
{
    CR *left = l->ClipRect, *c, *q, **p, **best, *out = NULL, **end = &out; Rect r; LONG key, bk = 0; WORD sx = dx > 0 ? 1 : dx ? -1 : 0, sy = dy > 0 ? 1 : dy ? -1 : 0;
    while (left) {
        best = NULL;
        for (p = &left; (c = *p); p = &c->Next) {
            key = sx * c->bounds.MinX + sy * c->bounds.MinY; if (best && key >= bk) continue;
            for (q = left; q; q = q->Next) if (q != c) { r = q->bounds; shift(&r, dx, dy); if (cross(&r, &c->bounds, &r)) break; }
            if (!q) { best = p; bk = key; }
        }
        if (!best) best = &left; c = *best; *best = c->Next; c->Next = NULL; *end = c; end = &c->Next;
    }
    l->ClipRect = out;
}
/* graphics.library draws its filled rectangles through this one. rect is in the layer's coordinates and can be as large as it likes. */
static void hooked(struct Hook *h, struct RastPort *t, struct BitMap *bm, const Rect *r, LONG x, LONG y)
{
    struct { Layer *layer; Rect r; LONG x, y; } m;
    if (h == LAYERS_BACKFILL) { blit(bm, x, y, bm, x, y, r, 0); return; }
    m.layer = t->Layer; m.r = *r; shift(&m.r, x, y); m.x = r->MinX; m.y = r->MinY; t->BitMap = bm; l_hook(h, t, &m);
}
void l_DoHookClipRects(register struct Hook *h R(a0), register struct RastPort *rp R(a1), register const Rect *rect R(a2))
{
    Layer *l = rp->Layer; CR *c; Rect r; LONG x, y; WORD ox, oy; struct RastPort t; struct BitMap *bm;
    static const Rect all = { -32768, -32768, 32767, 32767 };
    if (h == LAYERS_NOBACKFILL || !gfx()) return; if (!rect) rect = &all;         /* none: the whole layer. Picasso96 fills new layers so */
    t = *rp; if (!l) { hooked(h, &t, rp->BitMap, rect, 0, 0); return; }
    ObtainSemaphore(&l->Lock); ox = l->Scroll_X - l->bounds.MinX; oy = l->Scroll_Y - l->bounds.MinY;
    for (c = l->ClipRect; c; c = c->Next) if (!c->obscured || c->BitMap) { r = c->bounds; shift(&r, ox, oy); if (cross(&r, rect, &r)) { bm = where(l, c, &x, &y); hooked(h, &t, bm, &r, x - ox, y - oy); } }
    if (l->SuperBitMap) for (c = l->SuperClipRect; c; c = c->Next) if (cross(&c->bounds, rect, &r)) hooked(h, &t, l->SuperBitMap, &r, 0, 0);
    ReleaseSemaphore(&l->Lock);
}
