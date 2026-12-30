/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: the display database. The records of a monitor stay in the form that the monitor files count on (they link their own ones in themselves); what belongs to the modes of
   PAL and NTSC is calculated when somebody asks for it and only stored once it is changed. docs/graphics.md has the rules */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/displayinfo.h>
#include <graphics/videocontrol.h>
#include <graphics/coerce.h>
#include <graphics/gfxnodes.h>
#include <graphics/modeid.h>
#include <utility/tagitem.h>
#include "graphics.h"
#include "view.h"
#define AGA (GfxBase->ChipRevBits0 & GFXF_AA_LISA)
#define ROOT ((Record *)GfxBase->DisplayInfoDataBase)
#define SPECIAL (DIPF_IS_DUALPF | DIPF_IS_PF2PRI | DIPF_IS_HAM | DIPF_IS_EXTRAHALFBRITE)
#define NUMBER(id) ((id) >> 16)
#define SHIRES 0x20             /* without HIRES in a mode's number */
#define MINE 0x4f4b6d64         /* a record whose data is calculated */

/* a record and its data are written in ticks: rectangles from the first tick to the last one */
typedef struct { struct QueryHeader h; UWORD words[5]; LONG at[3][4]; UBYTE depth, pad; } Size;
typedef struct { struct QueryHeader h; ULONG spec; Point view, res; struct Rectangle range; UWORD rows, clocks, first, compat; LONG text[4], std[4]; Point mouse, usual; ULONG best; } Beam;

static void copy(void *to, const void *from, ULONG n) { UBYTE *t = to; const UBYTE *f = from; while (n--) *t++ = *f++; }
static void clear(void *to, UWORD n) { UBYTE *t = to; while (n--) *t++ = 0; }
static Record *record(ULONG id, Record *parent, Record *before)
{
    Record *r = AllocVec(sizeof(Record), MEMF_PUBLIC | MEMF_CLEAR); if (!r) return NULL; r->id = id; r->parent = parent; if ((r->prev = before)) before->next = r; else if (parent && !parent->child) parent->child = r; return r;
}
/* the piece of data with this tag */
struct QueryHeader *g_chunk(Record *r, ULONG tag)
{
    ULONG *t = &r->more; if (tag == DTAG_MNTR && r->parent && r->parent->id) r = r->parent, t = &r->more; for (;;) { if (t[0] == TAG_MORE) { if (!(t = (ULONG *)t[1])) return NULL; continue; } if (t[0] == TAG_END) return NULL; if (t[0] == tag) return (struct QueryHeader *)t; if (t[2] != TAG_SKIP) return NULL; t += 4 + 2 * (UWORD)t[3]; }
}

/* ---- the modes of PAL and NTSC. The first 22 there are with every chip set ---- */
static const UWORD numbers[] = { 0x1000, 0x9000, 0x9020, 0x1800, 0x1080, 0x1004, 0x9004, 0x9024, 0x1804, 0x1084, 0x1400, 0x9400, 0x9420, 0x1404, 0x9404, 0x9424, 0x1440, 0x9440, 0x9460, 0x1444, 0x9444, 0x9464,
    0x9800, 0x9820, 0x9804, 0x9824, 0x9080, 0x90a0, 0x9084, 0x90a4, 0x1008, 0x1808, 0x1088, 0x9808 };
