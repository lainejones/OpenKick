/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: monitors, and VideoControl with everything it keeps in a colour map */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxnodes.h>
#include <graphics/displayinfo.h>
#include <graphics/videocontrol.h>
#include <hardware/custom.h>
#include "graphics.h"
#include "view.h"
#define hw ((volatile struct Custom *)0xdff000)
typedef struct { struct QueryHeader h; struct MonitorSpec *spec; } Beam;

/* ---- monitors ---- */
/* what the chips say about themselves. The old Denise answers with whatever the bus holds */
UBYTE g_chips(void)
{
    UBYTE r = 0, a = hw->vposr >> 8 & 0x7f, d = hw->deniseid, i; for (i = 0; i < 16; i++) { (void)hw->joy0dat; if ((UBYTE)hw->deniseid != d) d = 0xff; } if (a & 0x20) r |= GFXF_HR_AGNUS; if (d == 0xfc || d == 0xf8) r |= GFXF_HR_DENISE; if ((a & 0x2f) >= 0x22) { r |= GFXF_AA_ALICE; if (d == 0xf8) r |= GFXF_AA_LISA | GFXF_AA_MLISA; } return r;
}
const struct MonitorSpec *g_monitor(struct GfxBase *GfxBase, const struct View *view)
{
    if (view && view->Modes & EXTEND_VSTRUCT) { struct ViewExtra *e = (struct ViewExtra *)g_GfxLookUp((APTR)view, GfxBase); if (e && e->Monitor) return e->Monitor; } return GfxBase->default_monitor;
}
static LONG same(const char *a, const char *b) { while (*a == *b) { if (!*a) return TRUE; a++; b++; } return FALSE; }
struct MonitorSpec *g_OpenMonitor(register const char *x0 R(a1), register ULONG x1 R(d0), register struct GfxBase *x2 R(a6))
{
    const char *name = x0; ULONG id = x1; struct GfxBase *GfxBase = x2; struct MonitorSpec *m = NULL; struct Node *n; if (GfxBase->MonitorListSemaphore) ObtainSemaphore(GfxBase->MonitorListSemaphore);
    if (name) { if (same(name, DEFAULT_MONITOR_NAME)) m = GfxBase->default_monitor; else for (n = GfxBase->MonitorList.lh_Head; n->ln_Succ; n = n->ln_Succ) if (n->ln_Name && same(n->ln_Name, name)) { m = (struct MonitorSpec *)n; break; } }
    else { Record *r = g_FindDisplayInfo(id, GfxBase); Beam *b = r ? (Beam *)g_chunk(r, DTAG_MNTR) : NULL; if (b) m = b->spec; } if (m) m->ms_OpenCount++; if (GfxBase->MonitorListSemaphore) ReleaseSemaphore(GfxBase->MonitorListSemaphore); return m;
}
LONG g_CloseMonitor(register struct MonitorSpec *x0 R(a0), register struct GfxBase *x1 R(a6)) { struct MonitorSpec *m = x0; (void)x1; if (!m) return TRUE; Forbid(); m->ms_OpenCount--; Permit(); return FALSE; }
static LONG point(register struct MonitorSpec *m R(a0), register const Point *from R(a1), register UWORD way R(d0), register Point *to R(a2)) { *to = *from; return 0; }
static LONG reach(const struct MonitorSpec *m, struct Rectangle *r, ULONG id, UWORD most)
{
    UWORD step = id & HIRES ? id & 0x20 ? 4 : 8 : 16, x = m->total_colorclocks * 2; x = (x + step - 1 & ~(step - 1)) + 1; r->MinX = m->DeniseMinDisplayColumn; r->MinY = m->min_row; r->MaxX = x > most ? most : x; r->MaxY = m->total_rows; return 0;
}
static LONG maxoscan(register const struct MonitorSpec *x0 R(a0), register struct Rectangle *x1 R(a1), register ULONG x2 R(d0)) { const struct MonitorSpec *m = x0; return reach(m, x1, x2, m->DeniseMaxDisplayColumn); }
static LONG videoscan(register const struct MonitorSpec *x0 R(a0), register struct Rectangle *x1 R(a1), register ULONG x2 R(d0)) { return reach(x0, x1, x2, 464); }
static LONG nothing(void) { return 0; }
/* a monitor with lines of its own: the times in the record are colour clocks from the frame's beginning (vertical ones) and from the line's (horizontal) */
static UWORD row(UWORD clocks, UWORD line) { return line ? clocks / line : 0; }
LONG g_program(struct MonitorSpec *m)
{
    const struct SpecialMonitor *s = m->ms_Special; UWORD c = m->total_colorclocks, n = m->total_rows, a, b; if (!s) return 0; a = row(s->vblank.asi_Start, c); b = row(s->vblank.asi_Stop, c); a = a ? a - 1 : n + 1; b = b ? b - 1 : n;
    hw->htotal = c; hw->hbstrt = s->hblank.asi_Start; hw->hbstop = s->hblank.asi_Stop; hw->hsstrt = s->hsync.asi_Start; hw->hsstop = s->hsync.asi_Stop; hw->hcenter = s->hsync.asi_Start + (c >> 1); hw->vtotal = n; hw->vbstrt = a; hw->vbstop = b; hw->vsstrt = row(s->vsync.asi_Start, c); hw->vsstop = row(s->vsync.asi_Stop, c); return 0;
}
/* a function of the monitor's: what it is about on the stack and in a0, GfxBase in a6 */
ULONG g_hook(struct GfxBase *GfxBase, APTR f, APTR about)
{
    register struct GfxBase *a6 __asm("a6") = GfxBase; register APTR a0 __asm("a0") = about, a1 __asm("a1") = f; register ULONG d0 __asm("d0") = 0;
    __asm volatile ("move.l %0,-(%%sp)\n\tjsr (%1)\n\taddq.l #4,%%sp" : "+a" (a0), "+a" (a1), "+a" (a6), "+d" (d0) : : "d1", "cc", "memory"); return d0;
}
/* sets the chips to this monitor */
void g_beam(struct GfxBase *GfxBase, struct MonitorSpec *m)
{
    struct SpecialMonitor *s = m->ms_Special; if (s && s->do_monitor && m->ms_Flags & MSF_REQUEST_SPECIAL && GfxBase->ActiView) { UWORD c = m->total_colorclocks, a = row(s->vblank.asi_Start, c), b = row(s->vblank.asi_Stop, c); g_hook(GfxBase, (void *)s->do_monitor, m); GfxBase->MonitorVBlank.asi_Start = a ? a - 1 : m->total_rows; GfxBase->MonitorVBlank.asi_Stop = b ? b - 1 : m->total_rows; }
    if (GfxBase->ChipRevBits0 & GFXF_HR_AGNUS) hw->beamcon0 = m->BeamCon0;
}
void g_newmonitor(struct MonitorSpec *m) { m->ms_transform = m->ms_translate = m->ms_scale = (void *)point; m->ms_maxoscan = (void *)maxoscan; m->ms_videoscan = (void *)videoscan; m->ms_MrgCop = (void *)g_ownmerge; m->ms_LoadView = (void *)g_ownload; m->ms_xoffset = STANDARD_XOFFSET; }
/* xln_Init of a new monitor: PAL or NTSC as a start, what is special comes from whoever makes the monitor (the files in DEVS:Monitors call this first). PAL and NTSC at once is NTSC, neither too. The answer: the flags */
struct ExtendedNode *g_GfxNew(register ULONG x0 R(d0), register struct GfxBase *x1 R(a6));
LONG g_initmonitor(register struct MonitorSpec *x0 R(a0), register ULONG x1 R(d0))
{
    struct MonitorSpec *m = x0; UWORD flags = x1; BOOL pal; struct List *l = &m->DisplayInfoDataBase; if (flags & REQUEST_NTSC) flags &= ~REQUEST_PAL; pal = (flags & REQUEST_PAL) != 0;
    m->ms_Flags = flags; m->ratioh = m->ratiov = 1 << RATIO_FIXEDPART; m->total_rows = pal ? 312 : 262; m->total_colorclocks = 226; m->DeniseMaxDisplayColumn = 455; m->DeniseMinDisplayColumn = 93; m->BeamCon0 = pal ? 0x20 : 0; m->min_row = pal ? 29 : 21; m->ms_OpenCount = -1;
    m->ms_LegalView.MinX = m->ms_LegalView.MaxX = STANDARD_VIEW_X; m->ms_LegalView.MinY = m->ms_LegalView.MaxY = STANDARD_VIEW_Y; l->lh_Head = (struct Node *)&l->lh_Tail; l->lh_Tail = NULL; l->lh_TailPred = (struct Node *)&l->lh_Head; InitSemaphore(&m->DisplayInfoDataBaseSemaphore);
    /* with borders and signals of its own: the record for them, with 3.1's first values. A monitor file puts in its own */
    if (flags & REQUEST_SPECIAL) {
        struct GfxBase *GfxBase = (struct GfxBase *)m->ms_Node.xln_Library; struct SpecialMonitor *s = (struct SpecialMonitor *)g_GfxNew(SPECIAL_MONITOR_TYPE, GfxBase); m->BeamCon0 |= 0x1b8a; m->ms_Special = s;
        if (s) { s->hblank.asi_Start = 6; s->hblank.asi_Stop = 0x2c; s->vblank.asi_Start = 0x122; s->vblank.asi_Stop = 0x1066; s->hsync.asi_Start = 0xb; s->hsync.asi_Stop = 0x1c; s->vsync.asi_Start = 0x2a6; s->vsync.asi_Stop = 0x3aa; }
    }
    return flags;
}

