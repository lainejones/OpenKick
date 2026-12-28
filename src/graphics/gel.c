/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: the list of moving objects, bobs, collisions, animation. Written from the autodocs, graphics/gels.h and what 3.1's calls answer (docs/graphics.md) */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/clip.h>
#include <graphics/layers.h>
#include <graphics/gels.h>
#include <graphics/collide.h>
#include <hardware/custom.h>
#include "graphics.h"
#include <inline/graphics.h>
#include "walk.h"
#include "view.h"
static void memset0(void *p, UWORD n) { UBYTE *d = p; while (n--) *d++ = 0; }
typedef struct VSprite VS; typedef struct Bob Bob; typedef struct AnimOb Ob; typedef struct AnimComp Comp;
#define MUL(a, b) ((LONG)(WORD)(a) * (WORD)(b))
/* the list goes by y and x as one number, so an x below 0 comes after the others of the same y */
static BOOL below(const VS *a, const VS *b) { return *(LONG *)&a->Y < *(LONG *)&b->Y; }

void g_InitGels(register VS *h R(a0), register VS *t R(a1), register struct GelsInfo *g R(a2))
{
    h->NextVSprite = h->ClearPath = t; h->PrevVSprite = NULL; h->OldY = h->OldX = h->Y = h->X = -32767; t->NextVSprite = NULL; t->PrevVSprite = h; t->OldY = t->OldX = t->Y = t->X = 32767; g->gelHead = h; g->gelTail = t; if (g->collHandler) g->collHandler->collPtrs[0] = NULL;
}
static void chain(VS *v, VS *next) { VS *p = next->PrevVSprite; v->NextVSprite = next; v->PrevVSprite = p; p->NextVSprite = v; next->PrevVSprite = v; }
static void unchain(VS *v) { v->PrevVSprite->NextVSprite = v->NextVSprite; v->NextVSprite->PrevVSprite = v->PrevVSprite; }
void g_AddVSprite(register VS *v R(a0), register struct RastPort *rp R(a1))
{
    VS *t = rp->GelsInfo->gelTail, *n = rp->GelsInfo->gelHead->NextVSprite; v->OldY = v->Y; v->OldX = v->X; v->Flags &= 0xff;
    while (n != t && below(n, v)) n = n->NextVSprite; chain(v, n);
}
void g_AddBob(register Bob *b R(a0), register struct RastPort *rp R(a1)) { b->Flags &= BUSERFLAGS; g_AddVSprite(b->BobVSprite, rp); }
void g_RemVSprite(register VS *v R(a0)) { unchain(v); }
void g_SortGList(register struct RastPort *rp R(a1))
{
    VS *h = rp->GelsInfo->gelHead, *t = rp->GelsInfo->gelTail, *v, *n, *p; for (v = h->NextVSprite; v != t; v = n) { n = v->NextVSprite; for (p = v->PrevVSprite; p != h && below(v, p); p = p->PrevVSprite) ; if (p != v->PrevVSprite) { unchain(v); chain(v, p->NextVSprite); } }
}
void g_SetCollision(register ULONG n R(d0), register void *f R(a0), register struct GelsInfo *g R(a1)) { if (n < 16 && g->collHandler) ((APTR *)g->collHandler)[n] = f; }

/* CollMask: all planes together. BorderLine: the rows of the first plane together, not of all planes; 3.1 and 3.2.3 both do that */
void g_InitMasks(register VS *x0 R(a0))
{
    VS *v = x0; LONG w = v->Width, h = v->Height, n = MUL(w, h), i; const UWORD *s = (UWORD *)v->ImageData; UWORD *d = (UWORD *)v->CollMask, *b = (UWORD *)v->BorderLine; WORD p, y;
    if (d) { if (v->Flags & VSPRITE) for (i = 0; i < n; i++, s += 2) *d++ = s[0] | s[1]; else for (i = 0; i < n; i++) { const UWORD *q = s + i; UWORD o = 0; for (p = v->Depth; p-- > 0; q += n) o |= *q; *d++ = o; } }
    if (b) { s = (UWORD *)v->ImageData; for (i = 0; i < w; i++) b[i] = 0; for (y = h; y-- > 0; ) for (i = 0; i < w; i++) b[i] |= *s++; }
}
/* each picture of each part, once */
#define EACH(o, c, q) for (c = (o)->HeadComp; c; c = c->NextComp) { Comp *q = c; do {
#define DONE(c, q) q = q->NextSeq; } while (q && q != c); }
void g_InitGMasks(register Ob *x0 R(a0)) { Comp *c; Ob *o = x0; EACH(o, c, q) g_InitMasks(q->AnimBob->BobVSprite); DONE(c, q) }

