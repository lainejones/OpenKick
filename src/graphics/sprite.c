/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: the eight sprites, 16 pixels wide or (AGA) 32 and 64. All that are taken have the same width; those that say so (Intuition's pointer) follow a change */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxmacros.h>
#include <graphics/sprite.h>
#include <graphics/gfxnodes.h>
#include <utility/tagitem.h>
#include "graphics.h"
#include "view.h"
#include <inline/graphics.h>
#define UtilityBase (GfxBase->UtilBase)
#include <inline/utility.h>
#define AGA (GfxBase->ChipRevBits0 & GFXF_AA_LISA)
#define SIMPLE(e) (&(e)->es_SimpleSprite)

static void pointer(struct GfxBase *GfxBase, UWORD n, const UWORD *data) { UWORD *p = &GfxBase->copinit->sprstrtup[(ULONG)(4 * n)]; ULONG a = (ULONG)(data ? data : GfxBase->copinit->sprstop); Disable(); p[1] = a >> 16; p[3] = a; Enable(); }
/* the width of all sprites from now on, also in the lists that are shown. The soft ones have a picture of the old width: hidden until they get another */
static void width(struct GfxBase *GfxBase, UWORD w)
{
    struct ViewPort *vp; struct View *v; UWORD f = w == 4 ? 12 : w == 2 ? 4 : 0; if (w == GfxBase->SpriteWidth && f == (GfxBase->SpriteFMode & 12)) return; { UWORD n; for (n = 0; n < 8; n++) if (GfxBase->SoftSprites >> n & 1) pointer(GfxBase, n, NULL); GfxBase->SprMoveDisable = GfxBase->SoftSprites; } GfxBase->SpriteWidth = w; GfxBase->SpriteFMode = GfxBase->SpriteFMode & ~12 | f; if (!AGA) return;
    GfxBase->copinit->fm0[1] = GfxBase->copinit->fm0[1] & ~12 | f; if (!(v = GfxBase->ActiView)) return; ObtainSemaphore(GfxBase->ActiViewCprSemaphore);
    for (vp = v->ViewPort; vp; vp = vp->Next) if (vp->DspIns && !(vp->Modes & VP_HIDE)) { struct CopIns *i = vp->DspIns->CopIns + vp->DspIns->Count - 2; if (i > vp->DspIns->CopIns && !(i->OpCode & 3) && (i->DESTADDR & 0xfff) == 0x1fc) { UWORD k, l = 0, s = 0; for (k = 1; k < vp->DspIns->Count - 2; k++) { UWORD o = vp->DspIns->CopIns[(ULONG)k].OpCode; if (!(o & CPR_NT_SHT)) l++; if (!(o & CPR_NT_LOF)) s++; } i->DESTDATA = i->DESTDATA & ~12 | f; g_poke(vp->DspIns, i, l, s); } }
    ReleaseSemaphore(GfxBase->ActiViewCprSemaphore);
}
/* may the width be w, with sprite `but` not counting */
static BOOL fits(struct GfxBase *GfxBase, UWORD w, WORD but) { UBYTE fixed = GfxBase->SpriteReserved & ~GfxBase->SoftSprites; if (but >= 0) fixed &= ~(1 << but); if (w != 1 && !AGA) return FALSE; return w == GfxBase->SpriteWidth || !fixed; }
/* 0: a simple sprite. A program may move a simple one with the number of the pointer without having asked for it: then the width is anything */
static UWORD wide(struct GfxBase *GfxBase, const struct SimpleSprite *s) { UWORD w; if (s->num > 7 || !(GfxBase->ExtSprites >> s->num & 1)) return 0; if (GfxBase->SimpleSprites && GfxBase->SimpleSprites[(ULONG)s->num] != s) return GfxBase->SpriteWidth; w = ((const struct ExtSprite *)s)->es_wordwidth; return w == 2 || w == 4 ? w : 1; }

/* where it is on the screen goes into its first words; outside its viewport it is not shown. Extended sprites lie one pixel further left there */
static void place(struct GfxBase *GfxBase, struct ViewPort *vp, struct SimpleSprite *s, UWORD w)
{
    struct View *v = GfxBase->ActiView; WORD x = s->x, y = s->y, min = 29, tall = s->height; UWORD *d = s->posctldata, pos, ctl, twice = 0; BOOL show = TRUE; const struct MonitorSpec *mon; if (!d || w && w != GfxBase->SpriteWidth) return;
    if ((mon = g_monitor(GfxBase, v))) { min = mon->min_row; if (AGA && mon->ms_Flags & DOUBLE_SPRITES && s->num < 8 && GfxBase->ScanDoubledSprites >> s->num & 1) twice = 0x80, tall <<= 1; }     /* bit 7 of the position: each line twice, these monitors never get that far to the right */
    if (vp) { UWORD m = g_hardware(vp); WORD top = vp->DyOffset, end = top + vp->DHeight; x = x + vp->DxOffset << (m & HIRES ? (m & SUPERHIRES) == SUPERHIRES ? 0 : 1 : 2); if (w) x -= 4; y += top; if (m & LACE) y >>= 1, end >>= 1, top >>= 1; else if (m & DOUBLESCAN) y <<= 1, end <<= 1, top <<= 1; show = y <= end && (WORD)(y + tall) > top && !(vp->Modes & VP_HIDE); } else x <<= 2;
    x += (v ? v->DxOffset : 0x81) << 2; y += v ? v->DyOffset : 0x2c; if (y < min) y = min; pos = y << 8 | x >> 3 & 255 | twice; ctl = x >> 2 & 1 | (AGA ? (x & 3) << 3 : 0) | (y >> 8 & 1) << 2 | (y >> 9 & 1) << 6; if (s->num < 8) pointer(GfxBase, s->num, show ? d : NULL);
    y += tall; ctl |= y << 8 | (y >> 8 & 1) << 1 | (y >> 9 & 1) << 5 | d[1] & 0x80; Disable(); d[0] = pos; d[1] = ctl; if (w > 1) d[(ULONG)w] = ctl; Enable();
}
LONG g_GetSprite(register struct SimpleSprite *x0 R(a0), register WORD x1 R(d0), register struct GfxBase *x2 R(a6))
{
    struct SimpleSprite *s = x0; WORD n = x1; struct GfxBase *GfxBase = x2; Forbid(); if (n == -1) for (n = 0; n < 8 && GfxBase->SpriteReserved >> n & 1; n++) ;
    if (n < 0 || n > 7 || GfxBase->SpriteReserved >> n & 1 || !fits(GfxBase, 1, -1)) n = -1; else { GfxBase->SpriteReserved |= 1 << n; GfxBase->ScanDoubledSprites |= 1 << n; if (GfxBase->SimpleSprites) GfxBase->SimpleSprites[(ULONG)n] = s; width(GfxBase, 1); } s->num = n; Permit(); return n;
}
void g_FreeSprite(register WORD x0 R(d0), register struct GfxBase *x1 R(a6))
{
    WORD n = x0; struct GfxBase *GfxBase = x1; UBYTE m; if (n < 0 || n > 7) return; m = ~(1 << n); Forbid(); GfxBase->SpriteReserved &= m; GfxBase->SoftSprites &= m; GfxBase->ExtSprites &= m; GfxBase->ScanDoubledSprites &= m; GfxBase->SprMoveDisable &= m; if (GfxBase->SimpleSprites) GfxBase->SimpleSprites[(ULONG)n] = NULL; pointer(GfxBase, n, NULL);
    if (!(GfxBase->SpriteReserved & ~GfxBase->SoftSprites)) width(GfxBase, GfxBase->SpriteReserved && GfxBase->DefaultSpriteWidth ? GfxBase->DefaultSpriteWidth : 1); Permit();
}
static void show(struct GfxBase *GfxBase, struct ViewPort *vp, struct SimpleSprite *s) { APTR *card = g_card(vp ? vp : GfxBase->ActiView ? GfxBase->ActiView->ViewPort : NULL); if (card) g_ask(card[0], vp, s, s->x, s->y, GfxBase); else place(GfxBase, vp, s, wide(GfxBase, s)); }
/* the second one of a pair (bit 7 of its second word) goes with the first, once it has been somewhere */
static void pair(struct GfxBase *GfxBase, struct ViewPort *vp, const struct SimpleSprite *s)
{
    UWORD n = s->num + 1; struct SimpleSprite *t; UWORD *d; if (!(n & 1) || n > 7 || (GfxBase->ExtSprites >> n - 1 & 3) != 3 || !GfxBase->SimpleSprites || !(t = GfxBase->SimpleSprites[(ULONG)n]) || !(d = t->posctldata) || !(d[1] & 0x80) || !(d[0] | d[1] & ~0x80)) return;
    t->x = s->x; t->y = s->y; show(GfxBase, vp, t);
}
void g_MoveSprite(register struct ViewPort *x0 R(a0), register struct SimpleSprite *x1 R(a1), register WORD x2 R(d0), register WORD x3 R(d1), register struct GfxBase *x4 R(a6)) { struct ViewPort *vp = x0; struct SimpleSprite *s = x1; struct GfxBase *GfxBase = x4; s->x = x2; s->y = x3; show(GfxBase, vp, s); GfxBase->SprMoveDisable &= ~(1 << s->num); pair(GfxBase, vp, s); }
void g_ChangeSprite(register struct ViewPort *x0 R(a0), register struct SimpleSprite *x1 R(a1), register UWORD *x2 R(a2), register struct GfxBase *x3 R(a6)) { struct SimpleSprite *s = x1; struct GfxBase *GfxBase = x3; struct ViewPort *vp = x0; s->posctldata = x2; show(GfxBase, vp, s); }

/* a sprite's picture out of a bitmap. One without lines is allowed: intuition's empty pointer is one */
struct ExtSprite *g_AllocSpriteDataA(register struct BitMap *x0 R(a2), register struct TagItem *x1 R(a1), register struct GfxBase *x2 R(a6))
{
    struct BitMap *b = x0; struct TagItem *t = x1; struct GfxBase *GfxBase = x2; WORD w = GetTagData(SPRITEA_Width, 16, t), xr = GetTagData(SPRITEA_XReplication, 0, t), yr = GetTagData(SPRITEA_YReplication, 0, t), h, x, y, wide, bits = b->BytesPerRow * 8; UWORD first = GetTagData(SPRITEA_Attached, 0, t) ? 2 : 0, f; struct ExtSprite *e; UWORD *d; const UWORD *old = NULL;
    h = GetTagData(SPRITEA_OutputHeight, b->Rows, t); if (GetTagData(SPRITEA_OldDataFormat, 0, t)) old = (const UWORD *)b; wide = w <= 16 ? 1 : w <= 32 ? 2 : 4; if (w < 0 || w > 64 || h < 0 || xr < -2 || xr > 2 || yr < -2 || yr > 2) return NULL;
    if (!(e = AllocVec(sizeof(*e), MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
    /* 64 bit sprites must begin at an address that can be divided by 8 */
    if (!(d = AllocMem(((ULONG)(h + 2) * wide * 4) + 16, MEMF_CHIP | MEMF_CLEAR))) { FreeVec(e); return NULL; } { UWORD *a = (UWORD *)((ULONG)d + 15 & ~7); ((ULONG *)a)[-1] = (ULONG)d; ((void)0); e->es_SimpleSprite.posctldata = a; }
    e->es_SimpleSprite.height = h; e->es_wordwidth = wide; e->es_flags = 0; d = e->es_SimpleSprite.posctldata; if (first) { d[1] = 0x80; if (wide > 1) d[2] = d[3] = 0x80; if (wide > 2) d[4] = 0x80; } d += 2 * wide;
    for (y = 0; y < h; y++) for (f = 0; f < 2; f++, d += wide) {
        if (old) { d[0] = old[(ULONG)(2 * y + f)]; continue; } if (first + f >= b->Depth) continue; { WORD row = yr >= 0 ? y : y << -yr; const UBYTE *s; if (row >= (WORD)b->Rows) continue; s = b->Planes[(ULONG)(first + f)] + (LONG)row * b->BytesPerRow;
            if (!xr) { UWORD n = b->BytesPerRow < 2 * wide ? b->BytesPerRow : 2 * wide, k; for (k = 0; k < n; k++) ((UBYTE *)d)[(ULONG)k] = s[(ULONG)k]; }
            else for (x = 0; x < 16 * wide; x++) { WORD c = xr > 0 ? x >> xr : x << -xr; if (c >= bits) break; if (s[(ULONG)(UWORD)(c >> 3)] & 0x80 >> (c & 7)) ((UBYTE *)d)[(ULONG)(UWORD)(x >> 3)] |= 0x80 >> (x & 7); } } }
    return e;
}
void g_FreeSpriteData(register struct ExtSprite *x0 R(a2)) { struct ExtSprite *e = x0; if (!e) return; { UWORD *a = e->es_SimpleSprite.posctldata; ULONG n = ((ULONG)(e->es_SimpleSprite.height + 2) * e->es_wordwidth * 4) + 16; if (a) FreeMem((APTR)((ULONG *)a)[-1], n); } FreeVec(e); }
LONG g_GetExtSpriteA(register struct ExtSprite *x0 R(a2), register struct TagItem *x1 R(a1), register struct GfxBase *x2 R(a6))
{
    struct ExtSprite *e = x0; struct TagItem *t = x1; struct GfxBase *GfxBase = x2; LONG n = GetTagData(GSTAG_SPRITE_NUM, -1, t); WORD w = e->es_wordwidth; struct ExtSprite *e2 = (struct ExtSprite *)GetTagData(GSTAG_ATTACHED, 0, t); UBYTE m, r; BOOL ok; Forbid(); r = GfxBase->SpriteReserved;
    m = e2 ? 3 : 1; if (n == -1) for (n = 0; n < 8 && r & m << n; n += m == 3 ? 2 : 1) ; ok = n >= 0 && n < 8 && !(r & m << n) && (!e2 || !(n & 1) && e2->es_wordwidth == w) && fits(GfxBase, w, -1);
    if (ok) { m <<= n; GfxBase->SpriteReserved |= m; GfxBase->ExtSprites |= m; if (GetTagData(GSTAG_SOFTSPRITE, 0, t)) GfxBase->SoftSprites |= m; if (GetTagData(GSTAG_SCANDOUBLED, 0, t)) GfxBase->ScanDoubledSprites |= m; width(GfxBase, w); GfxBase->SprMoveDisable &= ~m; SIMPLE(e)->num = n; if (e2) SIMPLE(e2)->num = n + 1; if (GfxBase->SimpleSprites) { GfxBase->SimpleSprites[(ULONG)n] = SIMPLE(e); if (e2) GfxBase->SimpleSprites[(ULONG)n + 1] = SIMPLE(e2); } } else n = -1;
    Permit(); return n;
}
LONG g_ChangeExtSpriteA(register struct ViewPort *x0 R(a0), register struct ExtSprite *x1 R(a1), register struct ExtSprite *x2 R(a2), register struct TagItem *x3 R(a3), register struct GfxBase *x4 R(a6))
{
    struct ViewPort *vp = x0; struct ExtSprite *old = x1, *new = x2; struct GfxBase *GfxBase = x4; UWORD n; LONG ok = FALSE; if (!old || !new || (n = SIMPLE(old)->num) > 7) return FALSE; Forbid();     /* intuition does not look whether it got a sprite */ SIMPLE(new)->num = n;
    if (fits(GfxBase, new->es_wordwidth, n)) { SIMPLE(new)->x = SIMPLE(old)->x; SIMPLE(new)->y = SIMPLE(old)->y; if (GfxBase->SimpleSprites) GfxBase->SimpleSprites[(ULONG)n] = SIMPLE(new); width(GfxBase, new->es_wordwidth); GfxBase->SprMoveDisable &= ~(1 << n); if (GetTagData(GSTAG_SCANDOUBLED, 0, x3)) GfxBase->ScanDoubledSprites |= 1 << n; else GfxBase->ScanDoubledSprites &= ~(1 << n); place(GfxBase, vp, SIMPLE(new), new->es_wordwidth); pair(GfxBase, vp, SIMPLE(new)); ok = -1; } Permit(); return ok;
}

/* ---- what belongs to a view, a viewport or a monitor beyond its old structure: found by its address in a table of eight chains ---- */
#define SLOT(p) (&((struct ExtendedNode **)GfxBase->hash_table)[(ULONG)p >> 4 & 7])
typedef struct { struct ExtendedNode *next; APTR key; ULONG size; } Own;        /* lies before every node of ours */
#define OWN(n) ((Own *)(n) - 1)
static LONG nothing(void) { return 0; }
void g_newmonitor(struct MonitorSpec *m);
LONG g_initmonitor(register struct MonitorSpec *m R(a0), register ULONG flags R(d0));
LONG g_program(struct MonitorSpec *m);
struct ExtendedNode *g_GfxNew(register ULONG x0 R(d0), register struct GfxBase *x1 R(a6))
{
    static const UWORD size[] = { sizeof(struct ViewExtra), sizeof(struct ViewPortExtra), sizeof(struct SpecialMonitor), sizeof(struct MonitorSpec) }; ULONG type = x0; struct GfxBase *GfxBase = x1; Own *o; struct ExtendedNode *n; if (!type || type > 4) return NULL; if (!(o = AllocVec(size[type - 1] + sizeof(Own), MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
    n = (struct ExtendedNode *)(o + 1); n->xln_Type = NT_GRAPHICS; n->xln_Subsystem = SS_GRAPHICS; n->xln_Subtype = type; n->xln_Library = (LONG)GfxBase; n->xln_Init = nothing; if (type == MONITOR_SPEC_TYPE) { g_newmonitor((struct MonitorSpec *)n); n->xln_Init = (void *)g_initmonitor; } if (type == SPECIAL_MONITOR_TYPE) ((struct SpecialMonitor *)n)->do_monitor = g_program; return n;
}
static void loose(struct GfxBase *GfxBase, struct ExtendedNode *n) { UWORD k; Own *o = OWN(n); struct ExtendedNode **p; if (!o->key) return; k = (ULONG)o->key >> 4 & 7; for (p = &((struct ExtendedNode **)GfxBase->hash_table)[(ULONG)k]; *p; p = &OWN(*p)->next) if (*p == n) { *p = o->next; break; } o->next = NULL; o->key = NULL; }
void g_GfxAssociate(register APTR x0 R(a0), register struct ExtendedNode *x1 R(a1), register struct GfxBase *x2 R(a6)) { APTR p = x0; struct ExtendedNode *n = x1; struct GfxBase *GfxBase = x2; if (!n) return; ObtainSemaphore(GfxBase->HashTableSemaphore); loose(GfxBase, n); if (p) { OWN(n)->key = p; OWN(n)->next = *SLOT(p); *SLOT(p) = n; } ReleaseSemaphore(GfxBase->HashTableSemaphore); }
void g_GfxFree(register struct ExtendedNode *x0 R(a0), register struct GfxBase *x1 R(a6)) { struct ExtendedNode *n = x0; struct GfxBase *GfxBase = x1; if (!n) return; ObtainSemaphore(GfxBase->HashTableSemaphore); loose(GfxBase, n); ReleaseSemaphore(GfxBase->HashTableSemaphore); FreeVec(OWN(n)); }
struct ExtendedNode *g_GfxLookUp(register APTR x0 R(a0), register struct GfxBase *x1 R(a6)) { APTR p = x0; struct GfxBase *GfxBase = x1; struct ExtendedNode *n; ObtainSemaphoreShared(GfxBase->HashTableSemaphore); for (n = *SLOT(p); n && OWN(n)->key != p; n = OWN(n)->next) ; ReleaseSemaphore(GfxBase->HashTableSemaphore); return n; }