/* ---- VideoControl ---- */
#define T(t) ((UBYTE)(t))
/* the tags that switch a bit in Flags: ask, on, off. What asks turns into one of the other two */
static const UBYTE bits[][4] = {
    { T(VTAG_CHROMAKEY_GET), T(VTAG_CHROMAKEY_SET), T(VTAG_CHROMAKEY_CLR), 0x01 }, { T(VTAG_BITPLANEKEY_GET), T(VTAG_BITPLANEKEY_SET), T(VTAG_BITPLANEKEY_CLR), 0x02 }, { T(VTAG_BORDERBLANK_GET), T(VTAG_BORDERBLANK_SET), T(VTAG_BORDERBLANK_CLR), 0x04 },
    { T(VTAG_BORDERNOTRANS_GET), T(VTAG_BORDERNOTRANS_SET), T(VTAG_BORDERNOTRANS_CLR), 0x08 }, { T(VTAG_BATCH_CM_GET), T(VTAG_BATCH_CM_SET), T(VTAG_BATCH_CM_CLR), 0x10 }, { T(VTAG_USERCLIP_GET), T(VTAG_USERCLIP_SET), T(VTAG_USERCLIP_CLR), 0x20 }, { T(VTAG_BORDERSPRITE_GET), T(VTAG_BORDERSPRITE_SET), T(VTAG_BORDERSPRITE_CLR), 0x40 } };
