/* SPDX-License-Identifier: MPL-2.0 */
/* gfxinner: which public functions of graphics.library and layers.library graphics itself uses inside its drawing calls. Programs that patch only some of them (Picasso96) live on that */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/layers.h>
#include <exec/resident.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/scale.h>
#include <intuition/intuition.h>
#include <stdio.h>
#define MAX 180
extern struct Library *LayersBase; static ULONG old[2][MAX], lo[3], hi[3]; static struct { UWORD v, from, n; } e[400]; static WORD on; static struct Task *me; static BOOL run;
void note(ULONG *r) { ULONG a = r[10]; WORD m; if (!run || on >= 400 || FindTask(NULL) != me) return; for (m = 0; m < 3; m++) if (a >= lo[m] && a < hi[m]) break; if (m == 3) return; if (on && e[on - 1].v == r[8] && e[on - 1].from == m) { e[on - 1].n++; return; } e[on].v = r[8]; e[on].from = m; e[on++].n = 1; }
__asm("	.text\n	.even\n_both: movem.l d0-d3/a0-a2/a6,-(sp); move.l sp,-(sp); jsr _note; addq.l #4,sp; movem.l (sp)+,d0-d3/a0-a2/a6; addq.l #4,sp; rts\n");
extern void both();
static UWORD *code; static struct Library *base[2]; static WORD count[2];
static void patch(BOOL in) { WORD b, i; Forbid(); for (b = 0; b < 2; b++) for (i = 5; i <= count[b]; i++) { UWORD *c = code + (b * MAX + i) * 8; if (in) { old[b][i] = *(ULONG *)((UBYTE *)base[b] - i * 6 + 2); c[0] = 0x2f3c; *(ULONG *)(c + 1) = old[b][i]; c[3] = 0x4878; c[4] = i + b * 1000; c[5] = 0x4ef9; *(ULONG *)(c + 6) = (ULONG)both; } } CacheClearU(); for (b = 0; b < 2; b++) for (i = 5; i <= count[b]; i++) SetFunction(base[b], -i * 6, (ULONG (*)())(in ? (ULONG)(code + (b * MAX + i) * 8) : old[b][i])); Permit(); }
static void tell(const char *what) { WORD i, k = 0; run = FALSE; WaitBlit(); printf("%s:", what); for (i = 0; i < on; i++) { WORD v = e[i].v; if (v == 38 || v == 76 || v == 77) continue; k = 1; printf(" %s%s-%d", e[i].from == 1 ? "(layers)" : e[i].from == 2 ? "(intuition)" : "", v >= 1000 ? "L" : "", v % 1000 * 6); if (e[i].n > 1) printf("*%d", e[i].n); } printf(k ? "\n" : " -\n"); on = 0; }
#define T(w, x) { char z[60]; sprintf(z, "%s %s", kind, w); run = TRUE; x; tell(z); }
static UWORD __chip im[] = { 0xff00, 0x8100, 0xbd00, 0xff00 }; static UWORD pat[] = { 0xaaaa, 0x5555 };
static void all(const char *kind, struct RastPort *rp, struct BitMap *other)
{
    static WORD ar[60], pts[] = { 10, 10, 60, 12, 30, 50 }; struct AreaInfo ai; struct TmpRas tr; PLANEPTR ras = AllocRaster(320, 200); static UBYTE row[320]; struct RastPort t; struct TextExtent te; struct BitMap *b2 = rp->BitMap;
    SetAPen(rp, 1); SetBPen(rp, 2); SetDrMd(rp, JAM1);
    T("RectFill", RectFill(rp, 5, 5, 60, 40)) SetDrMd(rp, COMPLEMENT); T("RectFill COMPLEMENT", RectFill(rp, 5, 5, 60, 40)) SetDrMd(rp, JAM2); SetAfPt(rp, pat, 1); T("RectFill pattern", RectFill(rp, 5, 5, 60, 40)) SetAfPt(rp, NULL, 0); SetDrMd(rp, JAM1); BNDRYOFF(rp); SetOPen(rp, 3); T("RectFill outline", RectFill(rp, 5, 5, 60, 40)) BNDRYOFF(rp);
    T("SetRast", SetRast(rp, 0)) T("EraseRect", EraseRect(rp, 5, 5, 60, 40)) T("Draw", { Move(rp, 2, 2); Draw(rp, 50, 30); }) T("Draw horizontal", { Move(rp, 2, 2); Draw(rp, 50, 2); }) T("PolyDraw", PolyDraw(rp, 3, pts)) T("WritePixel", WritePixel(rp, 9, 9)) T("ReadPixel", ReadPixel(rp, 9, 9)) T("Text", { Move(rp, 5, 20); Text(rp, "Hello", 5); }) T("ClearEOL", ClearEOL(rp)) T("ClearScreen", ClearScreen(rp)) T("TextExtent", TextExtent(rp, "Hello", 5, &te)) T("TextLength", TextLength(rp, "Hello", 5))
    T("ScrollRaster", ScrollRaster(rp, 2, 3, 5, 5, 80, 60)) T("ScrollRaster all", ScrollRaster(rp, 100, 3, 5, 5, 80, 60)) T("ScrollRasterBF", ScrollRasterBF(rp, 2, 3, 5, 5, 80, 60)) T("BltTemplate", BltTemplate((PLANEPTR)im, 0, 2, rp, 20, 20, 8, 4)) T("BltPattern", BltPattern(rp, NULL, 5, 5, 40, 20, 0)) T("BltPattern mask", BltPattern(rp, (PLANEPTR)im, 5, 5, 12, 8, 2))
    T("DrawEllipse", DrawEllipse(rp, 60, 50, 20, 10)) InitArea(&ai, ar, 20); InitTmpRas(&tr, ras, RASSIZE(320, 200)); rp->AreaInfo = &ai; rp->TmpRas = &tr; T("AreaEnd", { AreaMove(rp, 10, 10); AreaDraw(rp, 60, 12); AreaDraw(rp, 30, 50); AreaEnd(rp); }) T("AreaEllipse", { AreaEllipse(rp, 60, 50, 20, 10); AreaEnd(rp); }) T("Flood", Flood(rp, 1, 100, 90))
    T("ClipBlit self", ClipBlit(rp, 5, 5, rp, 50, 50, 30, 20, 0xc0)) T("BltBitMapRastPort", BltBitMapRastPort(other, 0, 0, rp, 5, 5, 30, 20, 0xc0)) T("BltMaskBitMapRastPort", BltMaskBitMapRastPort(other, 0, 0, rp, 5, 5, 16, 4, 0xe0, (PLANEPTR)im)) T("BltBitMap", BltBitMap(other, 0, 0, b2, 100, 100, 30, 20, 0xc0, 0xff, NULL)) t = *rp; t.Layer = NULL; t.BitMap = AllocBitMap(320, 1, 8, 0, NULL);
    T("WritePixelLine8", WritePixelLine8(rp, 5, 5, 40, row, &t)) T("ReadPixelLine8", ReadPixelLine8(rp, 5, 5, 40, row, &t)) T("WritePixelArray8", WritePixelArray8(rp, 5, 5, 36, 9, row, &t)) T("ReadPixelArray8", ReadPixelArray8(rp, 5, 5, 36, 9, row, &t)) T("WriteChunkyPixels", WriteChunkyPixels(rp, 5, 5, 36, 9, row, 32)) FreeBitMap(t.BitMap);
    { struct BitScaleArgs a; static UWORD z[20]; a.bsa_SrcX = a.bsa_SrcY = 0; a.bsa_SrcWidth = 20; a.bsa_SrcHeight = 10; a.bsa_XSrcFactor = a.bsa_YSrcFactor = 1; a.bsa_XDestFactor = a.bsa_YDestFactor = 2; a.bsa_DestX = a.bsa_DestY = 60; a.bsa_SrcBitMap = other; a.bsa_DestBitMap = b2; a.bsa_Flags = 0; T("BitMapScale", BitMapScale(&a)) (void)z; }
    rp->AreaInfo = NULL; rp->TmpRas = NULL; WaitBlit(); FreeRaster(ras, 320, 200);
}
int main(void)
{
    struct Screen *s = OpenScreenTags(NULL, SA_Depth, 2, SA_DisplayID, 0x29000, TAG_END); struct Window *w, *v; struct RastPort r; struct BitMap *b = AllocBitMap(320, 200, 2, BMF_CLEAR, NULL); struct Resident *x; WORD i; static const char *mod[] = { "graphics.library", "layers.library", "intuition.library" };
    if (!s) return 20; for (i = 0; i < 3; i++) if ((x = FindResident(mod[i]))) { lo[i] = (ULONG)x; hi[i] = (ULONG)x->rt_EndSkip; } if (!LayersBase) return 20; me = FindTask(NULL); base[0] = (struct Library *)GfxBase; base[1] = LayersBase; for (i = 0; i < 2; i++) { count[i] = base[i]->lib_NegSize / 6; if (count[i] > MAX - 1) count[i] = MAX - 1; } code = AllocMem(MAX * 32, MEMF_PUBLIC);
    w = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)s, WA_Left, 10, WA_Top, 10, WA_Width, 300, WA_Height, 180, WA_Flags, WFLG_SMART_REFRESH | WFLG_BORDERLESS, TAG_END); InitRastPort(&r); r.BitMap = b; patch(TRUE);
    all("bitmap", &r, s->RastPort.BitMap); all("window", w->RPort, b); run = TRUE; v = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)s, WA_Left, 40, WA_Top, 30, WA_Width, 60, WA_Height, 40, WA_Flags, WFLG_SMART_REFRESH | WFLG_BORDERLESS, TAG_END); tell("OpenWindow"); all("covered", w->RPort, b);
    { const char *kind = "screen"; struct ViewPort *vp = &s->ViewPort; static ULONG c32[] = { 2 << 16 | 1, 1, 2, 3, 4, 5, 6, 0 }; static UWORD c4[] = { 1, 2, 3, 4 }; ULONG g[6]; T("LoadRGB32", LoadRGB32(vp, c32)) T("LoadRGB4", LoadRGB4(vp, c4, 4)) T("SetRGB32", SetRGB32(vp, 1, 1, 2, 3)) T("SetRGB4", SetRGB4(vp, 1, 1, 2, 3)) T("SetRGB32CM", SetRGB32CM(vp->ColorMap, 1, 1, 2, 3)) T("SetRGB4CM", SetRGB4CM(vp->ColorMap, 1, 1, 2, 3)) T("GetRGB32", GetRGB32(vp->ColorMap, 0, 2, g)) T("GetRGB4", GetRGB4(vp->ColorMap, 1))
      T("ObtainPen", ObtainPen(vp->ColorMap, 3, 0, 0, 0, PENF_EXCLUSIVE)) T("ObtainBestPen", ObtainBestPenA(vp->ColorMap, 0, 0, 0, NULL)) T("FindColor", FindColor(vp->ColorMap, 0, 0, 0, -1)) T("ScrollVPort", ScrollVPort(vp)) T("MakeScreen", MakeScreen(s)) T("RethinkDisplay", RethinkDisplay()) T("GetVPModeID", GetVPModeID(vp)) T("ReadPixelLine8", (void)0) }
    { const char *kind = "layer"; T("MoveWindow", { MoveWindow(v, 5, 5); Delay(10); }) T("ScrollLayer", ScrollLayer(0, w->WLayer, 2, 2)) T("ScrollWindowRaster", ScrollWindowRaster(w, 3, 3, 5, 5, 90, 90)) T("CloseWindow", CloseWindow(v)) } patch(FALSE); CloseWindow(w); CloseScreen(s); FreeBitMap(b); printf("done\n"); Delay(10); return 0;
}