/* SaveBuffer: as wide as the bob, all planes of the picture */
static ULONG saved(const VS *v, struct RastPort *rp) { return MUL(v->Width, v->Height) * 2 * rp->BitMap->Depth; }
LONG g_GetGBuffers(register Ob *x0 R(a0), register struct RastPort *x1 R(a1), register LONG x2 R(d0))
{
    Ob *o = x0; struct RastPort *rp = x1; WORD two = x2; Comp *c;
    EACH(o, c, q) Bob *b = q->AnimBob; VS *v = b->BobVSprite; ULONG n = saved(v, rp);
        if (!(b->SaveBuffer = AllocMem(n, MEMF_CHIP)) || !(v->BorderLine = AllocMem(v->Width * 2, MEMF_CHIP)) || !(v->CollMask = AllocMem(MUL(v->Width, v->Height) * 2, MEMF_CHIP))) return FALSE; b->ImageShadow = v->CollMask;
        if (two && (!(b->DBuffer = AllocMem(sizeof(struct DBufPacket), MEMF_PUBLIC | MEMF_CLEAR)) || !(b->DBuffer->BufBuffer = AllocMem(n, MEMF_CHIP)))) return FALSE;
    DONE(c, q) return TRUE;
}
void g_FreeGBuffers(register Ob *x0 R(a0), register struct RastPort *x1 R(a1), register LONG x2 R(d0))
{
    Ob *o = x0; struct RastPort *rp = x1; WORD two = x2; Comp *c;
    EACH(o, c, q) Bob *b = q->AnimBob; VS *v = b->BobVSprite; ULONG n = saved(v, rp);
        if (b->SaveBuffer) FreeMem(b->SaveBuffer, n); if (v->BorderLine) FreeMem(v->BorderLine, v->Width * 2); if (v->CollMask) FreeMem(v->CollMask, MUL(v->Width, v->Height) * 2); if (two && b->DBuffer) { if (b->DBuffer->BufBuffer) FreeMem(b->DBuffer->BufBuffer, n); FreeMem(b->DBuffer, sizeof(struct DBufPacket)); }
    DONE(c, q)
}

/* animation */
void g_AddAnimOb(register Ob *x0 R(a0), register Ob **x1 R(a1), register struct RastPort *x2 R(a2))
{
    Ob *o = x0, **key = x1; struct RastPort *rp = x2; Comp *c; o->NextOb = *key; o->PrevOb = NULL; if (*key) (*key)->PrevOb = o; *key = o;
    for (c = o->HeadComp; c; c = c->NextComp) { c->Timer = c->TimeSet; g_AddBob(c->AnimBob, rp); }
}
void g_Animate(register Ob **x0 R(a0), register struct RastPort *x1 R(a1))
{
    struct RastPort *rp = x1; Ob *o; Comp *c, *n;
    for (o = *x0; o; o = o->NextOb) {
        o->Clock++; o->AnOldY = o->AnY; o->AnOldX = o->AnX; o->AnY += o->YVel; o->AnX += o->XVel; o->YVel += o->YAccel; o->XVel += o->XAccel; if (o->AnimORoutine) o->AnimORoutine(o);
        for (c = o->HeadComp; c; c = c->NextComp) { VS *v = c->AnimBob->BobVSprite;
            if (c->Timer && !--c->Timer && (n = c->NextSeq)) {      /* the next picture takes its place */
                n->Timer = n->TimeSet; if (n->Flags & RINGTRIGGER) o->AnY += o->RingYTrans, o->AnX += o->RingXTrans;
                if (n != c) { VS *u = n->AnimBob->BobVSprite; n->NextComp = c->NextComp; n->PrevComp = c->PrevComp; if (c->NextComp) c->NextComp->PrevComp = n; if (c->PrevComp) c->PrevComp->NextComp = n; else o->HeadComp = n; u->Y = v->Y; u->X = v->X; { Bob *a = c->AnimBob, *b = n->AnimBob; b->Flags = a->Flags; if ((b->Before = a->Before)) b->Before->After = b; if ((b->After = a->After)) b->After->Before = b; } c->AnimBob->Flags |= BOBSAWAY; g_AddBob(n->AnimBob, rp); v->Y = v->X = -32767; c = n; v = u; }
            }
            if (c->AnimCRoutine) c->AnimCRoutine(c); v->Y = (WORD)(o->AnY + c->YTrans + ANIMHALF) >> ANFRACSIZE; v->X = (WORD)(o->AnX + c->XTrans + ANIMHALF) >> ANFRACSIZE; }
    }
}

