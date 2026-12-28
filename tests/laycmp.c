/* SPDX-License-Identifier: MPL-2.0 */
/* laycmp rom|MODULE show [SCENE...]     scenes with layers in a bitmap of our own; prints what layers.library makes of them
 * laycmp MODULE rnd FROM TO [STEPS]     3.1's library from the ROM and the module do the same random work on two bitmaps; compares everything that a program can see
 * laycmp MODULE nomem FROM TO [STEPS]   ours on both sides, requests for memory fail one after the other
 * tests/laytest.py runs it. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <exec/execbase.h>
#include <graphics/gfx.h>
#include <graphics/clip.h>
#include <graphics/layers.h>
#include <graphics/regions.h>
#include <graphics/rastport.h>
#include <graphics/gfxmacros.h>
#include <utility/hooks.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/layers.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define R(r) __asm(#r)

struct GfxBase *GfxBase; struct Library *LayersBase;
#define W 160
#define H 100
#define D 3
#define NL 10
struct World { struct BitMap bm; UBYTE *mem; struct Layer_Info *li; struct Layer *l[NL]; struct BitMap *super[NL]; struct Region *clip[NL]; struct Library *lib; int side; };
static struct World wa, wb, *w; static int dump_hooks;

static struct Library *load(const char *file)
{
    BPTR seg = LoadSeg((STRPTR)file), s; if (!seg) return NULL;
    for (s = seg; s; s = *(BPTR *)BADDR(s)) { UWORD *p = (UWORD *)((ULONG *)BADDR(s) + 1), *e = p + (((ULONG *)BADDR(s))[-1] - 8) / 2;
        for (; p < e; p++) if (*p == 0x4afc && *(ULONG *)(p + 1) == (ULONG)p) { ULONG *t = (ULONG *)((struct Resident *)p)->rt_Init; return MakeLibrary((APTR)t[1], (APTR)t[2], (APTR)t[3], t[0], seg); } }
    return NULL;
}
/* graphics.library draws through this one too (DoHookClipRects, SortLayerCR) */
static void use(struct Library *l) { LayersBase = l; GfxBase->gb_LayersBase = (ULONG *)l; }
static void make(struct World *n, struct Library *lib)
{
    int i; memset(n, 0, sizeof(*n)); InitBitMap(&n->bm, D, W, H); n->mem = AllocMem(RASSIZE(W, H) * D, MEMF_CHIP | MEMF_CLEAR); for (i = 0; i < D; i++) n->bm.Planes[i] = n->mem + i * RASSIZE(W, H);
    n->lib = lib; n->side = n == &wb; LayersBase = lib; n->li = NewLayerInfo(); w = n;
}
static void drop(struct World *n)
{
    int i; w = n; LayersBase = n->lib;
    for (i = 0; i < NL; i++) if (n->l[i]) { InstallClipRegion(n->l[i], NULL); DeleteLayer(0, n->l[i]); }
    for (i = 0; i < NL; i++) { if (n->super[i]) { WaitBlit(); FreeBitMap(n->super[i]); } if (n->clip[i]) DisposeRegion(n->clip[i]); }
    DisposeLayerInfo(n->li); WaitBlit(); FreeMem(n->mem, RASSIZE(W, H) * D); memset(n, 0, sizeof(*n));
}
static int id(APTR l) { int i; if (!l) return -1; for (i = 0; i < NL; i++) if (w->l[i] == l) return i; return 99; }
static int px(struct BitMap *b, int x, int y) { int c = 0, i; if (x < 0 || y < 0 || x >= b->BytesPerRow * 8 || y >= b->Rows) return -2; for (i = 0; i < b->Depth && i < D; i++) if (b->Planes[i][y * b->BytesPerRow + (x >> 3)] & 0x80 >> (x & 7)) c |= 1 << i; return c; }