/* and those that keep a value: ask, set, where it is, how many bytes */
#define AT(f) ((UBYTE)(ULONG)&((struct ColorMap *)0)->f)
static const UBYTE values[][4] = {
    { T(VTAG_NORMAL_DISP_GET), T(VTAG_NORMAL_DISP_SET), AT(NormalDisplayInfo), 4 }, { T(VTAG_COERCE_DISP_GET), T(VTAG_COERCE_DISP_SET), AT(CoerceDisplayInfo), 4 }, { T(VTAG_VIEWPORTEXTRA_GET), T(VTAG_VIEWPORTEXTRA_SET), AT(cm_vpe), 4 }, { T(VTAG_CHROMA_PLANE_GET), T(VTAG_CHROMA_PLANE_SET), AT(TransparencyPlane), 1 },
    { T(VTAG_ATTACH_CM_GET), T(VTAG_ATTACH_CM_SET), AT(cm_vp), 4 }, { T(VTAG_BATCH_ITEMS_GET), T(VTAG_BATCH_ITEMS_SET), AT(cm_batch_items), 4 }, { T(VTAG_VPMODEID_GET), T(VTAG_VPMODEID_SET), AT(VPModeID), 4 }, { T(VTAG_PF1_BASE_GET), T(VTAG_PF1_BASE_SET), AT(Bp_1_base), 2 }, { T(VTAG_PF2_BASE_GET), T(VTAG_PF2_BASE_SET), AT(Bp_0_base), 2 },
    { T(VTAG_SPEVEN_BASE_GET), T(VTAG_SPEVEN_BASE_SET), AT(SpriteBase_Even), 2 }, { T(VTAG_SPODD_BASE_GET), T(VTAG_SPODD_BASE_SET), AT(SpriteBase_Odd), 2 }, { T(VTAG_SPRITERESN_GET), T(VTAG_SPRITERESN_SET), AT(SpriteResolution), 1 }, { T(VTAG_DEFSPRITERESN_GET), T(VTAG_DEFSPRITERESN_SET), AT(SpriteResDefault), 1 } };