static UWORD fine(UWORD m) { return m & HIRES ? m & SHIRES ? 2 : 1 : 0; }
static WORD lines(const Record *r) { UWORD m = r->id, n = NUMBER(r->id) == 2 ? 44 : 52; return m & LACE ? n >> 1 : m & DOUBLESCAN ? n << 1 : n; }
static void info(struct GfxBase *GfxBase, const Record *r, struct DisplayInfo *d)
{
    UWORD m = r->id, res = fine(m); ULONG f = DIPF_IS_DBUFFER | DIPF_IS_BEAMSYNC | DIPF_IS_DRAGGABLE | DIPF_IS_GENLOCK | DIPF_IS_SPRITES; clear(d, sizeof(*d));
    d->Header.StructID = DTAG_DISP; d->Header.DisplayID = r->id; d->Header.SkipID = TAG_SKIP; d->Header.Length = 4; if (NUMBER(r->id) == 2) f |= DIPF_IS_PAL; if (m & LACE) f |= DIPF_IS_LACE; if (m & DUALPF) f |= DIPF_IS_DUALPF; if (m & PFBA) f |= DIPF_IS_PF2PRI; if (m & HAM) f |= DIPF_IS_HAM; if (m & EXTRA_HALFBRITE) f |= DIPF_IS_EXTRAHALFBRITE; if (m & DOUBLESCAN) f |= DIPF_IS_SCANDBL | DIPF_IS_AA;
    if (m & (HAM | EXTRA_HALFBRITE)) { if (res) f |= DIPF_IS_AA; } else if (res == 2) f |= DIPF_IS_ECS; if (!(m & (HAM | EXTRA_HALFBRITE | DUALPF | DOUBLESCAN))) f |= DIPF_IS_WB; if (AGA) f |= DIPF_IS_SPRITES_ATT | DIPF_IS_SPRITES_CHNG_RES | DIPF_IS_SPRITES_BORDER | DIPF_IS_SPRITES_CHNG_BASE | DIPF_IS_SPRITES_CHNG_PRI;
    d->NotAvailable = r->absent | ((res == 2 && !(GfxBase->ChipRevBits0 & GFXF_HR_DENISE)) || (!AGA && (m & DOUBLESCAN || (m & HIRES && m & (HAM | EXTRA_HALFBRITE)))) ? DI_AVAIL_NOCHIPS : 0); d->PropertyFlags = f; d->Resolution.x = 44 >> res; d->Resolution.y = lines(r); d->PixelSpeed = 140 >> res; d->NumStdSprites = 8; d->PaletteRange = AGA ? 0xffff : res == 2 ? 0x0040 : 0x1000;
    d->SpriteResolution.x = res == 2 ? 22 : 44; d->SpriteResolution.y = NUMBER(r->id) == 2 ? 44 : 52; *(ULONG *)d->pad = res == 2 ? m & ~HIRES : m; d->RedBits = d->GreenBits = d->BlueBits = AGA ? 8 : res == 2 ? 2 : 4;
}
static void size(struct GfxBase *GfxBase, const Record *r, Size *s)
{
    UWORD m = r->id, res = fine(m), pal = NUMBER(r->id) == 2, i; clear(s, sizeof(*s)); s->h.StructID = DTAG_DIMS; s->h.DisplayID = r->id; s->h.SkipID = TAG_SKIP; s->h.Length = 8;
    s->words[0] = m & EXTRA_HALFBRITE ? 6 : AGA ? 8 : res ? 4 >> res - 1 : m & (HAM | DUALPF) ? 6 : 5; s->words[1] = 16 << res; s->words[2] = 1; s->words[3] = 16368; s->words[4] = 16384; s->depth = s->words[0];
    s->at[0][2] = 14079; s->at[0][3] = pal ? 11263 : 10399; for (i = 1; i < 3; i++) { s->at[i][0] = -1584; s->at[i][1] = pal ? -660 : -1196; s->at[i][2] = res == 2 && !AGA ? 14255 : i == 1 ? 14343 : 14607; s->at[i][3] = pal ? 11791 : 11335; }
}
static BOOL modes(struct GfxBase *GfxBase, Record *mon, UWORD absent)
{
    Record *last = NULL, *r; UWORD i, n = g_chips() & GFXF_AA_LISA ? 34 : 22;        /* all that the chips can do, also while AGA is switched off */
     for (r = mon->child; r; r = r->next) last = r; for (i = 0; i < n; i++) { ULONG id = mon->id << 16 | numbers[(ULONG)i]; for (r = mon->child; r && r->id != id; r = r->next) ; if (r) continue; if (!(r = record(id, mon, last))) return FALSE; r->bits = (UWORD)id; r->mine = MINE; r->absent = absent; last = r; } return TRUE;
}
/* PAL or NTSC: the monitor's record and its modes behind those that there are */
static Record *monitor(struct GfxBase *GfxBase, UWORD n, struct MonitorSpec *spec)
{
    Record *r, *last; ULONG *t; Beam *b; UWORD pal = n == 2; for (last = ROOT->child; last->next; last = last->next) ; if (!(t = AllocVec(sizeof(Beam) + 8, MEMF_PUBLIC | MEMF_CLEAR))) return NULL; b = (Beam *)t; if (!(r = record(n, ROOT, NULL))) { FreeVec(t); return NULL; }
    b->h.StructID = DTAG_MNTR; b->h.DisplayID = (ULONG)n << 16 | 0x1000; b->h.SkipID = TAG_SKIP; b->h.Length = 9; b->spec = (ULONG)spec; b->view.x = b->usual.x = STANDARD_VIEW_X; b->view.y = b->usual.y = STANDARD_VIEW_Y; b->res.x = 44; b->res.y = pal ? 44 : 52;
    b->range.MinX = 93; b->range.MinY = pal ? 29 : 21; b->range.MaxX = 136; b->range.MaxY = pal ? 57 : 63; b->rows = pal ? 312 : 262; b->clocks = 226; b->first = pal ? 29 : 21; b->text[2] = b->std[2] = 14079; b->text[3] = b->std[3] = pal ? 11263 : 10399; b->mouse.x = 22; b->mouse.y = pal ? 22 : 26; b->best = (ULONG)n << 16 | 0x9000;
    r->more = TAG_MORE; r->data = t; if (!modes(GfxBase, r, spec ? 0 : DI_AVAIL_NOMONITOR)) { Record *q, *z; for (q = r->child; q; q = z) { z = q->next; FreeVec(q); } FreeVec(t); FreeVec(r); return NULL; }
    r->prev = last; last->next = r; return r;
}
/* the beginning: the root, the default monitor, and the machine's own one */
BOOL g_modes(struct GfxBase *GfxBase)
{
    Record *root = record(0, NULL, NULL), *d; struct MonitorSpec *m = GfxBase->default_monitor; if (!root) return FALSE; GfxBase->DisplayInfoDataBase = root; if (!(d = record(0, root, NULL))) return FALSE; GfxBase->monitor_id = m && !(m->ms_Flags & REQUEST_PAL) ? 1 : 2; return monitor(GfxBase, GfxBase->monitor_id, m) != NULL;
}

