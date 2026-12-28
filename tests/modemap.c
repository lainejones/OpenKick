/* SPDX-License-Identifier: MPL-2.0 */
/* modemap db: the display database as the calls show it; modemap mon: the monitors; modemap size: how the calls treat sizes and tags; modemap rev N: the same after SetChipRev(N) */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/displayinfo.h>
#include <graphics/videocontrol.h>
#include <graphics/monitor.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct GfxBase *GfxBase;
#ifdef OURS
#include "gfxcopy.h"
BOOL g_modes(struct GfxBase *);
#endif
static void hex(const UBYTE *p, int from, int n) { int i; for (i = from; i < n; i += 2) printf("%s%04x", i & 3 ? "" : " ", *(UWORD *)(p + i)); }
static void monitor(struct MonitorSpec *m)
{
    struct SpecialMonitor *s = m->ms_Special; printf("mon %s type %d pri %d sub %d/%d lib %d flags %04x ratio %ld %ld rows %d cclk %d max %d beamcon %04x minrow %d open %d off %d %d view %d,%d-%d,%d min %d compat %08lx special %d", m->ms_Node.xln_Name ? m->ms_Node.xln_Name : "-", m->ms_Node.xln_Type, m->ms_Node.xln_Pri, m->ms_Node.xln_Subsystem, m->ms_Node.xln_Subtype, m->ms_Node.xln_Library == (LONG)GfxBase, m->ms_Flags, m->ratioh, m->ratiov, m->total_rows, m->total_colorclocks, m->DeniseMaxDisplayColumn, m->BeamCon0, m->min_row, m->ms_OpenCount, m->ms_xoffset, m->ms_yoffset, m->ms_LegalView.MinX, m->ms_LegalView.MinY, m->ms_LegalView.MaxX, m->ms_LegalView.MaxY, m->DeniseMinDisplayColumn, m->DisplayCompatible, s != 0);
    printf(" routines %d%d%d %d%d %d%d%d db %d\n", m->ms_transform != 0, m->ms_translate != 0, m->ms_scale != 0, m->ms_maxoscan != 0, m->ms_videoscan != 0, m->ms_MrgCop != 0, m->ms_LoadView != 0, m->ms_KillView != 0, m->DisplayInfoDataBase.lh_Head && m->DisplayInfoDataBase.lh_Head->ln_Succ);
    if (s) printf("  special type %d sub %d/%d flags %04x do %d hb %x-%x vb %x-%x hs %x-%x vs %x-%x\n", s->spm_Node.xln_Type, s->spm_Node.xln_Subsystem, s->spm_Node.xln_Subtype, s->spm_Flags, s->do_monitor != 0, s->hblank.asi_Start, s->hblank.asi_Stop, s->vblank.asi_Start, s->vblank.asi_Stop, s->hsync.asi_Start, s->hsync.asi_Stop, s->vsync.asi_Start, s->vsync.asi_Stop);
}
static void base(void)
{
    struct Node *n; Forbid(); printf("base flags %04x rev %02x want %02x mem %02x normal %d,%d burst %d monflags %04x rows %d cclk %d maxrow %d col %d-%d hpos %04x pmap %d vb %d hedley %d system_bplcon0 %04x default %s active %s monid %d topline %d\n", GfxBase->DisplayFlags, GfxBase->ChipRevBits0, GfxBase->WantChips, GfxBase->MemType, GfxBase->NormalDisplayRows, GfxBase->NormalDisplayColumns, GfxBase->Bugs, GfxBase->MonitorFlags, GfxBase->current_tot_rows, GfxBase->current_tot_cclks, GfxBase->MaxDisplayRow, GfxBase->MinDisplayColumn, GfxBase->MaxDisplayColumn, 0, 0, GfxBase->VBlank, GfxBase->hedley != 0, GfxBase->system_bplcon0, GfxBase->default_monitor ? GfxBase->default_monitor->ms_Node.xln_Name : "-", GfxBase->current_monitor ? GfxBase->current_monitor->ms_Node.xln_Name : "-", GfxBase->monitor_id, GfxBase->TopLine);
    printf("lofs %d %d sc %d norm %d,%d\n", GfxBase->NormalDPMX, GfxBase->NormalDPMY, GfxBase->SpecialCounter, GfxBase->MicrosPerLine, GfxBase->LastChanceMemory != 0);
    for (n = GfxBase->MonitorList.lh_Head; n->ln_Succ; n = n->ln_Succ) monitor((struct MonitorSpec *)n); Permit();
}
/* the records as they lie in memory: what the monitor files count on */
static void raw(const char *n, ULONG *p, int l) { int i; printf("%s %08lx:", n, (ULONG)p); if (p && !((ULONG)p & 1)) for (i = 0; i < l; i++) printf(" %08lx", p[i]); printf("\n"); }
static void chunks(int depth, ULONG *t) { while (t) { ULONG id = t[0]; if (id == 0) break; if (id == 2) { t = (ULONG *)t[1]; continue; } raw(depth ? "      data" : "  data", t, 4 + t[3] * 2 > 26 ? 26 : 4 + t[3] * 2); if (t[2] != 3) break; t += 4 + t[3] * 2; } }
/* the monitors' records, and MANY modes of each */
static void tree(int many)
{
    ULONG *m, *c; int k; for (m = (ULONG *)((ULONG *)GfxBase->DisplayInfoDataBase)[2]; m; m = (ULONG *)m[0]) { raw("monitor", m, 14); chunks(0, m + 5); for (k = 0, c = (ULONG *)m[2]; c && k < many; c = (ULONG *)c[0], k++) { raw("    mode", c, 14); chunks(1, c + 5); } }
}
static void db(void)
{
    static UBYTE b[256]; ULONG id = INVALID_ID, n = 0; static const ULONG tags[] = { DTAG_DISP, DTAG_DIMS, DTAG_MNTR, DTAG_NAME, DTAG_VEC }; int i;
    while ((id = NextDisplayInfo(id)) != INVALID_ID && n++ < 400) {
        DisplayInfoHandle h = FindDisplayInfo(id); struct MonitorInfo *m = (struct MonitorInfo *)b; printf("## %08lx%s na %ld\n", id, h ? "" : " NO HANDLE", ModeNotAvailable(id));
        for (i = 0; i < 5; i++) { LONG r; memset(b, 0xee, 256); r = GetDisplayInfoData(h, b, 200, tags[i], INVALID_ID); printf(" %s %ld:", "DISP\0DIMS\0MNTR\0NAME\0VEC " + i * 5, r); if (!r) { printf("\n"); continue; }
            if (i == 2) { printf(" [%s]", m->Mspc ? m->Mspc->ms_Node.xln_Name : "0"); m->Mspc = 0; } if (i == 3) printf(" '%s'", ((struct NameInfo *)b)->Name); if (i == 4) { ((struct VecInfo *)b)->Vec = (APTR)(((struct VecInfo *)b)->Vec != 0); ((struct VecInfo *)b)->Data = (APTR)(((struct VecInfo *)b)->Data != 0); } hex(b, 0, i == 3 ? 16 : r < 0 || r > 200 ? 200 : r + 2 & ~1); printf("\n"); }
    }
    printf("%ld modes\n", n);
}
int main(int argc, char **argv)
{
    char *w = argc > 1 ? argv[1] : "db"; setvbuf(stdout, NULL, _IOFBF, 8192); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); if (!GfxBase) return 20;
