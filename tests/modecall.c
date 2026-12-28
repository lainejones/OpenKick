/* SPDX-License-Identifier: MPL-2.0 */
/* modecall WHAT: what the calls around modes and monitors answer. vp: GetVPModeID; best FROM TO: BestModeIDA with random tags; coerce; vc: VideoControl, tag by tag; mon: OpenMonitor, CloseMonitor and the routines of a monitor */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/displayinfo.h>
#include <graphics/videocontrol.h>
#include <graphics/monitor.h>
#include <graphics/modeid.h>
#include <graphics/coerce.h>
#include <graphics/view.h>
#include <graphics/gfxnodes.h>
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
#define CALL3(f, A0, A1, D0, A2) ({ register APTR _a0 __asm("a0") = (APTR)(A0); register APTR _a1 __asm("a1") = (APTR)(A1); register ULONG _d0 __asm("d0") = (ULONG)(D0); register APTR _a2 __asm("a2") = (APTR)(A2); register APTR _a3 __asm("a3") = (APTR)(f); register APTR _a6 __asm("a6") = GfxBase; __asm volatile ("jsr (a3)" : "+r" (_d0), "+r" (_a0), "+r" (_a1) : "r" (_a2), "r" (_a3), "r" (_a6) : "d1", "cc", "memory"); (LONG)_d0; })
static ULONG seed; static ULONG rnd(ULONG n) { seed = seed * 1664525 + 1013904223; return (seed >> 11) % n; }
static const ULONG bits[] = { 0, 0x8000, 0x8020, 0x4, 0x8004, 0x8024, 0x800, 0x804, 0x8800, 0x8824, 0x80, 0x84, 0x8080, 0x80a4, 0x400, 0x404, 0x8400, 0x8424, 0x440, 0x8464, 0x8, 0x808, 0x88, 0x8808 };
static const ULONG mons[] = { 0, 0x21000, 0x11000, 0x1000, 0x31000, 0x91000, 0xa1000, 0x61000, 0x81000 };
static struct ViewPort vp; static struct RasInfo ri[2]; static struct BitMap bm[2]; static struct ColorMap *cm; static struct ViewPortExtra *ve;
static void port(UWORD modes, int w, int h, int d, int id)
{
    memset(&vp, 0, sizeof vp); InitVPort(&vp); vp.Modes = modes; vp.DWidth = w; vp.DHeight = h; vp.RasInfo = ri; ri[0].BitMap = bm; ri[1].BitMap = bm + 1; ri[0].Next = modes & DUALPF ? ri + 1 : NULL; memset(bm, 0, sizeof bm); InitBitMap(bm, d, w, h); InitBitMap(bm + 1, 1, w, h);
    if (cm) FreeColorMap(cm); cm = GetColorMap(32); vp.ColorMap = cm; { struct TagItem t[4]; t[0].ti_Tag = VTAG_ATTACH_CM_SET; t[0].ti_Data = (ULONG)&vp; t[1].ti_Tag = id >= 0 ? VTAG_NORMAL_DISP_SET : TAG_IGNORE; t[1].ti_Data = id >= 0 ? (ULONG)FindDisplayInfo(id) : 0; t[2].ti_Tag = 0; VideoControl(cm, t); }
}
static void words(const void *p, int n) { const UWORD *w = p; int i; for (i = 0; i < n; i++) printf(" %04x", w[i]); printf("\n"); }
static void vpmode(void)
{
    int i, k; for (i = 0; i < 24; i++) { port(bits[i], 320, 200, 2, -1); printf("modes %04lx no handle: %08lx", bits[i], GetVPModeID(&vp)); vp.ColorMap = NULL; printf(" no map %08lx", GetVPModeID(&vp)); port(bits[i] | 0x4000 | 0x2000 | 0x102, 320, 200, 2, -1); printf(" other bits %08lx", GetVPModeID(&vp));
        for (k = 0; k < 4; k++) { struct TagItem t[2]; port(0, 320, 200, 2, mons[k] | bits[i]); printf(" %08lx", GetVPModeID(&vp)); t[0].ti_Tag = VTAG_VPMODEID_SET; t[0].ti_Data = 0x12345678; t[1].ti_Tag = 0; VideoControl(cm, t); printf("/%08lx", GetVPModeID(&vp)); } printf("\n"); }
}
static ULONG source(void) { return mons[rnd(4)] | bits[rnd(24)]; }
static void best(int from, int to)
{
    static const ULONG must[] = { DIPF_IS_LACE, DIPF_IS_HAM, DIPF_IS_EXTRAHALFBRITE, DIPF_IS_DUALPF, DIPF_IS_PF2PRI, DIPF_IS_PAL, DIPF_IS_GENLOCK, DIPF_IS_WB, DIPF_IS_SCANDBL, DIPF_IS_AA, DIPF_IS_ECS, DIPF_IS_DRAGGABLE, 0xffffffff, SPECIAL_FLAGS };
    static const char *names[] = { "Must", "Not", "VP", "nomW", "nomH", "desW", "desH", "depth", "mon", "src", "red", "blue", "green" }; int s;
    for (s = from; s <= to; s++) {
        struct TagItem t[14]; int n = 0, i, p = -1, src = -1; seed = s * 7919 + 11; rnd(2); 
        if (rnd(3) == 0) t[n].ti_Tag = BIDTAG_DIPFMustHave, t[n++].ti_Data = must[rnd(14)];
        if (rnd(4) == 0) t[n].ti_Tag = BIDTAG_DIPFMustNotHave, t[n++].ti_Data = rnd(3) ? must[rnd(14)] : 0;
        if (rnd(3) == 0) { p = bits[rnd(24)]; port(p, 16 + rnd(1300), 16 + rnd(600), 1 + rnd(8), rnd(2) ? (int)source() : -1); t[n].ti_Tag = BIDTAG_ViewPort; t[n++].ti_Data = (ULONG)&vp; }
        if (rnd(2)) { static const UWORD w[] = { 320, 640, 1280, 800, 1024, 400, 100, 1 }, h[] = { 200, 256, 400, 512, 600, 480, 100, 1 }; t[n].ti_Tag = BIDTAG_NominalWidth; t[n++].ti_Data = rnd(2) ? w[rnd(8)] : 1 + rnd(1500); t[n].ti_Tag = BIDTAG_NominalHeight; t[n++].ti_Data = rnd(2) ? h[rnd(8)] : 1 + rnd(1100); if (!rnd(4)) n--; }
        if (!rnd(3)) { t[n].ti_Tag = BIDTAG_DesiredWidth; t[n++].ti_Data = 1 + rnd(1500); t[n].ti_Tag = BIDTAG_DesiredHeight; t[n++].ti_Data = 1 + rnd(1100); if (!rnd(4)) n--; }
        if (rnd(2)) t[n].ti_Tag = BIDTAG_Depth, t[n++].ti_Data = 1 + rnd(9);
        if (rnd(2)) t[n].ti_Tag = BIDTAG_MonitorID, t[n++].ti_Data = mons[rnd(rnd(3) ? 4 : 9)];
        if (!rnd(3)) t[n].ti_Tag = BIDTAG_SourceID, t[n++].ti_Data = src = source();
        for (i = 0; i < 3; i++) if (!rnd(5)) t[n].ti_Tag = BIDTAG_RedBits + i, t[n++].ti_Data = 1 + rnd(9);
        t[n].ti_Tag = TAG_END; printf("%d = %08lx:", s, BestModeIDA(t)); for (i = 0; i < n; i++) if (t[i].ti_Tag == BIDTAG_ViewPort) printf(" VP(%04x %dx%dx%d %08lx)", vp.Modes, vp.DWidth, vp.DHeight, bm[0].Depth, GetVPModeID(&vp)); else printf(" %s %lx", names[t[i].ti_Tag - BIDTAG_DIPFMustHave], t[i].ti_Data); printf("\n");
    }
}
static void grid(void)
{
    static const UWORD W[] = { 1, 40, 100, 160, 200, 300, 320, 321, 400, 480, 600, 640, 641, 700, 800, 960, 1100, 1280, 1281, 1500, 2000 }, H[] = { 1, 50, 100, 127, 128, 129, 180, 200, 256, 257, 300, 400, 500, 512, 513, 600, 800, 1024, 1100 }; int i, j; struct TagItem t[6];
    t[0].ti_Tag = BIDTAG_MonitorID; t[0].ti_Data = 0x21000; t[1].ti_Tag = BIDTAG_NominalWidth; t[2].ti_Tag = BIDTAG_NominalHeight; t[3].ti_Tag = TAG_END; t[4].ti_Tag = BIDTAG_DesiredHeight; t[5].ti_Tag = TAG_END;
    for (j = 0; j < 19; j++) for (i = 0; i < 21; i++) { t[1].ti_Data = W[i]; t[2].ti_Data = H[j]; t[3].ti_Tag = TAG_END; printf("N %d %d %lx\n", W[i], H[j], BestModeIDA(t)); }
    for (j = 0; j < 19; j++) for (i = 0; i < 21; i++) { static const UWORD n[3][2] = { { 640, 256 }, { 640, 512 }, { 1280, 256 } }; int k; for (k = 0; k < 3; k++) { t[1].ti_Data = n[k][0]; t[2].ti_Data = n[k][1]; t[3].ti_Tag = BIDTAG_DesiredWidth; t[3].ti_Data = W[i]; t[4].ti_Data = H[j]; printf("D%d %d %d %lx\n", k, W[i], H[j], BestModeIDA(t)); } }
}
static void coerce(void)
{
    int i, k, f, d; for (i = 0; i < 24; i++) for (k = 0; k < 9; k++) { printf("%04lx to %05lx:", bits[i], mons[k]); for (f = 0; f < 8; f++) for (d = 2; d <= 8; d += 3) { port(bits[i], bits[i] & 0x20 ? 1280 : bits[i] & 0x8000 ? 640 : 320, bits[i] & 4 ? 400 : bits[i] & 8 ? 100 : 200, d, 0x21000 | bits[i]); printf(" %lx", CoerceMode(&vp, mons[k], f)); } printf("\n"); }
}
static void show(struct ColorMap *c)
{
    ULONG i; printf("  flags %02x type %d count %d modeid %08lx nd %d co %d batch %d planekey %02x sprbase %04x/%04x pf %04x/%04x res %02x/%02x aux %02x vp %d vpe %d bp0/3 %04x %04x lowc %d pe %d |", c->Flags, c->Type, c->Count, c->VPModeID, c->NormalDisplayInfo != 0, c->CoerceDisplayInfo != 0, c->cm_batch_items != 0, 0, c->SpriteBase_Even, c->SpriteBase_Odd, c->Bp_0_base, c->Bp_1_base, c->SpriteResolution, c->SpriteResDefault, c->AuxFlags, c->cm_vp != 0, c->cm_vpe != 0, c->TransparencyPlane, 0, c->LowColorBits != 0, c->PalExtra != 0);
    for (i = 0; i < c->Count && i < 32; i++) { if (((UWORD *)c->ColorTable)[i] & 0xf000) printf(" %ld:%04x", i, ((UWORD *)c->ColorTable)[i]); if (c->LowColorBits && ((UWORD *)c->LowColorBits)[i] & 0xf000) printf(" %ld_%04x", i, ((UWORD *)c->LowColorBits)[i]); } if (c->cm_vp) printf(" pri %04x", c->cm_vp->SpritePriorities); printf("\n");
}
static void video(ULONG from, ULONG to)
{
    ULONG tag; int k; static const ULONG data[] = { 0, 1, -1, 5, 0x1234 };
    for (tag = 0x80000000 + from; tag < 0x80000000 + to; tag++) for (k = 0; k < 5; k++) for (;;) {
        struct TagItem t[3]; LONG r, q = 0x55aa55aa; BOOL ptr = tag == VTAG_NEXTBUF_CM || tag == VTAG_BATCH_ITEMS_SET || tag == VTAG_BATCH_ITEMS_ADD || tag == VTAG_ATTACH_CM_SET || tag == VTAG_VIEWPORTEXTRA_SET || tag == VTAG_NORMAL_DISP_SET || tag == VTAG_COERCE_DISP_SET || tag == VTAG_IMMEDIATE || tag > 0x80000080 && tag & 1; struct TagItem more[2]; more[0].ti_Tag = more[1].ti_Tag = 0;
        if (tag > 0x80000085 && tag & 1 || ptr && k > 1) break; port(0, 320, 200, 2, -1); t[0].ti_Tag = tag; t[0].ti_Data = data[k]; if (ptr) t[0].ti_Data = !k ? 0 : tag == VTAG_NEXTBUF_CM || tag == VTAG_BATCH_ITEMS_SET || tag == VTAG_BATCH_ITEMS_ADD ? (ULONG)more : tag == VTAG_ATTACH_CM_SET ? (ULONG)&vp : tag == VTAG_VIEWPORTEXTRA_SET ? (ULONG)ve : tag == VTAG_NORMAL_DISP_SET || tag == VTAG_COERCE_DISP_SET ? (ULONG)FindDisplayInfo(0x29000) : (ULONG)&q; if ((tag > 0x80000080 && tag & 1 || tag == VTAG_IMMEDIATE) && !k) break;
        t[1].ti_Tag = 0; t[1].ti_Data = 77; r = VideoControl(cm, t); printf("%08lx %d = %ld -> %08lx %s%lx q %08lx\n", tag, k, r, t[0].ti_Tag, ptr || (tag == VTAG_ATTACH_CM_GET || tag == VTAG_VIEWPORTEXTRA_GET) && t[0].ti_Data ? "ptr " : "", ptr || tag == VTAG_ATTACH_CM_GET || tag == VTAG_VIEWPORTEXTRA_GET ? t[0].ti_Data != 0 : t[0].ti_Data, q); show(cm); fflush(stdout); break;
    }
    port(0, 320, 200, 2, -1); { struct TagItem t[2]; t[0].ti_Tag = 0; printf("no map %ld, empty %ld, no tags %ld\n", VideoControl(NULL, t), VideoControl(cm, t), VideoControl(cm, NULL)); }
}
/* set, then ask, two tags together */
static void pairs(int from, int to)
{
    int s; for (s = from; s <= to; s++) { struct TagItem t[7]; int i, n = 1 + 5; seed = s * 104729 + 3; port(0, 320, 200, 2, -1); for (i = 0; i < n; i++) { ULONG g; do g = rnd(0x3d); while (g == 0xa && 0 || g == 0xb || g == 0xc || g == 0xf || g == 0x10 || g == 0x11 || g == 0x12 || g == 0x13 || g == 0x14 || g == 0x1b || g >= 0x1c && g <= 0x1f || g == 0x37 || g == 0xd || g == 0xe); t[i].ti_Tag = 0x80000000 + g; t[i].ti_Data = rnd(3) ? rnd(12) : rnd(0x300); } t[n].ti_Tag = 0; printf("%d:", s); for (i = 0; i < n; i++) printf(" %lx,%lx", t[i].ti_Tag & 0xff, t[i].ti_Data); printf(" = %ld ->", VideoControl(cm, t)); for (i = 0; i < n; i++) printf(" %lx,%lx", t[i].ti_Tag & 0xff, t[i].ti_Data); printf("\n"); show(cm); }
}
static void monitors(void)
{
    static const char *names[] = { "default.monitor", "pal.monitor", "ntsc.monitor", "PAL.monitor", "vga.monitor", "" }; int i, k; struct MonitorSpec *m; struct Node *n;
    for (i = 0; i < 6; i++) { m = OpenMonitor((char *)names[i], 0); printf("open '%s': %s count %d", names[i], m ? m->ms_Node.xln_Name : "-", m ? m->ms_OpenCount : -99); printf(" close %ld", CloseMonitor(m)); printf(" count %d\n", m ? m->ms_OpenCount : -99); }
    for (i = 0; i < 9; i++) { m = OpenMonitor(NULL, mons[i]); printf("open %08lx: %s count %d", mons[i], m ? m->ms_Node.xln_Name : "-", m ? m->ms_OpenCount : -99); printf(" close %ld\n", CloseMonitor(m)); }
    m = OpenMonitor(NULL, INVALID_ID); printf("open invalid: %s\n", m ? m->ms_Node.xln_Name : "-"); m = OpenMonitor("pal.monitor", 0x11000); printf("both: %s\n", m ? m->ms_Node.xln_Name : "-");
    for (n = GfxBase->MonitorList.lh_Head; n->ln_Succ; n = n->ln_Succ) printf("list: %s %d\n", n->ln_Name ? n->ln_Name : "-", ((struct MonitorSpec *)n)->ms_OpenCount);
    for (i = 1; i <= 5; i++) { UBYTE *e = GfxNew(i); static const UWORD len[] = { 0, sizeof(struct ViewExtra), sizeof(struct ViewPortExtra), sizeof(struct SpecialMonitor), sizeof(struct MonitorSpec), 60 }; int j; printf("new %d:", i); if (e) { for (j = 0; j < len[i]; j += 2) { UWORD *w = (UWORD *)(e + j); ULONG l = *(ULONG *)(e + j); if (l >= 0xf80000 && l < 0x1000000) { printf(" ROM"); j += 2; } else if (l > 0x100000 && TypeOfMem((APTR)l)) { printf(" ram"); j += 2; } else printf(" %04x", *w); } GfxFree((APTR)e); } printf("\n"); }
    m = OpenMonitor(NULL, 0x21000); for (k = 0; k < 2 && m; k++) { static LONG (*f[3])(); Point a, b; int x; struct Rectangle r; for (i = 0; i < 6; i++) for (x = -40; x <= 700; x += 61) { a.x = x * 3; a.y = x; b.x = b.y = 0x5555; if (i / 2 == 0) CALL3(m->ms_transform, m, &a, i & 1, &b); if (i / 2 == 1) CALL3(m->ms_translate, m, &a, i & 1, &b); if (i / 2 == 2) CALL3(m->ms_scale, m, &a, i & 1, &b); printf(" %s%d %d,%d>%d,%d", "transf\0transl\0scale " + i / 2 * 7, i & 1, a.x, a.y, b.x, b.y); } printf("\n");
        for (i = 0; i < 6; i++) { memset(&r, 0x55, sizeof r); { LONG x1 = CALL3(m->ms_maxoscan, m, &r, bits[i] | 0x21000, 0); printf("maxoscan %04lx = %ld:", bits[i], x1); words(&r, 4); } memset(&r, 0x55, sizeof r); { LONG x1 = CALL3(m->ms_videoscan, m, &r, bits[i] | 0x21000, 0); printf("videoscan %04lx = %ld:", bits[i], x1); words(&r, 4); } }
        m->ratioh = 9; m->ratiov = 28; m->total_colorclocks = 129; }
}
int main(int argc, char **argv)
{
    char *w = argc > 1 ? argv[1] : "vp"; int a = argc > 2 ? atoi(argv[2]) : 1, b = argc > 3 ? atoi(argv[3]) : a + 19; GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); if (!GfxBase) return 20; setvbuf(stdout, NULL, _IOFBF, 8192);
#ifdef OURS
    rom = GfxBase; ours = copy(); GfxBase = ours; g_modes(ours);
#endif
    ve = GfxNew(VIEWPORT_EXTRA_TYPE);
    if (!strcmp(w, "vp")) vpmode(); else if (!strcmp(w, "best")) best(a, b); else if (!strcmp(w, "grid")) grid(); else if (!strcmp(w, "coerce")) coerce(); else if (!strcmp(w, "vc")) video(a, b); else if (!strcmp(w, "pairs")) pairs(a, b); else monitors();
    printf("\nended\n"); return 0;
}