/* ---- scenes ---- */
static void rects(const char *s, struct ClipRect *c)
{
    int n = 0; if (!c) return; printf("   %s:", s);
    for (; c && n < 40; c = c->Next, n++) {
        printf(" %s[%d,%d %d,%d", c->obscured ? "hidden" : "", c->bounds.MinX, c->bounds.MinY, c->bounds.MaxX, c->bounds.MaxY);
        if (c->obscured) printf(" by %d", id((APTR)c->obscured)); if (c->BitMap) printf(" store %dx%dx%d", c->BitMap->BytesPerRow * 8, c->BitMap->Rows, c->BitMap->Depth); printf("]");
    }
    printf("%s\n", n == 40 ? " ..." : "");
}
static void region(const char *s, struct Region *r)
{
    struct RegionRectangle *q; if (!r) return; printf("   %s:", s); if (r->RegionRectangle) printf(" (%d,%d %d,%d)", r->bounds.MinX, r->bounds.MinY, r->bounds.MaxX, r->bounds.MaxY);
    for (q = r->RegionRectangle; q; q = q->Next) printf(" %d,%d %d,%d;", q->bounds.MinX, q->bounds.MinY, q->bounds.MaxX, q->bounds.MaxY); printf("\n");
}
static void look(const char *s)
{
    struct Layer *l; printf("- %s\n", s);
    printf("  info: flags %x count %d sem %d top %d\n", w->li->Flags, w->li->LockLayersCount, w->li->Lock.ss_NestCount, id(w->li->top_layer));
    for (l = w->li->top_layer; l; l = l->back) {
        printf("  layer %d: %d,%d %d,%d flags %x prio %d scroll %d,%d size %d,%d front %d back %d info %d bitmap %d rp %d sem %d,%d\n", id(l), l->bounds.MinX, l->bounds.MinY, l->bounds.MaxX, l->bounds.MaxY, l->Flags, l->priority, l->Scroll_X, l->Scroll_Y, l->Width, l->Height,
            id(l->front), id(l->back), l->LayerInfo == w->li, l->rp->BitMap == &w->bm, l->rp->Layer == l, l->Lock.ss_NestCount, l->Lock.ss_QueueCount);
        rects("rects", l->ClipRect); rects("super", l->SuperClipRect); rects("saved", l->SuperSaveClipRects); rects("_cliprects", l->Undamaged); rects("cr", l->OnScreen); rects("cr2", l->OffScreen); rects("crnew", l->Backup); region("damage", l->DamageList); region("clip", l->ClipRegion);
    }
    fflush(stdout);
}
static void picture(void) { int x, y; for (y = 0; y < H; y += 5) { printf("   "); for (x = 0; x < W; x += 4) { int c = px(&w->bm, x, y); putchar(c ? '0' + c : '.'); } printf("\n"); } fflush(stdout); }
static LONG hookf(register struct Hook *h R(a0), register struct RastPort *rp R(a2), register ULONG *m R(a1))
{
    struct Rectangle *r = (struct Rectangle *)(m + 1);
    if (dump_hooks) printf("   hook %ld: layer %d rp layer %d bitmap %d rect %d,%d %d,%d offset %ld,%ld\n", (LONG)h->h_Data, id((APTR)m[0]), rp->Layer ? id(rp->Layer) : -1, rp->BitMap == &w->bm, r->MinX, r->MinY, r->MaxX, r->MaxY, ((LONG *)m)[3], ((LONG *)m)[4]);
    { struct RastPort t = *rp; t.Layer = NULL; SetAPen(&t, (LONG)h->h_Data); SetDrMd(&t, JAM1); RectFill(&t, r->MinX, r->MinY, r->MaxX, r->MaxY); } return 0;
}
static struct Hook h5 = { { 0 }, (APTR)hookf, 0, (APTR)5 }, h6 = { { 0 }, (APTR)hookf, 0, (APTR)6 };
static struct BitMap *newsuper(int i, int sw, int sh) { struct RastPort r; struct BitMap *b = AllocBitMap(sw, sh, D, BMF_CLEAR, NULL); InitRastPort(&r); r.BitMap = b; SetAPen(&r, 6); RectFill(&r, 0, 0, sw - 1, sh - 1); SetAPen(&r, 1); RectFill(&r, 10, 10, sw / 2, sh / 2); WaitBlit(); return w->super[i] = b; }
static void up(int i, int x0, int y0, int x1, int y1, LONG f) { struct Layer *l = CreateUpfrontLayer(w->li, &w->bm, x0, y0, x1, y1, f, f & LAYERSUPER ? newsuper(i, 100, 60) : NULL); w->l[i] = l; if (!l) printf("  layer %d: none\n", i); }
static void behind(int i, int x0, int y0, int x1, int y1, LONG f) { struct Layer *l = CreateBehindLayer(w->li, &w->bm, x0, y0, x1, y1, f, f & LAYERSUPER ? newsuper(i, 100, 60) : NULL); w->l[i] = l; if (!l) printf("  layer %d: none\n", i); }
static void paint(int i, int c) { struct RastPort *r = w->l[i]->rp; SetAPen(r, c); SetDrMd(r, JAM1); RectFill(r, 0, 0, w->l[i]->bounds.MaxX - w->l[i]->bounds.MinX, w->l[i]->bounds.MaxY - w->l[i]->bounds.MinY); WaitBlit(); }
static void three(LONG f) { up(0, 10, 10, 79, 59, f); up(1, 40, 30, 119, 79, f); up(2, 60, 5, 99, 44, f); paint(0, 1); paint(1, 2); paint(2, 3); }
static void rv(const char *s, LONG r) { printf("%s -> %ld\n", s, r); }
#define SCENE(n) if (all || want(c, v, n)) { printf("== %s\n", n); make(&wa, lib);
#define END drop(&wa); if (all) Delay(1); fflush(stdout); }
static BOOL want(int c, char **v, const char *n) { int i; for (i = 3; i < c; i++) if (!strcmp(v[i], n)) return TRUE; return FALSE; }
static void show(int c, char **v, struct Library *lib)
{
    BOOL all = c < 4; static const LONG kinds[] = { LAYERSIMPLE, LAYERSMART, LAYERSUPER | LAYERSMART }; int k, i; static struct Rectangle ra = { 5, 5, 40, 20 }, rb_ = { 30, 15, 60, 45 }; struct Region *rg, *old; struct Layer_Info li;
    SCENE("one") look("empty"); up(0, 10, 10, 79, 59, LAYERSIMPLE); look("one"); rv("upfront", UpfrontLayer(0, w->l[0])); rv("behind", BehindLayer(0, w->l[0])); rv("in front of itself", MoveLayerInFrontOf(w->l[0], w->l[0])); look("the same"); END
    for (k = 0; k < 3; k++) { static const char *n[] = { "simple", "smart", "super" };
        SCENE(n[k]) three(kinds[k]); look("three"); picture(); rv("behind 2", BehindLayer(0, w->l[2])); look("2 behind"); picture(); rv("upfront 0", UpfrontLayer(0, w->l[0])); look("0 upfront"); picture(); rv("0 in front of 1", MoveLayerInFrontOf(w->l[0], w->l[1])); rv("2 in front of 1", MoveLayerInFrontOf(w->l[2], w->l[1])); look("moved in front"); picture();
            rv("delete 1", DeleteLayer(0, w->l[1])); w->l[1] = NULL; look("without 1"); picture(); END }
    for (k = 0; k < 3; k++) { static const char *n[] = { "movesimple", "movesmart", "movesuper" };
        SCENE(n[k]) three(kinds[k]); rv("move 1 by 10,-8", MoveLayer(0, w->l[1], 10, -8)); look("moved"); picture(); rv("move 2 by -20,3", MoveLayer(0, w->l[2], -20, 3)); look("moved"); picture(); rv("move 0 by 0,0", MoveLayer(0, w->l[0], 0, 0)); rv("size 1 by 5,6", SizeLayer(0, w->l[1], 5, 6)); look("sized"); picture(); rv("size 1 by -20,-30", SizeLayer(0, w->l[1], -20, -30)); look("sized"); picture(); rv("move and size 0", MoveSizeLayer(w->l[0], 3, 4, -5, 6)); look("both"); picture(); END }
    for (k = 0; k < 3; k++) { static const char *n[] = { "scrollsimple", "scrollsmart", "scrollsuper" };
        SCENE(n[k]) three(kinds[k]); ScrollLayer(0, w->l[1], 7, 5); look("scrolled 1 by 7,5"); picture(); paint(1, 4); look("painted"); picture(); ScrollLayer(0, w->l[1], -3, -2); look("scrolled back a little"); picture(); END }
    SCENE("backdrop") up(0, 0, 0, 159, 99, LAYERSMART | LAYERBACKDROP); behind(1, 10, 10, 50, 50, LAYERSMART); look("behind a backdrop"); up(2, 20, 20, 60, 60, LAYERSMART); behind(3, 5, 5, 30, 30, LAYERSMART | LAYERBACKDROP); look("four"); rv("upfront 0", UpfrontLayer(0, w->l[0])); rv("behind 2", BehindLayer(0, w->l[2])); look("order"); rv("move the backdrop", MoveLayer(0, w->l[3], 1, 1)); rv("size the backdrop", SizeLayer(0, w->l[3], 1, 1)); rv("2 in front of 0", MoveLayerInFrontOf(w->l[2], w->l[0])); rv("0 in front of 2", MoveLayerInFrontOf(w->l[0], w->l[2])); look("order"); END
    SCENE("update") three(LAYERSIMPLE); rv("upfront 0", UpfrontLayer(0, w->l[0])); look("damage"); rv("begin", BeginUpdate(w->l[0])); look("updating"); paint(0, 5); picture(); EndUpdate(w->l[0], FALSE); look("ended, not all"); rv("begin", BeginUpdate(w->l[0])); EndUpdate(w->l[0], TRUE); look("ended"); rv("begin, no damage", BeginUpdate(w->l[0])); look("updating"); paint(0, 6); picture(); EndUpdate(w->l[0], TRUE); look("ended"); paint(0, 7); picture(); END
    for (k = 0; k < 3; k++) { static const char *n[] = { "clipsimple", "clipsmart", "clipsuper" };
        SCENE(n[k]) three(kinds[k]); rg = w->clip[0] = NewRegion(); OrRectRegion(rg, &ra); OrRectRegion(rg, &rb_); old = InstallClipRegion(w->l[1], rg); printf("  old %d\n", old != NULL); look("clipped"); paint(1, 5); picture(); rv("upfront 1", UpfrontLayer(0, w->l[1])); look("upfront"); paint(1, 6); picture(); rv("move 1", MoveLayer(0, w->l[1], 5, 5)); look("moved"); picture();
            rv("begin", BeginUpdate(w->l[1])); look("updating"); EndUpdate(w->l[1], TRUE); old = InstallClipRegion(w->l[1], NULL); printf("  the same back %d\n", old == rg); look("free again"); paint(1, 7); picture(); rg = NewRegion(); old = InstallClipRegion(w->l[1], rg); look("nothing"); paint(1, 1); picture(); InstallClipRegion(w->l[1], NULL); DisposeRegion(rg); END }
    SCENE("hooks") dump_hooks = 1; w->l[0] = CreateUpfrontHookLayer(w->li, &w->bm, 10, 10, 79, 59, LAYERSMART, &h5, NULL); look("5"); w->l[1] = CreateUpfrontHookLayer(w->li, &w->bm, 40, 30, 119, 79, LAYERSIMPLE, LAYERS_NOBACKFILL, NULL); picture(); w->l[2] = CreateBehindHookLayer(w->li, &w->bm, 5, 5, 100, 70, LAYERSIMPLE, &h6, NULL); look("6 behind"); picture(); printf("info hook was %d\n", InstallLayerInfoHook(w->li, &h6) == LAYERS_BACKFILL); printf("move 0\n"); MoveLayer(0, w->l[0], 40, 5); picture(); printf("scroll 0\n"); ScrollLayer(0, w->l[0], 5, 5); picture(); printf("size 2\n"); SizeLayer(0, w->l[2], -10, 9); picture(); look("now");
        printf("old hook %d\n", InstallLayerHook(w->l[0], &h6) == &h5); printf("DoHookClipRects\n"); { static struct Rectangle q = { 3, 3, 90, 25 }; DoHookClipRects(&h5, w->l[2]->rp, &q); picture(); DoHookClipRects(LAYERS_BACKFILL, w->l[2]->rp, &q); picture(); DoHookClipRects(LAYERS_NOBACKFILL, w->l[2]->rp, &q); }
        printf("delete 0\n"); DeleteLayer(0, w->l[0]); w->l[0] = NULL; picture(); printf("upfront 2\n"); UpfrontLayer(0, w->l[2]); picture(); InstallLayerInfoHook(w->li, LAYERS_NOBACKFILL); printf("delete 2\n"); DeleteLayer(0, w->l[2]); w->l[2] = NULL; picture(); dump_hooks = 0; END
    SCENE("edges") up(4, 50, 50, 50, 50, LAYERSMART); up(5, 0, 0, 159, 99, LAYERSIMPLE); look("created"); up(6, 20, 20, 60, 60, LAYERSMART); rv("size to 1", SizeLayer(0, w->l[6], -40, 0)); look("sized"); for (i = 0; i < NL; i++) if (w->l[i]) printf(" which %d: %d\n", i, id(WhichLayer(w->li, w->l[i]->bounds.MinX, w->l[i]->bounds.MinY))); printf(" which 159,99: %d 160,99: %d -1,5: %d\n", id(WhichLayer(w->li, 159, 99)), id(WhichLayer(w->li, 160, 99)), id(WhichLayer(w->li, -1, 5))); END
    SCENE("onlysuper") three(LAYERSUPER); look("three"); picture(); rv("upfront 0", UpfrontLayer(0, w->l[0])); look("0 upfront"); picture(); ScrollLayer(0, w->l[1], 7, 5); look("scrolled"); picture(); rv("size 1 by 5,6", SizeLayer(0, w->l[1], 5, 6)); rv("move 1", MoveLayer(0, w->l[1], 3, 3)); look("sized, moved"); picture(); rv("delete 0", DeleteLayer(0, w->l[0])); w->l[0] = NULL; look("without 0"); picture(); END
    SCENE("damagescroll") three(LAYERSIMPLE); ScrollLayer(0, w->l[0], 7, 5); rv("upfront 0", UpfrontLayer(0, w->l[0])); look("damage"); BeginUpdate(w->l[0]); look("updating"); paint(0, 5); picture(); ScrollLayer(0, w->l[0], 2, 1); look("scrolled meanwhile"); EndUpdate(w->l[0], TRUE); rg = w->clip[0] = NewRegion(); OrRectRegion(rg, &ra); InstallClipRegion(w->l[0], rg); look("clip and scroll"); ScrollLayer(0, w->l[0], 3, 3); look("scrolled with clip"); END
    SCENE("smartupdate") three(LAYERSMART); rv("begin", BeginUpdate(w->l[1])); look("no damage"); EndUpdate(w->l[1], TRUE); OrRectRegion(w->l[1]->DamageList, &rb_); rv("begin", BeginUpdate(w->l[1])); look("damage of ours"); paint(1, 5); picture(); EndUpdate(w->l[1], TRUE); look("ended"); BehindLayer(0, w->l[2]); picture(); END
    SCENE("infohook") dump_hooks = 1; InstallLayerInfoHook(w->li, &h6); up(0, 10, 10, 79, 59, LAYERSMART); up(1, 40, 30, 119, 79, LAYERSIMPLE); printf("move 0\n"); MoveLayer(0, w->l[0], 9, 7); printf("size 1\n"); SizeLayer(0, w->l[1], -9, -9); w->l[1]->Scroll_X = 3; printf("both 1\n"); MoveSizeLayer(w->l[1], 5, 5, -9, -9); printf("behind 1\n"); BehindLayer(0, w->l[1]); printf("delete 1\n"); DeleteLayer(0, w->l[1]); w->l[1] = NULL; dump_hooks = 0; END
    SCENE("hiddenhook") dump_hooks = 1; up(0, 10, 10, 79, 59, LAYERSMART); printf("behind it\n"); w->l[1] = CreateBehindHookLayer(w->li, &w->bm, 35, 33, 60, 50, LAYERSMART, &h5, NULL); printf("size\n"); SizeLayer(0, w->l[1], 30, 5); { static struct Rectangle q = { 3, 3, 90, 25 }; printf("DoHookClipRects\n"); DoHookClipRects(&h6, w->l[1]->rp, &q); w->l[1]->Scroll_X = 4; DoHookClipRects(&h6, w->l[1]->rp, &q); w->l[1]->Scroll_X = 0; { struct RastPort r; InitRastPort(&r); r.BitMap = &w->bm; printf("without a layer\n"); DoHookClipRects(&h6, &r, &q); } } printf("away\n"); DeleteLayer(0, w->l[0]); w->l[0] = NULL; picture(); dump_hooks = 0; END
    SCENE("superhook") up(0, 20, 10, 59, 39, LAYERSUPER); up(1, 40, 20, 79, 59, LAYERSMART); ScrollLayer(0, w->l[0], 5, 3); dump_hooks = 1; { static struct Rectangle q = { 3, 2, 90, 50 }, all = { -30000, -30000, 30000, 30000 }; DoHookClipRects(&h5, w->l[0]->rp, &q); WaitBlit(); for (i = 0; i < 100; i += 9) printf(" %d", px(w->super[0], i, 45)); for (i = 0; i < 100; i += 9) printf(" %d", px(w->super[0], i, 15)); printf("\neverything\n"); DoHookClipRects(&h6, w->l[0]->rp, &all); printf("backfill\n"); DoHookClipRects(LAYERS_BACKFILL, w->l[0]->rp, &q); WaitBlit(); for (i = 0; i < 100; i += 9) printf(" %d", px(w->super[0], i, 45)); printf("\nupdate\n"); { struct Rectangle z = { 5, 5, 60, 25 }; OrRectRegion(w->l[0]->DamageList, &z); } BeginUpdate(w->l[0]); DoHookClipRects(&h5, w->l[0]->rp, &q); EndUpdate(w->l[0], TRUE); } dump_hooks = 0; END
    SCENE("sync") three(LAYERSUPER); { struct RastPort r; InitRastPort(&r); r.BitMap = w->super[0]; printf("super before: %d %d %d\n", px(w->super[0], 5, 5), px(w->super[0], 55, 25), px(w->super[0], 80, 25)); SyncSBitMap(w->l[0]); WaitBlit(); printf("synced: %d %d %d\n", px(w->super[0], 5, 5), px(w->super[0], 55, 25), px(w->super[0], 80, 25)); SetAPen(&r, 4); RectFill(&r, 0, 0, 99, 59); CopySBitMap(w->l[0]); WaitBlit(); picture(); } UpfrontLayer(0, w->l[0]); picture(); SetAPen(w->l[1]->rp, 7); RectFill(w->l[1]->rp, 0, 0, 95, 55); WaitBlit(); picture(); for (i = 0; i < 100; i += 9) printf(" %d", px(w->super[1], i, 40)); printf("\n"); DeleteLayer(0, w->l[1]); w->l[1] = NULL; WaitBlit(); for (i = 0; i < 100; i += 9) printf(" %d", px(w->super[1], i, 40)); printf("\n"); END
    SCENE("info") LockLayers(w->li); look("locked"); LockLayers(w->li); look("twice"); UnlockLayers(w->li); UnlockLayers(w->li); up(0, 1, 1, 9, 9, LAYERSMART); LockLayers(w->li); look("one layer, locked"); up(1, 5, 5, 19, 19, LAYERSMART); look("another one while locked"); UnlockLayers(w->li); look("unlocked"); LockLayer(0, w->l[0]); LockLayerInfo(w->li); look("both"); UnlockLayerInfo(w->li); UnlockLayer(w->l[0]); rv("fatten", FattenLayerInfo(w->li)); look("fat"); ThinLayerInfo(w->li); look("thin"); FattenLayerInfo(w->li);
        memset(&li, 0x55, sizeof(li)); InitLayers(&li); printf(" InitLayers: top %lx flags %x count %d hook %lx sem %d %d free %lx\n", (ULONG)li.top_layer, li.Flags, li.LockLayersCount, (ULONG)li.BlankHook, li.Lock.ss_NestCount, li.Lock.ss_QueueCount, (ULONG)li.FreeClipRects); { struct Layer *l = CreateUpfrontLayer(&li, &w->bm, 1, 1, 20, 20, LAYERSMART, NULL); printf(" layer in it: %d flags %x\n", l != NULL, li.Flags); if (l) DeleteLayer(0, l); } ThinLayerInfo(&li); printf(" flags %x\n", li.Flags); END
    SCENE("swap") three(LAYERSMART); { struct ClipRect *q; for (q = w->l[0]->ClipRect; q && !q->BitMap; q = q->Next); if (q) { SwapBitsRastPortClipRect(w->l[0]->rp, q); WaitBlit(); picture(); SwapBitsRastPortClipRect(w->l[0]->rp, q); WaitBlit(); picture(); } } SortLayerCR(w->l[0], 1, 0); look("sorted 1,0"); SortLayerCR(w->l[0], -1, 0); look("sorted -1,0"); SortLayerCR(w->l[0], 0, 1); look("sorted 0,1"); SortLayerCR(w->l[0], 0, -1); look("sorted 0,-1"); END
}