#ifdef OURS
    rom = GfxBase; GfxBase = ours = copy(); g_modes(ours);
#endif

    if (!strcmp(w, "rev")) { ULONG a = strtoul(argv[2], 0, 0), r = SetChipRev(a); printf("SetChipRev(%lx) = %lx\n", a, r); base(); if (argc > 3) db(); }
    else if (!strcmp(w, "mon")) base();
    else if (!strcmp(w, "set")) { static const ULONG tags[] = { DTAG_DISP, DTAG_DIMS, DTAG_MNTR, DTAG_NAME, DTAG_VEC }; int i, k; static UBYTE b[200], c[200]; ULONG id = argc > 2 ? strtoul(argv[2], 0, 16) : 0x29000; ULONG *h = FindDisplayInfo(id);
        for (i = 0; i < 5; i++) for (k = 0; k < 2; k++) { LONG r, n; int j; memset(b, 0, 200); r = GetDisplayInfoData(h, b, 200, tags[i], 0); if (k) for (j = 16; j < 88; j += 2) *(UWORD *)(b + j) += 0x0101; else if (i == 1) for (j = 50; j < 66; j += 2) *(UWORD *)(b + j) += 3; else if (i == 2) for (j = 20; j < 88; j += 2) *(UWORD *)(b + j) += 1; else if (i == 3) strcpy(((struct NameInfo *)b)->Name, "New name"); else b[17] = 7;
            { register APTR _a0 __asm("a0") = h; register APTR _a1 __asm("a1") = b; register LONG _d0 __asm("d0") = 200; register ULONG _d1 __asm("d1") = tags[i]; register ULONG _d2 __asm("d2") = INVALID_ID; register APTR _a6 __asm("a6") = GfxBase; __asm volatile ("jsr -0x2ee(a6)" : "+r" (_d0), "+r" (_a0), "+r" (_a1), "+r" (_d1) : "r" (_d2), "r" (_a6) : "cc", "memory"); n = _d0; }
            printf("set %d %d: had %ld, set %ld\n", i, k, r, n); raw("sent", (ULONG *)b, 22); r = GetDisplayInfoData(h, c, 200, tags[i], 0); raw("got ", (ULONG *)c, 22); raw("rec ", h, 14); chunks(1, h + 5); chunks(0, (ULONG *)h[3] + 5); } }
    else if (!strcmp(w, "ids")) { static const ULONG bases[] = { 0, 0x11000, 0x21000, 0x31000, 0xa1000, 0x81000, 0x71000, 0x61000 }; int i, j; for (i = 0; i < 8; i++) if (argc < 3 || strtoul(argv[2], 0, 16) == bases[i]) { ULONG last = 0; int n = 0; printf("base %08lx:", bases[i]); for (j = 0; j < 0x10000; j++) if (!(j & 0x7112) || (j & 0x7112) == 0x1000 && !bases[i]) { APTR h = FindDisplayInfo(bases[i] | j); if (h && ((ULONG *)h)[4] != (bases[i] | j)) printf(" %04x>%08lx", j, ((ULONG *)h)[4]); else if (h) n++, last = bases[i] | j; } printf(" %d own, last %08lx next %08lx\n", n, last, NextDisplayInfo(last)); }
        { ULONG *m = (ULONG *)((ULONG *)GfxBase->DisplayInfoDataBase)[2]; for (; m; m = (ULONG *)m[0]) { ULONG *c = (ULONG *)m[2]; for (; c && c[0]; c = (ULONG *)c[0]) ; printf("monitor %08lx prev %d last mode %08lx next %08lx, of the monitor %08lx\n", m[4], m[1] != 0, c ? c[4] : 0, c ? NextDisplayInfo(c[4]) : 0, NextDisplayInfo(m[4])); } } }
    else if (!strcmp(w, "tree")) { raw("db", (ULONG *)GfxBase->DisplayInfoDataBase, 14); base(); { struct Node *n; for (n = GfxBase->MonitorList.lh_Head; n->ln_Succ; n = n->ln_Succ) raw("node", (ULONG *)n, 46); } tree(argc > 2 ? atoi(argv[2]) : 2); }
    else if (!strcmp(w, "size")) { static const ULONG tags[] = { DTAG_DISP, DTAG_DIMS, DTAG_MNTR, DTAG_NAME, 0, 0x80005000, DTAG_DISP + 1 }; static const ULONG ids[] = { 0, 0x8000, 0x29000, 0x21000, 0x11000, 0x1000, 4, 0x55555555, INVALID_ID }; int i, s, t; UBYTE b[256];
        for (i = 0; i < 9; i++) printf("find %08lx %d next %08lx na %ld\n", ids[i], FindDisplayInfo(ids[i]) != 0, NextDisplayInfo(ids[i]), ModeNotAvailable(ids[i]));
        for (i = 0; i < 9; i++) printf("by id %08lx: %ld\n", ids[i], GetDisplayInfoData(NULL, b, 200, DTAG_DISP, ids[i]));
        for (t = 0; t < 7; t++) { printf("tag %08lx:", tags[t]); for (s = 0; s <= 130; s += s < 10 ? 1 : 3) { int k, x; LONG r; memset(b, 0xee, 256); r = GetDisplayInfoData(NULL, b, s, tags[t], 0x29000); for (k = 0, x = 0; k < 256; k++) if (b[k] != 0xee) x = k + 1; printf(" %d>%ld/%d", s, r, x); } printf("\n"); } }
    else { base(); db(); }
    printf("\nended\n"); return 0;
}