/* ---- the calls ---- */
static Record *number(struct GfxBase *GfxBase, ULONG n)
{
    Record *r; if (!ROOT) return NULL; if (!n) n = GfxBase->monitor_id; for (r = ROOT->child; r && r->id != n; r = r->next) ; return r || n != 1 && n != 2 ? r : monitor(GfxBase, n, n == GfxBase->monitor_id ? GfxBase->default_monitor : NULL);        /* the boot menu can make the other one the default */
}
/* DblPAL and DblNTSC have no numbers of their own for superhires and doubled lines */
static Record *find(struct GfxBase *GfxBase, ULONG id)
{
    Record *m, *r; ULONG n = NUMBER(id); if (id == INVALID_ID || !(m = number(GfxBase, n))) return NULL; if (!n) id = m->id << 16 | 0x1000 | (UWORD)id;
    for (;;) { for (r = m->child; r; r = r->next) if (r->id == id) return r; if ((n == 9 || n == 10) && id & (SHIRES | DOUBLESCAN)) id &= ~(ULONG)(SHIRES | DOUBLESCAN); else return NULL; }
}
Record *g_FindDisplayInfo(register ULONG x0 R(d0), register struct GfxBase *x1 R(a6)) { ULONG id = x0; struct GfxBase *GfxBase = x1; Record *r; Forbid(); r = find(GfxBase, id); Permit(); return r; }
/* first the default monitor's modes with short numbers, then all monitors. A number that a monitor does not have leads to its first mode */
ULONG g_NextDisplayInfo(register ULONG x0 R(d0), register struct GfxBase *x1 R(a6))
{
    ULONG id = x0, n = NUMBER(id); struct GfxBase *GfxBase = x1; Record *m, *r = NULL; Forbid();
    if (id == INVALID_ID) { n = 0; r = (m = number(GfxBase, 0)) ? m->child : NULL; }
    else if ((m = number(GfxBase, n))) { if (n || !(id & 0x1000)) { ULONG w = n ? id : m->id << 16 | 0x1000 | id; for (r = m->child; r && r->id != w; r = r->next) ; } if (!r) r = m->child; else if (!(r = r->next)) { m = n ? m->next : ROOT->child->next; n = 1; while (m && !m->child) m = m->next; r = m ? m->child : NULL; } }
    id = !r ? INVALID_ID : n ? r->id : (UWORD)r->id & ~0x1000; Permit(); return id;
}
static LONG shrink(LONG v, WORD t) { BOOL neg = v < 0; ULONG n = neg ? -v : v; ULONG q = 0; WORD i; if (!t) return 0; { ULONG rem = 0; for (i = 0; i < 32; i++) { rem = rem << 1 | n >> 31; n <<= 1; q <<= 1; if (rem >= (UWORD)t) { rem -= (UWORD)t; q |= 1; } } } return neg ? -(LONG)q : (LONG)q; }
static LONG grow(WORD v, WORD t) { return (LONG)v * t; }
/* the pixel or line that the last tick lies in, also if it is not the whole of it: DblPAL's overscan ends so */
static WORD last(LONG t, WORD x) { return t < 0 ? shrink(t + 1, x) - 1 : shrink(t, x); }
static void pixels(struct Rectangle *p, const LONG *t, WORD x, WORD y) { p->MinX = shrink(t[0], x); p->MinY = shrink(t[1], y); p->MaxX = last(t[2], x); p->MaxY = last(t[3], y); }
static void ticks(LONG *t, const struct Rectangle *p, WORD x, WORD y) { t[0] = grow(p->MinX, x); t[1] = grow(p->MinY, y); t[2] = grow(p->MaxX + 1, x) - 1; t[3] = grow(p->MaxY + 1, y) - 1; }
static BOOL disp(struct GfxBase *GfxBase, Record *r, struct DisplayInfo *d) { struct QueryHeader *q = g_chunk(r, DTAG_DISP); if (q) { copy(d, q, 40); clear((UBYTE *)d + 40, sizeof(*d) - 40); d->RedBits = d->GreenBits = d->BlueBits = AGA ? 8 : 4; }     /* what comes behind the 40 bytes is the way to the next piece */ else if (r->mine == MINE) info(GfxBase, r, d); else return FALSE; return TRUE; }
/* the largest overscan is what the beam can reach: with the view further left it begins and ends further right in the view */
static void reach(const Beam *b, const Record *r, LONG *to, const LONG *from, WORD sign)
{
    LONG x = 0, y = 0; if (b) { x = grow(b->usual.x - b->view.x, 44); y = grow(b->usual.y - b->view.y, NUMBER(r->id) == 1 ? 52 : 44); if (sign < 0) x = -x, y = -y; } to[0] = from[0] + x; to[1] = from[1] + y; to[2] = from[2] + x; to[3] = from[3] + y;
}
static BOOL dims(struct GfxBase *GfxBase, Record *r, struct DimensionInfo *d, struct DisplayInfo *i)
{
    LONG t[4];
    Size s, *p = (Size *)g_chunk(r, DTAG_DIMS); Beam *b = (Beam *)g_chunk(r, DTAG_MNTR); WORD x, y; if (!p) { if (r->mine != MINE) return FALSE; size(GfxBase, r, p = &s); } if (!disp(GfxBase, r, i)) return FALSE; x = i->Resolution.x; y = i->Resolution.y; clear(d, sizeof(*d)); copy(d, p, 26);
    pixels(&d->Nominal, p->at[0], x, y); reach(b, r, t, p->at[1], 1); pixels(&d->MaxOScan, t, x, y); reach(b, r, t, p->at[2], 1); pixels(&d->VideoOScan, t, x, y); if (b) { pixels(&d->TxtOScan, b->text, x, y); pixels(&d->StdOScan, b->std, x, y); } return TRUE;
}
/* only whole rectangles are given out */
static UWORD whole(UWORD n) { return n < 26 ? n : n >= 66 ? 66 : 26 + (n - 26 & ~7); }
static struct VecInfo *vec(const struct ViewPort *vp) { const struct ColorMap *cm = vp ? vp->ColorMap : NULL; Record *r; if (!cm || cm->Type < COLORMAP_TYPE_V36 || !(r = cm->NormalDisplayInfo) && !(r = cm->CoerceDisplayInfo) || r->more == TAG_END) return NULL; return (struct VecInfo *)g_chunk(r, DTAG_VEC); }
APTR *g_card(const struct ViewPort *vp) { struct VecInfo *v = vec(vp); return v ? v->Vec : NULL; }
APTR g_carddata(const struct ViewPort *vp) { struct VecInfo *v = vec(vp); return v ? v->Data : NULL; }
ULONG g_GetDisplayInfoData(register Record *x0 R(a0), register UBYTE *x1 R(a1), register ULONG x2 R(d0), register ULONG x3 R(d1), register ULONG x4 R(d2), register struct GfxBase *x5 R(a6))
{
    Record *r = x0; UBYTE *buf = x1; ULONG n = x2, tag = x3, id = x4, len = 0; struct GfxBase *GfxBase = x5; union { struct DisplayInfo d; struct DimensionInfo m; ULONG vec[10]; } u; struct DisplayInfo i; const void *from = &u; Forbid();
    if (r || (r = find(GfxBase, id))) {
        if (tag == DTAG_DISP) { if (disp(GfxBase, r, &u.d)) len = sizeof(u.d) - 8; } else if (tag == DTAG_DIMS) { if (dims(GfxBase, r, &u.m, &i)) len = whole(n > 66 ? 66 : n); }
        else if ((from = g_chunk(r, tag))) len = 16 + 8 * (ULONG)(UWORD)((struct QueryHeader *)from)->Length;
        else if (tag == DTAG_VEC && r->mine == MINE) { UWORD m = r->id, k = fine(m), scan = m & DOUBLESCAN; clear(&u, sizeof(u)); u.vec[0] = tag; u.vec[1] = r->id; u.vec[2] = TAG_SKIP; u.vec[3] = 2; from = &u; len = 32;
            ((struct VecInfo *)&u)->Type = scan ? m & EXTRA_HALFBRITE ? 0x20 : m & HAM ? k ? 0x21 : 0x1f : 0x1e : m & EXTRA_HALFBRITE ? k ? 0x19 + k : 6 : m & HAM ? 3 + k : m & PFBA ? 10 + k : m & DUALPF ? 7 + k : k; } }
    if (n > len) n = len; if (from) copy(buf, from, n); Permit(); return n;
}
/* the overscan in pixels is also kept in the record */
static void scan(struct GfxBase *GfxBase, Record *r) { struct DimensionInfo m; struct DisplayInfo i; if (!dims(GfxBase, r, &m, &i)) return; r->scan = m.VideoOScan; }
/* private: a piece of data behind those that a record has; the monitor's own to the monitor */
ULONG g_AddDisplayInfoData(register Record *x0 R(a0), register const struct QueryHeader *x1 R(a1), register ULONG x2 R(d0), register ULONG x3 R(d1), register ULONG x4 R(d2), register struct GfxBase *x5 R(a6))
{
    Record *r = x0, *o = r; const struct QueryHeader *q = x1; ULONG n = x2, tag = x3, len, *p, *t; struct GfxBase *GfxBase = x5; if (!q) return 0; Forbid(); if (!r && !(r = o = find(GfxBase, x4))) { Permit(); return 0; } if (tag == DTAG_MNTR && r->parent) o = r->parent;
    len = 16 + 8 * (ULONG)(UWORD)q->Length; if (!(p = AllocVec((n > len ? n : len) + 8, MEMF_PUBLIC | MEMF_CLEAR))) { Permit(); return 0; } copy(p, q, n < len ? n : len); p[1] = r->id; if (tag == DTAG_DISP && n > 48) n = 48;
    for (t = &o->more; ; ) { if (t[0] == TAG_END) break; if (t[0] == TAG_MORE) { if (!t[1]) break; t = (ULONG *)t[1]; } else if (t[2] == TAG_SKIP) t += 4 + 2 * (UWORD)t[3]; else break; } t[1] = (ULONG)p; t[0] = TAG_MORE;
    if (tag == DTAG_DISP) r->bits = *(ULONG *)((struct DisplayInfo *)p)->pad; if (tag == DTAG_DISP || tag == DTAG_DIMS) scan(GfxBase, r); Permit(); return n;
}
/* private: changes what there is */
ULONG g_SetDisplayInfoData(register Record *x0 R(a0), register const UBYTE *x1 R(a1), register ULONG x2 R(d0), register ULONG x3 R(d1), register ULONG x4 R(d2), register struct GfxBase *x5 R(a6))
{
    Record *r = x0; const UBYTE *buf = x1; ULONG n = x2, tag = x3, len = 0; struct GfxBase *GfxBase = x5; struct QueryHeader *q; Forbid(); if (!r && !(r = find(GfxBase, x4))) { Permit(); return 0; }
    if (!(q = g_chunk(r, tag)) && r->mine == MINE) { if (tag == DTAG_DISP) { struct DisplayInfo d; info(GfxBase, r, &d); g_AddDisplayInfoData(r, &d.Header, sizeof(d), tag, 0, GfxBase); } else if (tag == DTAG_DIMS) { Size s; size(GfxBase, r, &s); g_AddDisplayInfoData(r, &s.h, sizeof(s), tag, 0, GfxBase); } else if (tag == DTAG_VEC) { struct VecInfo v; g_GetDisplayInfoData(r, (UBYTE *)&v, sizeof(v), tag, 0, GfxBase); g_AddDisplayInfoData(r, &v.Header, 32, tag, 0, GfxBase); } q = g_chunk(r, tag); }
    if (q) { if (tag == DTAG_DIMS) { struct DimensionInfo d; struct DisplayInfo i; if (dims(GfxBase, r, &d, &i)) { Size *s = (Size *)q; Beam *b = (Beam *)g_chunk(r, DTAG_MNTR); WORD x = i.Resolution.x, y = i.Resolution.y; struct DimensionInfo was = d; len = whole(n > 66 ? 66 : n); copy(&d, buf, len); copy(s, &d, 26);
                #define NEW(f) (((ULONG *)&was.f)[0] != ((ULONG *)&d.f)[0] || ((ULONG *)&was.f)[1] != ((ULONG *)&d.f)[1])
                if (NEW(Nominal)) ticks(s->at[0], &d.Nominal, x, y); if (NEW(MaxOScan)) { ticks(s->at[1], &d.MaxOScan, x, y); reach(b, r, s->at[1], s->at[1], -1); } if (NEW(VideoOScan)) { ticks(s->at[2], &d.VideoOScan, x, y); reach(b, r, s->at[2], s->at[2], -1); } if (b && NEW(TxtOScan)) ticks(b->text, &d.TxtOScan, x, y); if (b && NEW(StdOScan)) ticks(b->std, &d.StdOScan, x, y); } }
        else { len = 16 + 8 * (ULONG)(UWORD)q->Length; if (n < len) len = n; copy(q, buf, len); if (tag == DTAG_DISP && n > len) len = n < 48 ? n : 48; if (tag == DTAG_MNTR && len > 68) len = 68; } if (tag == DTAG_DISP || tag == DTAG_DIMS) scan(GfxBase, r); if (tag == DTAG_MNTR) for (r = r->parent && r->parent->id ? r->parent->child : r->child; r; r = r->next) scan(GfxBase, r); }
    Permit(); return len;
}
ULONG g_ModeNotAvailable(register ULONG x0 R(d0), register struct GfxBase *x1 R(a6)) { ULONG id = x0; struct GfxBase *GfxBase = x1; struct DisplayInfo d; Record *r; ULONG n = ~0; Forbid(); if ((r = find(GfxBase, id)) && disp(GfxBase, r, &d)) n = d.NotAvailable; Permit(); return n; }
ULONG g_GetVPModeID(register struct ViewPort *x0 R(a0), register struct GfxBase *x1 R(a6)) { struct ViewPort *vp = x0; struct ColorMap *cm = vp ? vp->ColorMap : NULL; if (!cm) return INVALID_ID; if (cm->VPModeID != INVALID_ID) return cm->VPModeID; return cm->NormalDisplayInfo ? ((Record *)cm->NormalDisplayInfo)->id : INVALID_ID; }
/* the mode as the hardware has to know it: DblPAL's "lores" has pixels of 70 ns and doubled lines. The database says it; somebody who changed the viewport's bits afterwards gets what they stand for */
#define SHAPE (HIRES | SHIRES | LACE | DOUBLESCAN)
UWORD g_hardware(const struct ViewPort *vp)
{
    UWORD m = vp->Modes, b; const Record *r = vp->ColorMap ? vp->ColorMap->NormalDisplayInfo : NULL; if (!r || ((UWORD)r->id & SHAPE) != (m & SHAPE)) return m; b = r->bits; m &= ~SHAPE; if (b & SHIRES) m |= HIRES | SHIRES; else m |= b & HIRES; return m | b & (LACE | DOUBLESCAN);
}
ULONG g_SetChipRev(register ULONG x0 R(d0), register struct GfxBase *x1 R(a6))
{
    ULONG want = x0; struct GfxBase *GfxBase = x1; Record *m; UBYTE have = g_chips() & GfxBase->WantChips, was = GfxBase->ChipRevBits0, now = have & want; if (was & GFXF_AA_LISA) now |= was; now |= was & GFXF_AA_MLISA; if (!now) now = was; Forbid(); GfxBase->ChipRevBits0 = now; if (ROOT) for (m = ROOT->child; m; m = m->next) if (m->child && m->child->mine == MINE) modes(GfxBase, m, m->child->absent); Permit(); return now;
}

