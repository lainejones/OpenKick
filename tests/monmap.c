#include <hardware/intbits.h>
/* SPDX-License-Identifier: MPL-2.0 */
/* monmap ID [ID ...]: shows a view with each mode for some frames and tells what LoadView changed in GfxBase and in the list the copper starts with. monmap wait ID: leaves it on for 20 seconds */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxnodes.h>
#include <graphics/view.h>
#include <graphics/monitor.h>
#include <graphics/videocontrol.h>
#include <graphics/displayinfo.h>
#include <graphics/copper.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct GfxBase *GfxBase;
#ifdef OURS
#include "gfxcopy.h"
#endif
LONG g_program(struct MonitorSpec *);
static UWORD was[600], old[400]; static UBYTE *mem;
static void what(const char *n)
{
    UWORD *g = (UWORD *)((UBYTE *)GfxBase + 34), *c = (UWORD *)GfxBase->copinit; int i, k = sizeof(struct copinit) / 2, m = (sizeof(struct GfxBase) - 34) / 2; printf("%s\n  base", n);
    for (i = 0; i < m; i++) if (g[i] != old[i]) { int o = 34 + 2 * i; if (o != 62 && o != 206 && o != 0xce) printf(" %x:%04x", o, g[i]); } printf("\n  cop "); for (i = 0; i < k; i++) if (c[i] != was[i]) printf(" %d:%04x", i, c[i]); printf("\n"); CopyMem(g, old, 2 * m); CopyMem(c, was, 2 * k);
}
static void one(ULONG id, int secs)
{
    struct View v, *o = GfxBase->ActiView; struct ViewPort vp; struct RasInfo ri; struct BitMap bm; struct ColorMap *cm; struct ViewExtra *ve; struct ViewPortExtra *vx; struct DimensionInfo d; struct MonitorInfo mi; struct DisplayInfo di; APTR h = FindDisplayInfo(id); struct TagItem t[5]; int i, w, hh, wd;
    if (!h || !GetDisplayInfoData(h, (UBYTE *)&d, sizeof(d), DTAG_DIMS, 0) || !GetDisplayInfoData(h, (UBYTE *)&di, sizeof(di), DTAG_DISP, 0)) { printf("%lx unknown\n", id); return; } GetDisplayInfoData(h, (UBYTE *)&mi, sizeof(mi), DTAG_MNTR, 0); w = d.Nominal.MaxX + 1; hh = d.Nominal.MaxY + 1; wd = (w + 63) / 64 * 8; if (hh > 480) hh = 480;
    InitView(&v); InitVPort(&vp); ve = (struct ViewExtra *)GfxNew(VIEW_EXTRA_TYPE); vx = (struct ViewPortExtra *)GfxNew(VIEWPORT_EXTRA_TYPE); GfxAssociate(&v, (struct ExtendedNode *)ve); v.Modes |= EXTEND_VSTRUCT; ve->Monitor = OpenMonitor(NULL, id); v.DxOffset = mi.ViewPosition.x; v.DyOffset = mi.ViewPosition.y;
    InitBitMap(&bm, 1, wd * 8, hh); bm.Planes[0] = mem; for (i = 0; i < wd * hh; i++) mem[i] = i / wd & 8 ? 0xf0 : 0x0f; ri.Next = NULL; ri.BitMap = &bm; ri.RxOffset = ri.RyOffset = 0; vp.RasInfo = &ri; vp.DWidth = w; vp.DHeight = hh; vp.Modes = id & 0xffff; if (id & 4) v.Modes |= LACE; v.ViewPort = &vp;
    cm = GetColorMap(4); SetRGB4CM(cm, 0, 0, 0, 8); SetRGB4CM(cm, 1, 15, 15, 0); t[0].ti_Tag = VTAG_ATTACH_CM_SET; t[0].ti_Data = (ULONG)&vp; t[1].ti_Tag = VTAG_NORMAL_DISP_SET; t[1].ti_Data = (ULONG)h; t[2].ti_Tag = VTAG_VIEWPORTEXTRA_SET; t[2].ti_Data = (ULONG)vx; t[3].ti_Tag = VTAG_END_CM; vx->DisplayClip = d.Nominal; GfxAssociate(&vp, (struct ExtendedNode *)vx); VideoControl(cm, t);
    i = MakeVPort(&v, &vp); printf("%lx: %d x %d at %d,%d on %s, clear %d, make %ld, merge %ld\n", id, w, hh, v.DxOffset, v.DyOffset, ve->Monitor ? ve->Monitor->ms_Node.xln_Name : "nothing", vx->Flags, (LONG)i, MrgCop(&v)); 
#ifdef OURS
    /* 3.1 made the record: its routine works with its own library only */
    { struct SpecialMonitor *s = ve->Monitor ? ve->Monitor->ms_Special : NULL; if (s) s->do_monitor = g_program; }
#endif
    LoadView(&v); what(" at once"); WaitTOF(); what(" after one frame"); for (i = 0; i < 3; i++) WaitTOF(); what(" after four"); for (i = 0; i < secs * 50; i++) WaitTOF();
    LoadView(NULL); what(" nothing"); WaitTOF(); WaitTOF(); what(" after two frames"); LoadView(o); what(" the old one"); for (i = 0; i < 3; i++) WaitTOF(); what(" after three frames");
    FreeVPortCopLists(&vp); if (v.LOFCprList) FreeCprList(v.LOFCprList); if (v.SHFCprList) FreeCprList(v.SHFCprList); if (ve->Monitor) CloseMonitor(ve->Monitor); GfxFree((struct ExtendedNode *)ve); GfxFree((struct ExtendedNode *)vx); FreeColorMap(cm);
}
int main(int c, char **v)
{
    int i = 1, secs = 0; setvbuf(stdout, NULL, _IOLBF, 0); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); if (!GfxBase) return 20;
#ifdef OURS
    rom = GfxBase; GfxBase = ours = copy(); frames(TRUE); RemIntServer(INTB_VERTB, &rom->vbsrv);  /* 3.1 sets the blank of its own monitor in every frame */
#endif
    if (!(mem = AllocMem(90000, MEMF_CHIP | MEMF_CLEAR))) return 20; what("beginning"); if (c > 1 && !strcmp(v[1], "wait")) secs = 20, i++; for (; i < c; i++) one(strtoul(v[i], 0, 16), secs); FreeMem(mem, 90000);
#ifdef OURS
    LoadView(GfxBase->ActiView); AddIntServer(INTB_VERTB, &rom->vbsrv); frames(FALSE); GfxBase = rom; LoadView(rom->ActiView);
#endif
    printf("ended\n"); return 0;
}
