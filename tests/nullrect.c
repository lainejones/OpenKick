/* SPDX-License-Identifier: MPL-2.0 */
/* nullrect: DoHookClipRects() without a rectangle, as Picasso96's CreateUpfrontHookLayer() calls it: what does the hook get? */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/layers.h>
#include <utility/hooks.h>
#include <graphics/gfxbase.h>
#include <stdio.h>
struct Library *LayersBase;
struct msg { struct Layer *l; struct Rectangle r; LONG x, y; };
static struct msg got[40]; static struct BitMap *bm[40]; static int n;
static ULONG note(register struct Hook *h __asm("a0"), register struct RastPort *rp __asm("a2"), register struct msg *q __asm("a1")) { if (n < 40) { bm[n] = rp->BitMap; got[n++] = *q; } return 0; }
static struct Hook h; static struct BitMap *b, *s;
static void show(const char *t, struct RastPort *rp)
{
    int i; n = 0; DoHookClipRects(&h, rp, NULL); printf("%s: %d calls\n", t, n);
    for (i = 0; i < n; i++) printf("  %s %d,%d-%d,%d at %ld,%ld\n", bm[i] == b ? "screen" : bm[i] == s ? "super" : "store", got[i].r.MinX, got[i].r.MinY, got[i].r.MaxX, got[i].r.MaxY, got[i].x, got[i].y);
}
int main(void)
{
    static const LONG kind[] = { LAYERSIMPLE, LAYERSMART, LAYERSUPER }; struct Layer_Info *li; struct Layer *l, *o; int k; char t[40];
    h.h_Entry = (APTR)note; LayersBase = OpenLibrary("layers.library", 39); b = AllocBitMap(320, 200, 2, BMF_CLEAR, NULL); s = AllocBitMap(160, 120, 2, BMF_CLEAR, NULL); li = NewLayerInfo();
    for (k = 0; k < 3; k++) {
        if (!(l = CreateUpfrontHookLayer(li, b, 40, 30, 139, 89, kind[k], NULL, k == 2 ? s : NULL))) continue;
        sprintf(t, "kind %ld", kind[k]); show(t, l->rp); ScrollLayer(0, l, 5, 7); show("scrolled", l->rp);
        o = CreateUpfrontHookLayer(li, b, 100, 50, 200, 120, LAYERSIMPLE, NULL, NULL); show("covered", l->rp); DeleteLayer(0, o); MoveLayer(0, l, 200, 130); show("off the edge", l->rp); DeleteLayer(0, l);
    }
    DisposeLayerInfo(li); WaitBlit(); FreeBitMap(b); FreeBitMap(s); return 0;
}