/* ---- which mode suits best ---- */
static ULONG apart(ULONG a, ULONG b) { return a > b ? a - b : b - a; }
/* a / b, rounded down, with 8 bits behind the point; the exact quotient does not matter, only which one is nearer */
static ULONG ratio(UWORD a, UWORD b) { ULONG q; UWORD r, i; if (!b) b = 1; q = a / b; r = a % b; for (i = 0; i < 12; i++) { ULONG t = (ULONG)r << 1; q <<= 1; if (t >= b) q |= 1, t -= b; r = t; } return q; }
typedef struct { ULONG must, not, mon; UWORD w, h, dw, dh; UBYTE depth, red, green, blue; } Wish;
static ULONG best(struct GfxBase *GfxBase, const Wish *w)
{
    Record *m, *r; ULONG id = INVALID_ID, near = 0, off = 0, want = ratio(w->w, w->h); Forbid(); for (m = ROOT ? ROOT->child->next : NULL; m; m = m->next) for (r = m->child; r; r = r->next) {
        struct DisplayInfo i; struct DimensionInfo d; ULONG a, b; UWORD x, y; if (w->mon != INVALID_ID && (w->mon ? m->id != w->mon : m->id != GfxBase->monitor_id) || !dims(GfxBase, r, &d, &i) || i.NotAvailable || (i.PropertyFlags & w->must) != w->must || i.PropertyFlags & w->not || d.MaxDepth < w->depth || i.RedBits < w->red || i.GreenBits < w->green || i.BlueBits < w->blue) continue;
        x = d.Nominal.MaxX - d.Nominal.MinX + 1; y = d.Nominal.MaxY - d.Nominal.MinY + 1; a = apart(ratio(x, y), want); b = apart(x, w->dw) + apart(y, w->dh); if (id == INVALID_ID || a < near || a == near && b < off) { near = a; off = b; id = r->id; } }
    Permit(); return id;
}
static void source(struct GfxBase *GfxBase, ULONG id, Wish *w, BOOL size)
{
    Record *r; struct DisplayInfo i; struct DimensionInfo d; Forbid(); if (id != INVALID_ID && (r = find(GfxBase, id)) && dims(GfxBase, r, &d, &i)) { w->must |= i.PropertyFlags & SPECIAL; if (size) { w->w = d.Nominal.MaxX - d.Nominal.MinX + 1; w->h = d.Nominal.MaxY - d.Nominal.MinY + 1; } } Permit();
}
static UWORD deep(const struct ViewPort *vp) { return vp->RasInfo && vp->RasInfo->BitMap ? vp->RasInfo->BitMap->Depth : 1; }
ULONG g_BestModeIDA(register struct TagItem *x0 R(a0), register struct GfxBase *x1 R(a6))
{
    struct TagItem *t = x0, *q; struct GfxBase *GfxBase = x1; ULONG v[13]; UWORD k; UWORD set = 0; Wish w; ULONG id; struct ViewPort *vp;
    while ((q = g_nexttag(&t))) if ((k = q->ti_Tag - BIDTAG_DIPFMustHave) < 13 && q->ti_Tag - BIDTAG_DIPFMustHave < 13) v[(ULONG)k] = q->ti_Data, set |= 1 << k;
    #define HAS(n) (set & 1 << (n) - BIDTAG_DIPFMustHave)
    #define VAL(n, e) (HAS(n) ? v[(n) - BIDTAG_DIPFMustHave] : (e))
    w.must = VAL(BIDTAG_DIPFMustHave, 0); w.not = VAL(BIDTAG_DIPFMustNotHave, SPECIAL); w.w = 640; w.h = 200; w.depth = 1; vp = (struct ViewPort *)VAL(BIDTAG_ViewPort, 0); if (vp) { w.w = vp->DWidth; w.h = vp->DHeight; w.depth = deep(vp); if (!HAS(BIDTAG_SourceID)) source(GfxBase, g_GetVPModeID(vp, GfxBase), &w, FALSE); } if (HAS(BIDTAG_SourceID)) source(GfxBase, v[BIDTAG_SourceID - BIDTAG_DIPFMustHave], &w, TRUE); w.not &= ~w.must;
    w.w = VAL(BIDTAG_NominalWidth, w.w); w.h = VAL(BIDTAG_NominalHeight, w.h); w.dw = VAL(BIDTAG_DesiredWidth, w.w); w.dh = VAL(BIDTAG_DesiredHeight, w.h); w.depth = VAL(BIDTAG_Depth, w.depth); w.red = VAL(BIDTAG_RedBits, 4); w.green = VAL(BIDTAG_GreenBits, 4); w.blue = VAL(BIDTAG_BlueBits, 4); id = VAL(BIDTAG_MonitorID, INVALID_ID); w.mon = id == INVALID_ID ? id : NUMBER(id);
    /* a plain default monitor gets the short number, as the first modes in the list have */
    id = best(GfxBase, &w); if (id != INVALID_ID && NUMBER(id) == GfxBase->monitor_id && (w.mon == INVALID_ID || !w.mon)) id = (UWORD)id & ~0x1000; return id;
}
ULONG g_CoerceMode(register struct ViewPort *x0 R(a0), register ULONG x1 R(d0), register ULONG x2 R(d1), register struct GfxBase *x3 R(a6))
{
    struct ViewPort *vp = x0; ULONG mon = x1, flags = x2, from; struct GfxBase *GfxBase = x3; Wish w; Record *r; if (!vp) return INVALID_ID; from = g_GetVPModeID(vp, GfxBase);
    /* already there: it stays as it is */
    if (from != INVALID_ID && (NUMBER(from) == NUMBER(mon) || !NUMBER(mon) && NUMBER(from) == GfxBase->monitor_id) && (r = g_FindDisplayInfo(from, GfxBase)) && !g_ModeNotAvailable(from, GfxBase)) return NUMBER(mon) ? r->id : (UWORD)r->id & ~0x1000;
    w.must = 0; w.not = SPECIAL; w.w = vp->DWidth; w.h = vp->DHeight; w.depth = deep(vp); w.red = w.green = w.blue = 4; w.mon = NUMBER(mon); source(GfxBase, from, &w, FALSE); if (flags & AVOID_FLICKER) w.not |= DIPF_IS_LACE; w.not &= ~w.must; w.dw = w.w; w.dh = w.h; if (!(flags & PRESERVE_COLORS)) { ULONG id = best(GfxBase, &w); if (id == INVALID_ID) w.depth = 1; else return NUMBER(mon) ? id : (UWORD)id & ~0x1000; }
    from = best(GfxBase, &w); return from == INVALID_ID || NUMBER(mon) ? from : (UWORD)from & ~0x1000;
}
