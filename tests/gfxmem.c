/* SPDX-License-Identifier: MPL-2.0 */
/* gfxmem: which of exec's calls graphics.library takes its memory from, and with which sizes. Picasso96 and others make such structures themselves and let graphics free them, or the other way round */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/copper.h>
#include <graphics/displayinfo.h>
#include <graphics/videocontrol.h>
#include <hardware/custom.h>
#include <graphics/scale.h>
#include <stdio.h>
#define N 6
static const WORD lvo[N] = { -198, -210, -684, -690, -186, -192 }; static const char *name[N] = { "AllocMem", "FreeMem", "AllocVec", "FreeVec", "Allocate", "Deallocate" };
ULONG old[N]; static char log[4000]; static WORD on; static struct Task *me; static BOOL run;
void note(ULONG id, ULONG *r) { if (!run || on > 3900 || FindTask(NULL) != me) return; on += sprintf(log + on, " %s", name[id]); if (id == 0 || id == 2) on += sprintf(log + on, "(%ld,%lx)", r[0], r[1]); else if (id == 1) on += sprintf(log + on, "(%ld%s)", r[0], r[3] ? "" : ",NULL"); else if (id == 3) on += sprintf(log + on, "%s", r[3] ? "" : "(NULL)"); }
#define STUB(i) "_s" #i ": movem.l d0-d1/a0-a1/a6,-(sp); move.l sp,-(sp); pea " #i "; jsr _note; addq.l #8,sp; movem.l (sp)+,d0-d1/a0-a1/a6; move.l _old+4*" #i ",-(sp); rts\n"
__asm("	.text\n	.even\n" STUB(0) STUB(1) STUB(2) STUB(3) STUB(4) STUB(5));
extern void s0(), s1(), s2(), s3(), s4(), s5(); static void (*stub[N])() = { s0, s1, s2, s3, s4, s5 };
static void tell(const char *what) { run = FALSE; printf("%s:%s\n", what, on ? log : " nothing"); fflush(stdout); on = 0; log[0] = 0; run = TRUE; }
#define T(w, x) { run = TRUE; x; run = FALSE; tell(w); }
extern struct Custom custom;
int main(void)
{
    static struct View v, v2; static struct ViewPort vp; static struct RasInfo ri; struct BitMap *b; struct ColorMap *cm; struct ViewExtra *ve; struct ViewPortExtra *vpe; static struct UCopList *u; struct DBufInfo *d; struct Region *rg; struct Rectangle r = { 1, 1, 9, 9 }; struct TagItem t[4]; WORD i; static UWORD cl[4]; struct ExtSprite *es; PLANEPTR p;
    me = FindTask(NULL); Forbid(); for (i = 0; i < N; i++) old[i] = (ULONG)SetFunction((struct Library *)SysBase, lvo[i], (ULONG (*)())stub[i]); CacheClearU(); Permit();
    InitView(&v); InitVPort(&vp); T("AllocBitMap", b = AllocBitMap(320, 100, 2, BMF_CLEAR, NULL)) T("GetColorMap 4", cm = GetColorMap(4)) T("GfxNew view", ve = GfxNew(VIEW_EXTRA_TYPE)) T("GfxNew viewport", vpe = GfxNew(VIEWPORT_EXTRA_TYPE)) T("GfxAssociate", GfxAssociate(&v, ve)) v.Modes |= EXTEND_VSTRUCT; ve->Monitor = OpenMonitor(NULL, 0x29000);
    ri.BitMap = b; vp.RasInfo = &ri; vp.DWidth = 320; vp.DHeight = 100; v.ViewPort = &vp; t[0].ti_Tag = VTAG_ATTACH_CM_SET; t[0].ti_Data = (ULONG)&vp; t[1].ti_Tag = VTAG_VIEWPORTEXTRA_SET; t[1].ti_Data = (ULONG)vpe; t[2].ti_Tag = VTAG_NORMAL_DISP_SET; t[2].ti_Data = (ULONG)FindDisplayInfo(0x29000); t[3].ti_Tag = VTAG_END_CM; T("VideoControl", VideoControl(cm, t))
    T("MakeVPort", printf("%ld\n", MakeVPort(&v, &vp))) if (vp.DspIns) printf("DspIns max %d count %d, SprIns %s, ClrIns %s\n", 0, 0, vp.SprIns ? "yes" : "no", vp.ClrIns ? "yes" : "no"); T("MakeVPort again", MakeVPort(&v, &vp)) T("MrgCop", MrgCop(&v)) printf("LOF max %d\n", v.LOFCprList->MaxCount); T("MrgCop again", MrgCop(&v))
    u = AllocMem(sizeof(*u), MEMF_PUBLIC | MEMF_CLEAR); T("UCopperListInit 5", UCopperListInit(u, 5)) CWait(u, 10, 0); CBump(u); CMove(u, custom.color[0], 0xf00); CBump(u); CWait(u, 10000, 255); vp.UCopIns = u; T("MakeVPort user", MakeVPort(&v, &vp)) T("MrgCop user", MrgCop(&v)) v.Modes |= LACE; vp.Modes |= LACE; T("MakeVPort lace", MakeVPort(&v, &vp)) T("MrgCop lace", MrgCop(&v)) printf("LOF max %d SHF max %d\n", v.LOFCprList->MaxCount, v.SHFCprList ? v.SHFCprList->MaxCount : 0);
    T("FreeVPortCopLists", FreeVPortCopLists(&vp)) T("FreeCprList LOF", FreeCprList(v.LOFCprList)) T("FreeCprList SHF", FreeCprList(v.SHFCprList)) T("FreeCprList NULL", FreeCprList(NULL)) T("FreeCopList NULL", FreeCopList(NULL)) v.LOFCprList = v.SHFCprList = NULL;
    T("AllocDBufInfo", d = AllocDBufInfo(&vp)) T("FreeDBufInfo", FreeDBufInfo(d)) T("GfxFree view", GfxFree((struct ExtendedNode *)ve)) T("FreeColorMap", FreeColorMap(cm)) T("GetColorMap 32", cm = GetColorMap(32)) T("AttachPalExtra", AttachPalExtra(cm, &vp)) T("FreeColorMap", FreeColorMap(cm)) T("GetColorMap 256", cm = GetColorMap(256)) T("FreeColorMap", FreeColorMap(cm)) T("GfxFree viewport", GfxFree((struct ExtendedNode *)vpe))
    T("GfxNew monitor", ve = GfxNew(MONITOR_SPEC_TYPE)) T("GfxFree monitor", GfxFree((struct ExtendedNode *)ve)) T("GfxNew special", ve = GfxNew(SPECIAL_MONITOR_TYPE)) T("GfxFree special", GfxFree((struct ExtendedNode *)ve)) T("NewRegion", rg = NewRegion()) T("OrRectRegion", OrRectRegion(rg, &r)) T("ClearRegion", ClearRegion(rg)) T("DisposeRegion", DisposeRegion(rg)) T("AllocRaster", p = AllocRaster(320, 10)) T("FreeRaster", FreeRaster(p, 320, 10)) T("AllocSpriteData", es = AllocSpriteData(b, TAG_END)) T("FreeSpriteData", FreeSpriteData(es)) T("FreeBitMap", FreeBitMap(b))
    T("displayable, interleaved", b = AllocBitMap(320, 100, 2, BMF_DISPLAYABLE | BMF_INTERLEAVED, NULL)) T("FreeBitMap", FreeBitMap(b)) (void)cl; (void)v2;
    run = FALSE; Forbid(); for (i = 0; i < N; i++) SetFunction((struct Library *)SysBase, lvo[i], (ULONG (*)())old[i]); CacheClearU(); Permit(); WaitTOF(); printf("done\n"); return 0;
}