/* drawing. A plane that the picture of the bob has not: 0, or all ones, for BltBitMap */
static void store(struct GfxBase *GfxBase, struct RastPort *rp, VS *v, WORD *mem, WORD x, WORD y, BOOL back)
{
    struct BitMap b; struct Walk w; struct Part p; WORD i, d = planes(rp->BitMap); LONG n = MUL(v->Width * 2, v->Height); InitBitMap(&b, d, v->Width * 16, v->Height); for (i = 0; i < d; i++) b.Planes[i] = (UBYTE *)mem + n * i;
    w.all.MinX = x; w.all.MinY = y; w.all.MaxX = x + v->Width * 16 - 1; w.all.MaxY = y + v->Height - 1; begin(&w, rp);
    while (part(&w, rp, &p)) { WORD pw = p.r.MaxX - p.r.MinX + 1, ph = p.r.MaxY - p.r.MinY + 1, sx = p.r.MinX - x, sy = p.r.MinY - y; if (back) BltBitMap(&b, sx, sy, p.bm, p.r.MinX + p.x, p.r.MinY + p.y, pw, ph, 0xc0, 0xff, NULL); else BltBitMap(p.bm, p.r.MinX + p.x, p.r.MinY + p.y, &b, sx, sy, pw, ph, 0xc0, 0xff, NULL); }
    end(&w);
}
/* does the old place of u reach into this one? */
static BOOL reach(const VS *u, const VS *v, WORD x, WORD y) { return u->OldY < y + v->Height && y < u->OldY + u->Height && u->OldX < x + v->Width * 16 && x < u->OldX + u->Width * 16; }
/* a bob goes away: first those that were drawn over it later, their backgrounds have parts of it */
static void erase(struct GfxBase *GfxBase, struct RastPort *rp, VS *v)
{
    VS *u, *t = rp->GelsInfo->gelTail, *seen = NULL; UWORD n = 0; if (!(v->Flags & BACKSAVED)) return; v->Flags &= ~BACKSAVED;
    for (u = v->ClearPath; u && u != t && u != seen; u = u->ClearPath) { n++; if (!(n & n - 1)) seen = u;     /* the path of a bob that was added again can go in circles */
        if (u->Flags & BACKSAVED && reach(u, v, v->OldX, v->OldY)) erase(GfxBase, rp, u); }
    if (v->VSBob && v->VSBob->SaveBuffer && !(v->VSBob->Flags & SAVEBOB)) store(GfxBase, rp, v, v->VSBob->SaveBuffer, v->OldX, v->OldY, TRUE);
}
/* the planes that PlanePick names get the bob's picture; the others are set (PlaneOnOff) or cleared where the mask is, with OVERLAY or without */
static void paint(struct GfxBase *GfxBase, struct RastPort *rp, VS *v)
{
    Bob *b = v->VSBob; struct BitMap m; WORD i, d = planes(rp->BitMap), k = 0, w = v->Width * 16, h = v->Height; LONG n = MUL(v->Width * 2, h); UBYTE pick = v->PlanePick, on = v->PlaneOnOff, bit = 1, whole = 0, all = rp->Mask; InitBitMap(&m, d, w, h);
    for (i = 0; i < d; i++, bit += bit) if (pick & bit && k < v->Depth) { m.Planes[i] = (UBYTE *)v->ImageData + n * k++; if (!(v->Flags & OVERLAY) || !b->ImageShadow) whole |= bit; } else m.Planes[i] = on & bit ? (UBYTE *)-1 : NULL;
    if ((rp->Mask = all & whole)) BltBitMapRastPort(&m, 0, 0, rp, v->X, v->Y, w, h, 0xc0);
    if (b->ImageShadow && (rp->Mask = all & ~whole)) BltMaskBitMapRastPort(&m, 0, 0, rp, v->X, v->Y, w, h, 0xe0, (UBYTE *)b->ImageShadow);
    rp->Mask = all;
}
void g_RemIBob(register Bob *x0 R(a0), register struct RastPort *x1 R(a1), register struct ViewPort *vp R(a2), register struct GfxBase *x2 R(a6)) { VS *v = x0->BobVSprite; Bob *b = x0; erase(x2, x1, v); unchain(v); b->Flags |= BOBNIX; }
/* a bob that comes after another one waits until that is drawn */
static VS *visit(VS *v, VS *last, const WORD *p)
{
    while (v) { Bob *b = v->VSBob; if (b->Flags & (BDRAWN | BOBSAWAY)) break; if (b->After && !(b->After->Flags & BDRAWN)) { b->Flags |= BWAITING; break; }
        b->Flags = b->Flags & ~BWAITING | BDRAWN; if (v->X >= p[2] || v->Y >= p[3] || v->X + v->Width * 16 <= p[0] || v->Y + v->Height <= p[1]) v->Flags |= GELGONE; else { v->Flags &= ~GELGONE; last->DrawPath = v; last = v; } v = b->Before && b->Before->Flags & BWAITING ? b->Before->BobVSprite : NULL; }
    return last;
}
/* VSprites: each gets one of the free sprites, those below others the same one again. Two neighbours share their colours. The copper sets place, picture and colours; the view's offset is added here, the viewport's is not (as in 3.1) */
static BOOL start(struct UCopList *u, struct CopList **l) { u->FirstCopList = *l; if (!g_UCopperListInit(u, 32)) return FALSE; *l = u->FirstCopList; return TRUE; }
#define SETS(u, a, v) (g_CMove(u, a, v), g_CBump(u))
static void vsprites(struct GfxBase *GfxBase, struct GelsInfo *g, struct ViewPort *vp, const WORD *p)
{
    struct UCopList s, c; VS *v, *t = g->gelTail; WORD line[8], i; WORD *col[8]; UBYTE use = g->sprRsrvd & ~GfxBase->SpriteReserved; struct View *view = GfxBase->ActiView; WORD left = view ? view->DxOffset : 0x81, top = view ? view->DyOffset : 0x2c; BOOL any = FALSE;
    for (v = g->gelHead->NextVSprite; v != t; v = v->NextVSprite) if (v->Flags & VSPRITE) any = TRUE; if (!any && !vp->SprIns && !g->nextLine) return;
    for (i = 0; i < 8; i++) line[(ULONG)i] = -1, col[(ULONG)i] = NULL; memset0(&s, sizeof(s)); memset0(&c, sizeof(c));
    if (start(&s, &vp->SprIns) && start(&c, &vp->ClrIns)) for (v = g->gelHead->NextVSprite; v != t; v = v->NextVSprite) if (v->Flags & VSPRITE) {
        WORD y = v->Y, h = v->Height, x, k; ULONG d = (ULONG)v->ImageData; v->Flags &= ~(VSOVERFLOW | GELGONE); if (v->X >= p[2] || y >= p[3] || v->X + 16 <= p[0] || y + h <= p[1]) { v->Flags |= GELGONE; continue; } if (y < 0) { h += y; d -= (LONG)y * 4; y = 0; } if (y + h > p[3]) h = p[3] - y; if (h <= 0) continue;
        /* first a sprite whose neighbour is no use to others (not ours, or showing something with colours that fit), then any whose neighbour is free */
        for (i = k = 8; i-- > 0; ) if (use >> i & 1 && line[(ULONG)i] < y) { WORD n = i ^ 1; if (!(use >> n & 1)) { k = i; } else if (line[(ULONG)n] >= y) { if (!v->SprColors || !col[(ULONG)n] || col[(ULONG)n] == v->SprColors) k = i; } }
        if (k == 8) for (k = 0; k < 8; k++) if (use >> k & 1 && line[(ULONG)k] < y && line[(ULONG)(k ^ 1)] < y) break;
        if (k == 8) { v->Flags |= VSOVERFLOW; continue; }
        g_CWait(&s, line[(ULONG)k], 0); g_CBump(&s); SETS(&s, 0x120 + 4 * k, d >> 16); SETS(&s, 0x122 + 4 * k, d & 0xffff); x = v->X; if (g_hardware(vp) & HIRES) x >>= (g_hardware(vp) & SUPERHIRES) == SUPERHIRES ? 2 : 1; x += left; i = y + top; SETS(&s, 0x140 + 8 * k, (UWORD)(i << 8 | x >> 1 & 255)); SETS(&s, 0x142 + 8 * k, (UWORD)((i + h) << 8 | (i >> 8 & 1) << 2 | (i + h >> 8 & 1) << 1 | x & 1));
        if (v->SprColors) { UWORD r = 0x1a2 + (k >> 1) * 8; g_CWait(&c, y - 1, 0); g_CBump(&c); for (i = 0; i < 3; i++) SETS(&c, r + 2 * i, (UWORD)v->SprColors[(ULONG)i]); }
        line[(ULONG)k] = y + h + 2; col[(ULONG)k] = v->SprColors; }
    if (g->nextLine) for (i = 0; i < 8; i++) g->nextLine[(ULONG)i] = line[(ULONG)i]; if (g->lastColor) for (i = 0; i < 8; i++) g->lastColor[(ULONG)i] = col[(ULONG)i];
}
void g_DrawGList(register struct RastPort *x0 R(a1), register struct ViewPort *vp R(a0), register struct GfxBase *x1 R(a6))
{
    struct RastPort *rp = x0; struct GfxBase *GfxBase = x1; struct GelsInfo *g = rp->GelsInfo; VS *h = g->gelHead, *t = g->gelTail, *v, *n, *last; WORD p[4]; if (rp->Layer) ObtainSemaphore(&rp->Layer->Lock);
    for (v = h->NextVSprite; v != t; v = v->NextVSprite) if (v->VSBob) v->VSBob->Flags &= ~(BDRAWN | BWAITING);
    /* gone: outside a rectangle as large as the picture. 3.1 takes that for layers too; scrolled ones and large pictures behind a window need more */
    p[0] = p[1] = 0; p[2] = GetBitMapAttr(rp->BitMap, BMA_WIDTH); p[3] = rp->BitMap->Rows;
    if (rp->Layer) { struct Layer *l = rp->Layer; if (l->SuperBitMap) { WORD k = GetBitMapAttr(l->SuperBitMap, BMA_WIDTH); if (k > p[2]) p[2] = k; k = l->SuperBitMap->Rows; if (k > p[3]) p[3] = k; } else { if (l->Scroll_X < 0) p[0] = l->Scroll_X; else p[2] += l->Scroll_X; if (l->Scroll_Y < 0) p[1] = l->Scroll_Y; else p[3] += l->Scroll_Y; } }
    last = h; for (v = h->NextVSprite; v != t; v = v->NextVSprite) if (!(v->Flags & VSPRITE)) last = visit(v, last, p); last->DrawPath = t;
    /* one after the other: what is in the way at the new place goes, then it is saved and drawn. 3.1 does the first step only for bobs with SAVEBACK, the others get holes */
    for (v = h->DrawPath; v != t; v = v->DrawPath) { erase(GfxBase, rp, v); for (n = h->NextVSprite; n != t; n = n->NextVSprite) if (n->Flags & BACKSAVED && reach(n, v, v->X, v->Y)) erase(GfxBase, rp, n);
        if (v->Flags & SAVEBACK && v->VSBob->SaveBuffer) { store(GfxBase, rp, v, v->VSBob->SaveBuffer, v->X, v->Y, FALSE); v->Flags |= BOBUPDATE; } paint(GfxBase, rp, v); }
    for (v = h->NextVSprite; v != t; v = v->NextVSprite) erase(GfxBase, rp, v);     /* the rest: bobs that go away */
    for (v = h->NextVSprite; v != t; v = v->NextVSprite) if (v->Flags & BOBUPDATE) v->Flags += BACKSAVED - BOBUPDATE;
    for (v = h->NextVSprite; v != t; v = n) { Bob *b = v->VSBob; struct DBufPacket *d; n = v->NextVSprite; if (v->Flags & VSPRITE) continue; d = b->DBuffer; b->Flags &= ~(BDRAWN | BWAITING);
        if (b->Flags & BOBSAWAY && (!d || b->Flags & OUTSTEP)) { unchain(v); b->Flags |= BOBNIX; continue; }
        if (d) { WORD y = d->BufY, x = d->BufX, *m = d->BufBuffer; VS *old = d->BufPath; UWORD s = b->Flags & SAVEPRESERVE; d->BufY = v->Y; d->BufX = v->X; d->BufPath = v->DrawPath; d->BufBuffer = b->SaveBuffer; b->SaveBuffer = m; v->OldY = y; v->OldX = x; v->ClearPath = old; b->Flags &= ~SAVEPRESERVE; if (v->Flags & BACKSAVED) b->Flags |= SAVEPRESERVE; v->Flags &= ~BACKSAVED; if (s) v->Flags |= BACKSAVED; if (b->Flags & BOBSAWAY) b->Flags |= OUTSTEP; }
        else { v->OldY = v->Y; v->OldX = v->X; if (!(v->Flags & GELGONE)) v->ClearPath = v->DrawPath; } }
    if (rp->Layer) ReleaseSemaphore(&rp->Layer->Lock);
    vsprites(GfxBase, g, vp, p);
}