/* ---- random work, both sides the same ---- */
static ULONG seed; static ULONG rn(ULONG n) { seed = seed * 1103515245 + 12345; return (seed >> 16) % n; }
static char did[200]; static BOOL moving, quiet; static int kase, step; static LONG diffs;
static struct World *const ww[2] = { &wa, &wb };
static char was[200]; static void orders(void) { struct Layer *l; char *t = was; w = &wa; for (l = wa.li->top_layer; l; l = l->back) t += sprintf(t, "%d%s ", id(l), l->Flags & LAYERBACKDROP ? "b" : ""); }
static void differ(const char *what, int i, int x, int y, int a, int b) { diffs++; if (quiet) return; printf("DIFFERS case %d step %d after %s: %s layer %d at %d,%d: rom %d, ours %d\n", kase, step, did, what, i, x, y, a, b); fflush(stdout); }
static UBYTE da[H][W], db[H][W];
static void mask(struct Region *r, UBYTE m[H][W]) { struct RegionRectangle *q; int x, y; memset(m, 0, H * W); for (q = r->RegionRectangle; q; q = q->Next) for (y = r->bounds.MinY + q->bounds.MinY; y <= r->bounds.MinY + q->bounds.MaxY; y++) if (y >= 0 && y < H) for (x = r->bounds.MinX + q->bounds.MinX; x <= r->bounds.MinX + q->bounds.MaxX; x++) if (x >= 0 && x < W) m[y][x] = 1; }
#define GX 5
#define GY 3
static struct ClipRect *at(struct ClipRect *c, int x, int y, struct ClipRect **last) { struct ClipRect *q = *last; if (q && x >= q->bounds.MinX && x <= q->bounds.MaxX && y >= q->bounds.MinY && y <= q->bounds.MaxY) return q; for (; c; c = c->Next) if (x >= c->bounds.MinX && x <= c->bounds.MaxX && y >= c->bounds.MinY && y <= c->bounds.MaxY) break; return *last = c; }
/* what the layers held before the step, to tell which side is wrong */
static BOOL judging; static UBYTE *held; static struct Rectangle hb[NL]; static LONG lost;
static void hold(void)
{
    int i, x, y; struct Layer *l; if (!held) held = AllocMem(NL * W * H, 0); if (!held) return; memset(held, 255, NL * W * H); WaitBlit();
    for (i = 0; i < NL; i++) if ((l = wa.l[i]) && !l->ClipRegion) { struct ClipRect *c; hb[i] = l->bounds; for (c = l->ClipRect; c; c = c->Next) if (!c->obscured || c->BitMap) for (y = c->bounds.MinY; y <= c->bounds.MaxY; y++) for (x = c->bounds.MinX; x <= c->bounds.MaxX; x++)
        held[(i * H + y - l->bounds.MinY) * W + x - l->bounds.MinX] = c->BitMap ? px(c->BitMap, x - (c->bounds.MinX & ~15), y - c->bounds.MinY) : px(&wa.bm, x, y); }
}
/* TRUE: 3.1 has lost it, ours is right */
static BOOL judge(int i, int x, int y, int a, int b)
{
    int o; if (i < 0 || i >= NL || !held || !wa.l[i]) return FALSE; o = held[(i * H + y - wa.l[i]->bounds.MinY) * W + x - wa.l[i]->bounds.MinX];
    if (wa.l[i]->ClipRegion) { struct ClipRect *t = NULL; if (!at(wa.l[i]->ClipRect, x, y, &t)) { lost++; return TRUE; } }	/* outside the region 3.1 neither clears nor loads anything */
    if (o == 255 || o != b || o == a) return FALSE; lost++; return TRUE;
}
static LONG looks; static int most;
static BOOL equal(void)
{
    int i, x, y; struct Layer *a, *b, *p, *q; WaitBlit(); looks++;
    for (p = wa.li->top_layer, q = wb.li->top_layer; p || q; p = p->back, q = q->back) { int u, v; w = &wa; u = id(p); w = &wb; v = id(q); if (u != v) { differ("order", u, 0, 0, u, v); if (quiet) return FALSE; printf("  before: %s\n", was); orders(); printf("  rom:    %s\n", was); w = &wb; { struct Layer *l; printf("  ours:   "); for (l = wb.li->top_layer; l; l = l->back) printf("%d ", id(l)); printf("\n"); } return FALSE; } }
    for (i = 0; i < NL; i++) { if (!(a = wa.l[i])) continue; b = wb.l[i];
        if (memcmp(&a->bounds, &b->bounds, 8)) { differ("bounds", i, a->bounds.MinX, a->bounds.MinY, a->bounds.MaxX, b->bounds.MaxX); return FALSE; }
        if (a->Flags != b->Flags && !(a->Flags & LAYERSIMPLE && (a->Flags & ~0x680) == b->Flags)) {	/* 3.1 also sets them for damage that is all hidden */ differ("flags", i, 0, 0, a->Flags, b->Flags); return FALSE; }
        if (a->Scroll_X != b->Scroll_X || a->Scroll_Y != b->Scroll_Y || a->Width != b->Width || a->Height != b->Height) { differ("scroll/size", i, a->Scroll_X, a->Scroll_Y, a->Width, b->Width); return FALSE; }
        if (a->Lock.ss_NestCount != b->Lock.ss_NestCount) { differ("lock", i, 0, 0, a->Lock.ss_NestCount, b->Lock.ss_NestCount); return FALSE; } }
    if (memcmp(wa.mem, wb.mem, RASSIZE(W, H) * D)) for (y = 0; y < H; y++) for (x = 0; x < W; x++) { int u = px(&wa.bm, x, y), v = px(&wb.bm, x, y); if (u != v) { w = &wa; if (moving && judge(id(WhichLayer(wa.li, x, y)), x, y, u, v)) return FALSE; differ("picture", id(WhichLayer(wa.li, x, y)), x, y, u, v); if (!quiet) { w = &wa; look("rom"); } return FALSE; } }
    for (i = 0; i < NL; i++) if ((a = wa.l[i])) { struct ClipRect *la = NULL, *lb = NULL; BOOL cl = a->ClipRegion || a->Flags & LAYERUPDATING; b = wb.l[i]; mask(a->DamageList, da); mask(b->DamageList, db); { struct ClipRect *t; int n = 0; for (t = a->ClipRect; t; t = t->Next) n++; if (n > most) most = n; }
        for (y = a->bounds.MinY + looks % GY; y <= a->bounds.MaxY; y += GY) for (x = a->bounds.MinX + (looks + y) % GX; x <= a->bounds.MaxX; x += GX) {	/* a grid that shifts from look to look */
            struct ClipRect *c = at(a->ClipRect, x, y, &la), *d = at(b->ClipRect, x, y, &lb); int u = !c ? 0 : c->obscured ? c->BitMap ? 3 : 2 : 1, v = !d ? 0 : d->obscured ? d->BitMap ? 3 : 2 : 1;
            if (cl && u == 2) u = 0; if (u != v) { differ("cliprect kind", i, x, y, u, v); return FALSE; }
            if (u == 3 && (u = px(c->BitMap, x - (c->bounds.MinX & ~15), y - c->bounds.MinY)) != (v = px(d->BitMap, x - (d->bounds.MinX & ~15), y - d->bounds.MinY))) { if (moving && judge(i, x, y, u, v)) return FALSE; differ("hidden contents", i, x, y, u, v); return FALSE; }
            if ((!(a->Flags & LAYERSIMPLE) || v == 1) && da[y - a->bounds.MinY][x - a->bounds.MinX] != db[y - a->bounds.MinY][x - a->bounds.MinX]) { differ("damage", i, x - a->bounds.MinX, y - a->bounds.MinY, da[y - a->bounds.MinY][x - a->bounds.MinX], db[y - a->bounds.MinY][x - a->bounds.MinX]); if (!quiet) { w = &wa; look("rom"); w = &wb; look("ours"); } return FALSE; } } }
    for (i = 0; i < NL; i++) if (wa.super[i] && (memcmp(wa.super[i]->Planes[0], wb.super[i]->Planes[0], wa.super[i]->BytesPerRow * 60) || memcmp(wa.super[i]->Planes[1], wb.super[i]->Planes[1], wa.super[i]->BytesPerRow * 60))) for (y = 0; y < wa.super[i]->Rows; y++) for (x = 0; x < 100; x++) { int u = px(wa.super[i], x, y), v = px(wb.super[i], x, y); if (u != v) { differ("super bitmap", i, x, y, u, v); if (!quiet) { w = &wa; look("rom"); } return FALSE; } }
    return TRUE;
}
#define BOTH(...) { ULONG s_ = seed; int k_; LONG r_[2]; for (k_ = 0; k_ < 2; k_++) { LONG r = 0; seed = s_; w = ww[k_]; use(w->lib); { __VA_ARGS__ } r_[k_] = r; } use(wa.lib); if (r_[0] != r_[1]) { differ("result", i, 0, 0, r_[0], r_[1]); return; } }
static LONG kinds; 
static void draw(struct Layer *l)
{
    struct RastPort *r = l->rp; int n = 1 + rn(3), x, y; while (n--) { SetAPen(r, rn(8)); SetDrMd(r, rn(4) ? JAM1 : COMPLEMENT); x = rn(100) - 10; y = rn(70) - 10;
        switch (rn(5)) { case 0: case 1: RectFill(r, x, y, x + rn(60), y + rn(40)); break; case 2: Move(r, x, y); Draw(r, rn(100), rn(70)); break; case 3: Move(r, x, y); Text(r, "Layers", 6); break;
        case 4: if (!(l->Flags & LAYERSUPER)) ScrollRaster(r, (LONG)rn(21) - 10, (LONG)rn(15) - 7, x + 10, y + 10, x + 30 + rn(40), y + 25 + rn(30)); break; } }
}
static void once(int steps)
{
    int i, j; struct Rectangle q; static const LONG fl[] = { LAYERSIMPLE, LAYERSMART, LAYERSMART | LAYERSUPER, LAYERSUPER };
    for (step = 0; step < steps; step++) {
        int op = rn(16), x, y, x2, y2; LONG f; i = rn(NL); sprintf(did, "op %d on %d", op, i);
        if (!wa.l[i]) { if (wa.super[i]) { WaitBlit(); FreeBitMap(wa.super[i]); FreeBitMap(wb.super[i]); wa.super[i] = wb.super[i] = NULL; }
            x = rn(W - 10); y = rn(H - 10); x2 = x + rn(W - x); y2 = y + rn(H - y); do f = fl[rn(4)]; while (!(kinds & f)); if (!rn(6)) f |= LAYERBACKDROP; sprintf(did, "create %d: %d,%d %d,%d flags %lx", i, x, y, x2, y2, f); BOTH(if (rn(3)) up(i, x, y, x2, y2, f); else behind(i, x, y, x2, y2, f); r = w->l[i] != NULL; if (r) ClearRegion(w->l[i]->DamageList); /* 3.1 counts what a layer behind has over a backdrop as damage, without the flags */) if (wa.l[i] && equal()) { sprintf(did, "first drawing in %d", i); BOTH(draw(w->l[i]);) } }
        else { struct Layer *l = wa.l[i]; int ww_ = l->bounds.MaxX - l->bounds.MinX, hh = l->bounds.MaxY - l->bounds.MinY;
            if ((moving = op < 10) && judging) hold();
            switch (op) {
            case 0: sprintf(did, "delete %d", i); BOTH(struct Region *g = InstallClipRegion(w->l[i], NULL); if (g) { DisposeRegion(g); w->clip[i] = NULL; } r = DeleteLayer(0, w->l[i]); w->l[i] = NULL;) break;
            case 1: case 2: x = rn(W - ww_) - l->bounds.MinX; y = rn(H - hh) - l->bounds.MinY; if (rn(2)) { if (x > 9) x = 9; if (x < -9) x = -9; if (y > 9) y = 9; if (y < -9) y = -9; } sprintf(did, "move %d by %d,%d", i, x, y); BOTH(r = MoveLayer(0, w->l[i], x, y);) break;
            case 3: case 4: x = rn(W - l->bounds.MinX) - ww_; y = rn(H - l->bounds.MinY) - hh; sprintf(did, "size %d by %d,%d", i, x, y); BOTH(r = SizeLayer(0, w->l[i], x, y);) break;
            case 5: x = rn(W - ww_) - l->bounds.MinX; y = rn(H - hh) - l->bounds.MinY; x2 = rn(W - l->bounds.MinX - x) - ww_; y2 = rn(H - l->bounds.MinY - y) - hh; sprintf(did, "movesize %d by %d,%d %d,%d", i, x, y, x2, y2); BOTH(r = MoveSizeLayer(w->l[i], x, y, x2, y2);) break;
            case 6: case 7: sprintf(did, "upfront %d", i); BOTH(r = UpfrontLayer(0, w->l[i]);) break;
            case 8: sprintf(did, "behind %d", i); BOTH(r = BehindLayer(0, w->l[i]);) break;
            case 9: j = rn(NL); if (!wa.l[j]) break; sprintf(did, "%d in front of %d", i, j); BOTH(r = MoveLayerInFrontOf(w->l[i], w->l[j]);) break;
            case 10: x = (int)rn(21) - 10; y = (int)rn(21) - 10; if (l->Flags & LAYERSUPER && l->ClipRegion) break; /* 3.1 scrolls only what is in the region, ours all of it */ if (l->Flags & LAYERSUPER) { if (l->Scroll_X + x < 0) x = 0; if (l->Scroll_Y + y < 0) y = 0; } sprintf(did, "scroll %d by %d,%d", i, x, y); BOTH(ScrollLayer(0, w->l[i], x, y);) break;
            case 11: sprintf(did, "clip region on %d", i); BOTH(struct Region *g = NULL; struct Region *o; if (rn(4)) { int n = 1 + rn(3); g = NewRegion(); while (n--) { q.MinX = rn(80); q.MinY = rn(50); q.MaxX = q.MinX + rn(60); q.MaxY = q.MinY + rn(40); if (rn(3)) OrRectRegion(g, &q); else XorRectRegion(g, &q); } } o = InstallClipRegion(w->l[i], g); r = o == w->clip[i]; if (o) DisposeRegion(o); w->clip[i] = g;) break;
            case 12: case 13: sprintf(did, "begin update %d", i); BOTH(r = BeginUpdate(w->l[i]);) if (!equal()) return; sprintf(did, "drawing in the update of %d", i); BOTH(draw(w->l[i]);) if (!equal()) return; sprintf(did, "end update %d", i); BOTH(EndUpdate(w->l[i], rn(3) != 0);) break;
            default: sprintf(did, "drawing in %d", i); BOTH(draw(w->l[i]);) } }
        x = equal(); moving = FALSE; if (!x) return;
        x = rn(W); y = rn(H); { int u, v; orders(); w = &wa; LayersBase = wa.lib; u = id(WhichLayer(wa.li, x, y)); w = &wb; LayersBase = wb.lib; v = id(WhichLayer(wb.li, x, y)); if (u != v) { differ("WhichLayer", i, x, y, u, v); return; } }
    }
}

