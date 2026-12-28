/* SPDX-License-Identifier: MPL-2.0 */
/* viewmap MODE WIDTH HEIGHT DEPTH DX DY [RX RY [FLAGS [BITMAPWIDTH]]]: the copper lists 3.1 makes for one viewport, nothing is shown. FLAGS 1 without ColorMap, 2 without ViewExtra, 4 interleaved, 8 user copper list, 16 a second viewport below, 32 merged with a laced view, 64 display clip and extra from the mode, 128 only the intermediate one, 256 without colours, 1024 and 2048 planes 2 and 4 bytes further. After them, in any order: vX,Y place of the view, tTAG,DATA:... tags for VideoControl, aLIST and bLIST user copper lists, rN MrgCop again, hN height and gN distance of the second. Several sets of numbers with / between them, or @FILE with one set a line
viewmap base: what GfxBase says; viewmap sweep WHAT ... : many of them, only a line each */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/gfxnodes.h>
#include <graphics/view.h>
#include <graphics/videocontrol.h>
#include <graphics/displayinfo.h>
#include <graphics/copper.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct GfxBase *GfxBase; static struct BitMap *bm, *bm2;
#ifdef OURS
#include "gfxcopy.h"
#endif
#define MEM 700000
static LONG chip; static BOOL nocol; static ULONG base; static struct BitMap maps[2]; static UBYTE *mem;
static void ins(struct CopList *c, const char *n)
{
    int i; for (; c; c = c->Next, n = "  and") { if (nocol) printf("%s %d:", n, c->Count); else printf("%s: %d\n", n, c->Count); for (i = 0; i < c->Count; i++) { struct CopIns *p = c->CopIns + i; int op = p->OpCode & 3; if (op == COPPER_MOVE) { int a = p->DESTADDR & 0xfff; ULONG v = (UWORD)p->DESTDATA; if (nocol && a >= 0x180 && a < 0x1c0) continue; if (a >= 0xe0 && a < 0x100 && (a & 2)) { LONG q = ((UWORD)p[-1].DESTDATA << 16 | v) - base; printf(" %sp%d=%s%+ld", p->OpCode & CPR_NT_LOF ? "S" : p->OpCode & CPR_NT_SHT ? "L" : "", (a - 0xe0) / 4, q > 0x700000 ? "B" : "A", (long)(q > 0x700000 ? q - 0x800000 : q)); continue; } if (a >= 0xe0 && a < 0x100) continue; printf(" %s%03x=%04lx", p->OpCode & CPR_NT_LOF ? "S" : p->OpCode & CPR_NT_SHT ? "L" : "", a & 0xfff, v); } else if (op == COPPER_WAIT) printf(" %swait %d,%d", p->OpCode & CPR_NT_LOF ? "S" : p->OpCode & CPR_NT_SHT ? "L" : "", p->VWAITPOS, p->HWAITPOS); else printf(" next(%x)", p->OpCode); if (!nocol && i % 10 == 9 && i + 1 < c->Count) printf("\n"); } printf("\n"); }
}
static void cpr(struct cprlist *c, const char *n)
{
    int i; UWORD *p; ULONG hi = 0; for (; c; c = c->Next, n = "  and") { printf("%s: %d\n", n, c->MaxCount); for (i = 0, p = c->start; i < c->MaxCount && i < 600; i++, p += 2) { if (p[0] & 1) printf(" %s %04x,%04x", p[1] & 1 ? "SKIP" : "wait", p[0], p[1]); else if (p[0] >= 0xe0 && p[0] < 0x100) { if (p[0] & 2) { LONG q = (hi | p[1]) - base; printf(" p%d=%s%+ld", (p[0] - 0xe0) / 4, q > 0x700000 ? "B" : "A", (long)(q > 0x700000 ? q - 0x800000 : q)); } else hi = (ULONG)p[1] << 16; } else printf(" %03x=%04x", p[0], p[1]); if (i % 10 == 9) printf("\n"); if (p[0] == 0xffff && p[1] == 0xfffe) break; } printf("\n"); }
}
/* a user copper list: w10,0 waits for line 10, m123 sets colour 0, joined with : */
static struct UCopList *user(char *q)
{
    struct UCopList *u = AllocMem(sizeof(*u), MEMF_PUBLIC | MEMF_CLEAR); CINIT(u, 40); while (*q) { char c = *q++; long a = strtol(q, &q, c == 'm' ? 16 : 10), b = 0; if (*q == ',') b = strtol(q + 1, &q, 10); if (c == 'w') { CWAIT(u, a, b); } else CMOVE(u, *(UWORD *)0xdff180, a); if (*q) q++; } CEND(u); return u;
}
static int one(int c, char **v)
{
    static struct View view; static struct ViewPort vp[2]; static struct RasInfo ri[2]; struct UCopList *u = NULL; struct ViewExtra *ve = NULL; struct ViewPortExtra *ve2 = NULL; ULONG mode, f, r; int w, h, d, i, bw; struct TagItem t[5]; DisplayInfoHandle dh; struct MonitorSpec *mon = NULL;
    char *ua = NULL, *ub = NULL, *again = NULL, *tags = NULL; int vx = 0, vy = 0, second = 0, gap = 3; while (c > 11) { char *q = v[--c]; if (*q == 'a') ua = q + 1; else if (*q == 'b') ub = q + 1; else if (*q == 'v') { vx = strtol(q + 1, &q, 10); vy = strtol(q + 1, &q, 10); } else if (*q == 'r') again = q + 1; else if (*q == 'h') second = atoi(q + 1); else if (*q == 'g') gap = atoi(q + 1); else if (*q == 't') tags = q + 1; }
    memset(vp, 0, sizeof(vp)); memset(ri, 0, sizeof(ri)); 
    if (c < 5) { struct View *a = GfxBase->ActiView; printf("chip %x modes %x flags %x, columns %d rows %d, burst %d, sprites taken %x, topline %d, normal %d %d, burst view %d; min max %d %d; active view modes %x at %d,%d; monitor %s dx %d; vb %d copinit %d %p LOF %p\n", GfxBase->ChipRevBits0, GfxBase->Modes, GfxBase->DisplayFlags, GfxBase->NormalDisplayColumns, GfxBase->NormalDisplayRows, GfxBase->MemType, GfxBase->SpriteReserved, 0, GfxBase->NormalDPMX, GfxBase->NormalDPMY, 0, GfxBase->MinDisplayColumn, GfxBase->MaxDisplayColumn, a ? a->Modes : 0, a ? a->DxOffset : 0, a ? a->DyOffset : 0, GfxBase->default_monitor ? GfxBase->default_monitor->ms_Node.xln_Name : "-", GfxBase->MaxDisplayRow, GfxBase->VBCounter != 0, 0, GfxBase->copinit, GfxBase->LOFlist);
        { struct MonitorSpec *m = (struct MonitorSpec *)GfxBase->MonitorList.lh_Head; for (; ((struct Node *)m)->ln_Succ; m = (struct MonitorSpec *)((struct Node *)m)->ln_Succ) printf("%s %s: flags %x ratio %lx %lx rows %d clocks %d min row %d, special %p, open %d, view %d,%d..%d,%d, columns %d..%d, beam %x, offset %d,%d, functions %p %p %p %p %p %p %p %p\n", m == GfxBase->default_monitor ? "default" : m == GfxBase->current_monitor ? "current" : "monitor", m->ms_Node.xln_Name, m->ms_Flags, m->ratioh, m->ratiov, m->total_rows, m->total_colorclocks, m->min_row, m->ms_Special, m->ms_OpenCount, m->ms_LegalView.MinX, m->ms_LegalView.MinY, m->ms_LegalView.MaxX, m->ms_LegalView.MaxY, m->DeniseMinDisplayColumn, m->DeniseMaxDisplayColumn, m->BeamCon0, m->ms_xoffset, m->ms_yoffset, m->ms_transform, m->ms_translate, m->ms_scale, m->ms_maxoscan, m->ms_videoscan, m->ms_MrgCop, m->ms_LoadView, m->ms_KillView); }
        for (i = 0; i < 60; i++) printf("%s%04x", i % 16 ? " " : "\n  copinit ", ((UWORD *)GfxBase->copinit)[i]); printf("\n"); if (a && a->ViewPort) { struct ViewPort *q; for (q = a->ViewPort; q; q = q->Next) { printf("viewport %dx%d at %d,%d modes %x\n", q->DWidth, q->DHeight, q->DxOffset, q->DyOffset, q->Modes); ins(q->DspIns, "display"); ins(q->SprIns, "sprites"); ins(q->ClrIns, "colours"); if (q->UCopIns) ins(q->UCopIns->FirstCopList, "user"); } cpr(a->LOFCprList, "long frame"); cpr(a->SHFCprList, "short frame"); } return 0; }
    mode = strtoul(v[1], NULL, 16); w = atoi(v[2]); h = atoi(v[3]); d = atoi(v[4]); f = c > 9 ? atoi(v[9]) : 0; nocol = (f & 256) != 0; bw = c > 10 ? atoi(v[10]) : w; bm = &maps[0]; bm2 = &maps[1]; { int row = (bw + 15 >> 4) * 2, k, q; if (!mem) mem = AllocMem(MEM + 8, MEMF_CHIP | MEMF_CLEAR); if (!mem || (LONG)row * (h + 40) * d > MEM) { printf("no memory\n"); return 5; } base = (ULONG)mem + 7 & ~7; for (k = 0; k < 2; k++) { InitBitMap(&maps[k], d, bw, h + 40); maps[k].BytesPerRow = f & 4 ? row * d : row; maps[k].pad = f & 4 ? 0x805c : 0; for (q = 0; q < d; q++) maps[k].Planes[q] = (PLANEPTR)(base + (f & 4 ? q * row : (LONG)q * row * (h + 40)) + (f & 1024 ? 2 : f & 2048 ? 4 : 0) + (k ? 0x800000 : 0)); } }
    if (!nocol) printf("row %d\n", bm->BytesPerRow);
    InitView(&view); if (vx) view.DxOffset = vx, view.DyOffset = vy; view.Modes = mode & LACE; if (!(f & 2)) { ve = GfxNew(VIEW_EXTRA_TYPE); if (!ve) return 5; GfxAssociate(&view, ve); view.Modes |= EXTEND_VSTRUCT; if ((mon = OpenMonitor(NULL, mode & 0xffff0000 ? mode : 0))) ve->Monitor = mon; else printf("no monitor\n"); }
    for (i = 0; i < (f & 16 ? 2 : 1); i++) { struct ViewPort *p = &vp[i]; InitVPort(p); p->RasInfo = &ri[0]; ri[0].BitMap = bm; ri[0].RxOffset = c > 7 ? atoi(v[7]) : 0; ri[0].RyOffset = c > 8 ? atoi(v[8]) : 0; if (mode & DUALPF) { ri[0].Next = &ri[1]; ri[1].BitMap = bm2; } p->DWidth = w; p->DHeight = h; p->DxOffset = atoi(v[5]); p->DyOffset = atoi(v[6]) + i * (h + gap); if (i && second) p->DHeight = second; p->Modes = mode; if (i) vp[0].Next = p; else view.ViewPort = p; if (!(f & 1)) { p->ColorMap = GetColorMap(1 << d < 32 ? 32 : 1 << d);
            { int q; for (q = 16; q < 32 && q < p->ColorMap->Count; q++) { UWORD v = (q & 15) << 8 | (15 - (q & 15)) << 4 | (q * 7 & 15); ((UWORD *)p->ColorMap->ColorTable)[(ULONG)q] = v; if (p->ColorMap->LowColorBits) ((UWORD *)p->ColorMap->LowColorBits)[(ULONG)q] = v ^ 0x111; } }
            if (!(f & 2)) { ve2 = GfxNew(VIEWPORT_EXTRA_TYPE); if (!ve2) return 5; dh = FindDisplayInfo(mode); t[0].ti_Tag = VTAG_ATTACH_CM_SET; t[0].ti_Data = (ULONG)p; t[1].ti_Tag = VTAG_VIEWPORTEXTRA_SET; t[1].ti_Data = (ULONG)ve2; t[2].ti_Tag = VTAG_NORMAL_DISP_SET; t[2].ti_Data = (ULONG)dh; t[3].ti_Tag = VTAG_END_CM; if (f & 64) { r = GetDisplayInfoData(dh, (UBYTE *)&ve2->DisplayClip, 0, 0, 0); { struct DimensionInfo di; if (GetDisplayInfoData(dh, (UBYTE *)&di, sizeof(di), DTAG_DIMS, 0)) ve2->DisplayClip = di.TxtOScan; } } else { ve2->DisplayClip.MinX = 0; ve2->DisplayClip.MinY = 0; ve2->DisplayClip.MaxX = w - 1; ve2->DisplayClip.MaxY = h - 1; } if ((r = VideoControl(p->ColorMap, t))) printf("VideoControl %lx\n", r); }
            /* tTAG,DATA:... two last digits of tags for VideoControl */
            { char *q = tags; while (q && *q) { t[0].ti_Tag = 0x80000000 | strtoul(q, &q, 16); t[0].ti_Data = *q == ',' ? strtoul(q + 1, &q, 16) : 0; t[1].ti_Tag = 0; VideoControl(p->ColorMap, t); if (*q) q++; } } }
        if ((f & 8) && !i) { u = AllocMem(sizeof(*u), MEMF_PUBLIC | MEMF_CLEAR); CINIT(u, 20); CWAIT(u, 10, 0); CMOVE(u, *(UWORD *)0xdff180, 0x123); CWAIT(u, 30, 100); CMOVE(u, *(UWORD *)0xdff180, 0x456); CEND(u); p->UCopIns = u; } if (i ? ub != NULL : ua != NULL) p->UCopIns = user(i ? ub : ua); }
    if (f & 32) view.Modes |= LACE; for (i = 0; i < (f & 16 ? 2 : 1); i++) { r = MakeVPort(&view, &vp[i]); printf("MakeVPort %ld, modes %x, sprite priorities %x, ivg %d\n", r, vp[i].Modes, *(UWORD *)&vp[i].SpritePriorities, CalcIVG(&view, &vp[i])); ins(vp[i].DspIns, "display"); ins(vp[i].SprIns, "sprites"); ins(vp[i].ClrIns, "colours"); if (vp[i].UCopIns) ins(vp[i].UCopIns->FirstCopList, "user"); }
    if (!(f & 128)) { r = MrgCop(&view); printf("MrgCop %ld, view modes %x\n", r, view.Modes); if (!r) for (i = 0; i < (f & 16 ? 2 : 1); i++) if (vp[i].DspIns) { struct CopList *l = vp[i].DspIns; printf("  starts at %ld %ld\n", l->CopLStart && view.LOFCprList ? (long)(l->CopLStart - view.LOFCprList->start) / 2 : -1, l->CopSStart && view.SHFCprList ? (long)(l->CopSStart - view.SHFCprList->start) / 2 : -1); if ((l = vp[i].UCopIns ? vp[i].UCopIns->FirstCopList : NULL)) printf("  user starts at %ld\n", l->CopLStart && view.LOFCprList ? (long)(l->CopLStart - view.LOFCprList->start) / 2 : -1); } cpr(view.LOFCprList, "long frame"); cpr(view.SHFCprList, "short frame"); if (again) { struct cprlist *l = view.LOFCprList, *z = view.SHFCprList; UWORD *ls = l ? l->start : NULL; int k = atoi(again); if (k & 1) vp[1].Modes |= VP_HIDE; if (k & 2) vp[0].Next = NULL; if (k & 4) vp[0].UCopIns = user("w5,0:m111:w6,0:m222:w7,0:m333:w8,0:m444:w9,0:m555:w10,0:m666"); if (k & 8) view.Modes ^= LACE; if (k & 16) vp[0].Modes |= VP_HIDE; if (k & 32) view.ViewPort = NULL; r = MrgCop(&view); printf("again %ld, long %s %s, short %s\n", r, view.LOFCprList == l ? "same" : view.LOFCprList ? "other" : "none", view.LOFCprList && view.LOFCprList->start == ls ? "same" : "other", view.SHFCprList == z ? "same" : view.SHFCprList ? "other" : "none"); cpr(view.LOFCprList, "long frame"); cpr(view.SHFCprList, "short frame"); } }
    for (i = 0; i < 2; i++) { FreeVPortCopLists(&vp[i]); if (vp[i].ColorMap) FreeColorMap(vp[i].ColorMap); } if (view.LOFCprList) FreeCprList(view.LOFCprList); if (view.SHFCprList) FreeCprList(view.SHFCprList); if (mon) CloseMonitor(mon); if (ve) GfxFree(ve); return 0;
}
int main(int c, char **v)
{
    int i, a; char *w[24]; setvbuf(stdout, NULL, _IOLBF, 0); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39);
#ifdef OURS
    rom = GfxBase; GfxBase = ours = copy();
#endif
    chip = AvailMem(MEMF_CHIP); if (c == 2 && v[1][0] == '@') { static char line[400]; FILE *f = fopen(v[1] + 1, "r"); while (f && fgets(line, 400, f)) { char *q; printf("## %s", line); if (!strchr(line, 10)) printf("\n"); line[strcspn(line, "\n")] = 0; for (a = 1, q = strtok(line, " \n"); q && a < 23; q = strtok(NULL, " \n")) w[a++] = q; if (a > 5) one(a, w); } if (f) fclose(f); c = 1; }
    for (i = 1; i < c; i++) { for (a = 1; i < c && a < 23 && strcmp(v[i], "/"); ) w[a++] = v[i++]; if (a > 5) { int k; printf("##"); for (k = 1; k < a; k++) printf(" %s", w[k]); printf("\n"); } one(a, w); }
    if (mem) FreeMem(mem, MEM + 8); chip -= AvailMem(MEMF_CHIP); if (chip > 0) printf("chip memory kept: %ld\n", chip); printf("ended\n"); return 0;
}