/* collisions: with the borders first (below, left and right by the pixels, above by Y), then with each other. The routine's number is the lowest bit that both have */
static BOOL blank(const VS *v, WORD y) { const UWORD *m = (UWORD *)v->CollMask + MUL(y, v->Width); WORD i; for (i = v->Width; i-- > 0; ) if (*m++) return FALSE; return TRUE; }
void g_DoCollision(register struct RastPort *x0 R(a1))
{
    struct GelsInfo *g = x0->GelsInfo; VS *t = g->gelTail, *v, *u; LONG (**f)(VS *, VS *) = (APTR)g->collHandler; WORD i, y;
    for (v = g->gelHead->NextVSprite; v != t; v = v->NextVSprite) {
        if (v->HitMask && f[0]) { LONG hit = 0; const UWORD *b = (UWORD *)v->BorderLine; WORD low = v->Height - 1; if (v->CollMask) while (low >= 0 && blank(v, low)) low--;
            if (v->Y < g->topmost) hit |= TOPHIT; if (low >= 0 && v->Y + low > g->bottommost) hit |= BOTTOMHIT;
            if (b && (v->X < g->leftmost || v->X + v->Width * 16 > g->rightmost)) for (i = 0; i < v->Width * 16; i++) if (b[i >> 4] & 0x8000 >> (i & 15)) { if (v->X + i < g->leftmost) hit |= LEFTHIT; if (v->X + i > g->rightmost) hit |= RIGHTHIT; } if (hit) f[0](v, (VS *)hit); }
        for (u = v->NextVSprite; u != t && u->Y < v->Y + v->Height; u = u->NextVSprite) { UWORD m = u->HitMask & v->MeMask & ~1; WORD dx = u->X - v->X, dy = u->Y - v->Y, w = v->Width * 16, uw = u->Width * 16; BOOL touch = FALSE; if (!m || dx >= w || -dx >= uw || !v->CollMask || !u->CollMask) continue;
            for (y = 0; y < u->Height && y + dy < v->Height && !touch; y++) { const UWORD *a = (UWORD *)v->CollMask + MUL(y + dy, v->Width), *c = (UWORD *)u->CollMask + MUL(y, u->Width); LONG k, pos = dx, vw = v->Width;
                for (k = u->Width; k > 0; k--, pos += 16, c++) { LONG at = pos >> 4; ULONG two = 0; if (!*c) continue; if (at >= 0 && at < vw) two = (ULONG)a[at] << 16; if (++at >= 0 && at < vw) two |= a[at]; if (two << (pos & 15) >> 16 & *c) { touch = TRUE; break; } } }
            if (touch) { for (i = 0; !(m >> i & 1); i++) ; if (f[i]) f[i](v, u); } }
    }
}