ULONG g_VideoControl(register struct ColorMap *x0 R(a0), register struct TagItem *x1 R(a1), register struct GfxBase *x2 R(a6))
{
    struct ColorMap *cm = x0; struct TagItem *t = x1; ULONG *now = NULL; BOOL later = FALSE; if (!cm) return -1;
    while (t && t->ti_Tag != VTAG_END_CM) {
        ULONG tag = t->ti_Tag, d = t->ti_Data; UBYTE k = tag, i; UWORD *p; if (tag == VTAG_NEXTBUF_CM || tag == TAG_MORE) { t = (struct TagItem *)d; continue; } if (tag == TAG_SKIP) { t += d + 1; continue; } if ((tag & 0xffffff00) != 0x80000000) { t++; continue; }
        for (i = 0; i < sizeof(bits) / 4; i++) if (k == bits[(ULONG)i][0]) { t->ti_Tag = 0x80000000 | bits[(ULONG)i][cm->Flags & bits[(ULONG)i][3] ? 1 : 2]; if (tag == VTAG_CHROMAKEY_GET) t->ti_Data = 0; goto done; } else if (k == bits[(ULONG)i][1]) { cm->Flags |= bits[(ULONG)i][3]; goto changed; } else if (k == bits[(ULONG)i][2]) { cm->Flags &= ~bits[(ULONG)i][3]; goto changed; }
        for (i = 0; i < sizeof(values) / 4; i++) { UBYTE *v = (UBYTE *)cm + values[(ULONG)i][2], n = values[(ULONG)i][3]; if (k == values[(ULONG)i][0]) { t->ti_Tag = 0x80000000 | values[(ULONG)i][1]; t->ti_Data = n == 4 ? *(ULONG *)v : n == 2 ? *(UWORD *)v : *v; goto done; } if (k == values[(ULONG)i][1]) { if (tag == VTAG_CHROMA_PLANE_SET && d > 7 && d != -1 || tag == VTAG_ATTACH_CM_SET && !d) goto done; if (tag == VTAG_ATTACH_CM_SET) ((struct ViewPort *)d)->ColorMap = cm; if (n == 4) *(ULONG *)v = d; else if (n == 2) *(UWORD *)v = d; else *v = d; goto changed; } }
        switch (tag) {
            case VTAG_CHROMA_PEN_SET: case VTAG_CHROMA_PEN_CLR: if (d < cm->Count) { p = (UWORD *)cm->ColorTable + d; if (tag == VTAG_CHROMA_PEN_SET) *p |= 0x8000; else *p &= 0x7fff; } break;
            case VTAG_CHROMA_PEN_GET: t->ti_Tag = d < cm->Count && ((UWORD *)cm->ColorTable)[d] & 0x8000 ? VTAG_CHROMA_PEN_SET : VTAG_CHROMA_PEN_CLR; goto done;
            case VTAG_BATCH_ITEMS_ADD: { struct TagItem *b = cm->cm_batch_items; if (!b) { cm->cm_batch_items = (struct TagItem *)d; break; } for (;; b++) { if (b->ti_Tag == VTAG_NEXTBUF_CM && b->ti_Data) b = (struct TagItem *)b->ti_Data - 1; else if (b->ti_Tag == VTAG_END_CM || b->ti_Tag == VTAG_NEXTBUF_CM) break; } b->ti_Tag = VTAG_NEXTBUF_CM; b->ti_Data = d; break; }
            case VTAG_VPMODEID_CLR: cm->VPModeID = INVALID_ID; goto done;
            case VTAG_PF1_TO_SPRITEPRI_SET: case VTAG_PF2_TO_SPRITEPRI_SET: if (cm->cm_vp) { UBYTE s = tag == VTAG_PF1_TO_SPRITEPRI_SET ? 0 : 3; if (d > 7) d = 7; cm->cm_vp->SpritePriorities = cm->cm_vp->SpritePriorities & ~(7 << s) | (UBYTE)d << s; } break;
            case VTAG_PF1_TO_SPRITEPRI_GET: t->ti_Tag = VTAG_PF1_TO_SPRITEPRI_SET; if (cm->cm_vp) t->ti_Data = cm->cm_vp->SpritePriorities & 7; goto done;
            case VTAG_PF2_TO_SPRITEPRI_GET: t->ti_Tag = VTAG_PF2_TO_SPRITEPRI_SET; if (cm->cm_vp) t->ti_Data = cm->cm_vp->SpritePriorities >> 3 & 7; goto done;
            case VTAG_IMMEDIATE: now = (ULONG *)d; goto done;
            case VTAG_FULLPALETTE_SET: cm->AuxFlags |= 1; break; case VTAG_FULLPALETTE_CLR: cm->AuxFlags &= ~1; break; case VTAG_FULLPALETTE_GET: t->ti_Tag = VTAG_FULLPALETTE_SET; t->ti_Data = cm->AuxFlags & 1; goto done;
            case VC_IntermediateCLUpdate: if (d) cm->AuxFlags &= ~2; else cm->AuxFlags |= 2; goto done; case VC_NoColorPaletteLoad: if (d) cm->AuxFlags |= 4; else cm->AuxFlags &= ~4; break; case VC_DUALPF_Disable: if (d) cm->AuxFlags |= 8; else cm->AuxFlags &= ~8; break;
            case VC_IntermediateCLUpdate_Query: if (d) *(ULONG *)d = cm->AuxFlags & 2 ? 0 : -1; goto done; case VC_NoColorPaletteLoad_Query: if (d) *(ULONG *)d = cm->AuxFlags & 4 ? -1 : 0; goto done; case VC_DUALPF_Disable_Query: if (d) *(ULONG *)d = cm->AuxFlags & 8 ? -1 : 0; goto done;
            default: goto done; }
changed: later = TRUE; done: t++; }
    /* the flag stays set as long as MakeVPort has something to do */
    if (now && !later) *now = 0; return 0;
}