/* ---- no memory: ours on both sides; on the second the n-th request for memory in a step fails. Refused: everything as before. Done all the same: as on the first. ---- */
static LONG left; static struct Task *mine; typedef APTR (*allocf)(register ULONG R(d0), register ULONG R(d1), register struct ExecBase *R(a6)); static allocf oldalloc;
static APTR alloc(register ULONG n R(d0), register ULONG f R(d1), register struct ExecBase *sys R(a6)) { if (left > 0 && sys->ThisTask == mine && !--left) return NULL; return oldalloc(n, f, sys); }
static LONG act(int op, int i, int x, int y, int x2, int y2, LONG f)
{
    LONG r = 0; if (!w->l[i]) { up(i, x, y, x2, y2, f); return w->l[i] != NULL; }
    switch (op) { case 0: r = DeleteLayer(0, w->l[i]); if (r) w->l[i] = NULL; break; case 1: case 2: r = MoveLayer(0, w->l[i], x - w->l[i]->bounds.MinX, y - w->l[i]->bounds.MinY); break; case 3: r = MoveSizeLayer(w->l[i], x - w->l[i]->bounds.MinX, y - w->l[i]->bounds.MinY, x2 - x - (w->l[i]->bounds.MaxX - w->l[i]->bounds.MinX), y2 - y - (w->l[i]->bounds.MaxY - w->l[i]->bounds.MinY)); break; case 4: r = UpfrontLayer(0, w->l[i]); break; default: r = BehindLayer(0, w->l[i]); } return r;
}
static void nomem(int steps)
{
    LONG refused = 0, done = 0, n, r, s, f; int i, op, x, y, x2, y2;
    mine = FindTask(NULL); Forbid(); oldalloc = (allocf)SetFunction((struct Library *)SysBase, -198, (APTR)alloc); Permit();
    for (step = 0; step < steps && !diffs; step++) {
        i = rn(NL); op = rn(7); x = rn(W - 10); y = rn(H - 10); x2 = x + rn(W - x); y2 = y + rn(H - y); f = rn(2) ? LAYERSMART : LAYERSIMPLE;
        for (n = 1; ; n++) { /* at least one step has to be done in the end */
            w = &wb; use(wb.lib); left = n; r = act(op, i, x, y, x2, y2, f); s = left; left = 0; if (r) break; refused++; sprintf(did, "refused op %d on %d, request %ld", op, i, n); if (!equal()) break; if (s > 0) { printf("refused without a reason\n"); diffs++; break; }
        }
        if (diffs) break; done++; w = &wa; act(op, i, x, y, x2, y2, f); sprintf(did, "done op %d on %d, request %ld", op, i, n);
        if (wa.l[i]) { ClearRegion(wa.l[i]->DamageList); } for (x = 0; x < NL; x++) if (wa.l[x]) { ClearRegion(wa.l[x]->DamageList); ClearRegion(wb.l[x]->DamageList); wa.l[x]->Flags &= 0x47; wb.l[x]->Flags &= 0x47; }
        if (!equal()) break; if (wa.l[i]) { BOTH(paint(i, 1 + rn(7));) }
    }
    Forbid(); SetFunction((struct Library *)SysBase, -198, (APTR)oldalloc); Permit(); printf("%ld steps done, %ld refused\n", done, refused);
}

int main(int c, char **v)
{
    struct Library *lib;
    if (c < 3) return 20;
    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39);
    lib = !strcmp(v[1], "rom") ? OpenLibrary("layers.library", 39) : load(v[1]); if (!lib) { printf("no library\n"); return 20; }
    if (!strcmp(v[2], "show")) show(c, v, lib);
    else if (!strcmp(v[2], "nomem")) {
        ULONG had = 0; int to = atoi(v[4]); for (kase = atoi(v[3]); kase < to && !diffs; kase++) { ULONG now; seed = kase * 7919 + 3; make(&wa, lib); make(&wb, lib); nomem(c > 5 ? atoi(v[5]) : 40); drop(&wa); drop(&wb); now = AvailMem(0); if (had && now < had) printf("%ld bytes of memory less\n", had - now); had = now; }
        printf("%ld differences without memory\n", diffs); use(OpenLibrary("layers.library", 39));
    } else if (c > 4) {
        struct Library *rom = OpenLibrary("layers.library", 39); int to = atoi(v[4]), n = c > 5 ? atoi(v[5]) : 60; ULONG had = 0; kinds = c > 6 ? atoi(v[6]) : 7;
        for (kase = atoi(v[3]); kase < to; kase++) {
            LONG d = diffs;
            seed = kase * 7919 + 1; judging = FALSE; quiet = TRUE; make(&wa, rom); make(&wb, lib); once(n);
            if (diffs != d) { drop(&wa); drop(&wb); diffs = d; judging = TRUE; quiet = FALSE; seed = kase * 7919 + 1; make(&wa, rom); make(&wb, lib); once(n); } if (!(kase & 7)) { printf("done %d\n", kase); fflush(stdout); } strcpy(did, "closing everything"); drop(&wa); drop(&wb);
            { ULONG now = AvailMem(0); if (!had || kase < atoi(v[3]) + 3) had = now; else if (now < had) { printf("case %d: %ld bytes of memory less\n", kase, had - now); had = now; } }
        }
        printf("%ld differences in %d cases, %ld looks, 3.1 lost contents %ld times\n", diffs, to - atoi(v[3]), looks, lost);
    }
    printf("ended\n"); fflush(stdout); return 0;
}
