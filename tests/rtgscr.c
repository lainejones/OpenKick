/* SPDX-License-Identifier: MPL-2.0 */
/* rtgscr: screens in modes of a graphics card (Picasso96) and of the chipset: drawing, windows, two and three buffers, scrolling; what can be read back is added up. The same text under 3.1 and under ours is what we want */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfxbase.h>
#include <graphics/displayinfo.h>
#include <graphics/gfxmacros.h>
#include <graphics/layers.h>
#include <graphics/clip.h>
#include <graphics/scale.h>
#include <string.h>
#include <stdio.h>
/* in modes with more than 256 colours ReadPixel() gives anything, with 3.1 too: there the card's memory is read. For a window the part of it that is on the screen */
static ULONG sum(struct RastPort *rp, WORD x0, WORD y0, WORD w, WORD h, WORD s)
{
    ULONG c = 0; WORD x, y; struct BitMap *b = rp->BitMap; if ((ULONG)b->Planes[0] >= 0x200000 && GetBitMapAttr(b, BMA_DEPTH) > 8) { WORD n = GetBitMapAttr(b, BMA_DEPTH) > 16 ? 4 : 2; if (rp->Layer) x0 += rp->Layer->bounds.MinX, y0 += rp->Layer->bounds.MinY; WaitBlit(); for (y = y0; y < y0 + h; y += s) for (x = x0; x < x0 + w; x += s) { UBYTE *p = (UBYTE *)b->Planes[0] + y * (ULONG)b->BytesPerRow + x * n; c = (c << 5 | c >> 27) + (n == 2 ? *(UWORD *)p : *(ULONG *)p & 0xffffff00); } return c; }
    for (y = y0; y < y0 + h; y += s) for (x = x0; x < x0 + w; x += s) c = (c << 5 | c >> 27) + ReadPixel(rp, x, y); return c;
}
static void draw(struct RastPort *rp, WORD w, WORD h, WORD k)
{
    static UWORD pat[] = { 0xaaaa, 0x5555 }; static UBYTE __chip im[] = { 0xff,0xff,0x80,1,0xbf,0xfd,0xa0,5,0xa7,0xe5,0xa0,5,0xbf,0xfd,0xff,0xff }; WORD i; static UBYTE row[640]; struct RastPort t;
    SetRast(rp, k); for (i = 0; i < 12; i++) { SetAPen(rp, (i + k) & 7); RectFill(rp, 10 + i * 20, 10 + i * 5, 60 + i * 20, 40 + i * 5); Move(rp, 0, i * 9); Draw(rp, w - 1, h - 1 - i * 7); }
    SetAPen(rp, 3); SetBPen(rp, 5); SetDrMd(rp, JAM2); Move(rp, 20, 120); Text(rp, "Double buffers 0123", 19); SetDrMd(rp, COMPLEMENT); RectFill(rp, 30, 30, 200, 130); SetDrMd(rp, JAM1); SetAfPt(rp, pat, 1); RectFill(rp, 5, 140, 180, 170); SetAfPt(rp, NULL, 0);
    BltTemplate((PLANEPTR)im, 0, 2, rp, 220, 140, 16, 8); DrawEllipse(rp, 120, 90, 60, 40); ScrollRaster(rp, 7, 3, 40, 20, 240, 160); ClipBlit(rp, 20, 20, rp, 60, 60, 120, 80, 0xc0);
    for (i = 0; i < 640; i++) row[i] = i & 7; t = *rp; t.Layer = NULL; if ((t.BitMap = AllocBitMap(320, 1, 8, 0, NULL))) { WritePixelLine8(rp, 8, 150, 256, row, &t); FreeBitMap(t.BitMap); }
}
static WORD timed;
static void picture(struct RastPort *rp, WORD w, WORD h, char *name) { static UBYTE line[640]; BPTR f; WORD x, y; if (!timed || !(f = Open(name, MODE_NEWFILE))) return; for (y = 0; y < h; y++) { for (x = 0; x < w; x++) line[x] = ReadPixel(rp, x, y); Write(f, line, w); } Close(f); }
/* each of the other calls that draw, in a window that is partly covered: Picasso96 leaves some of them to the ROM, which must not take the card's bitmaps for planes */
static void every(struct Screen *s, struct RastPort *rp)
{
    static UWORD __chip mask[] = { 0xffff,0xffff,0xc003,0xc003,0x3ffc,0x3ffc,0x0ff0,0x0ff0 }; static UWORD ar[80]; static UBYTE a[64 * 24], c[640]; struct AreaInfo ai; struct TmpRas tr; PLANEPTR ras = AllocMem(RASSIZE(640, 256), MEMF_CHIP); struct RastPort t; struct BitMap *b; WORD i; struct BitScaleArgs z; if (!ras) return;
#define SAY(w, ...) SetAPen(rp, 2); SetBPen(rp, 1); SetDrMd(rp, JAM2); __VA_ARGS__; WaitBlit(); printf(" %s %08lx", w, sum(&s->RastPort, 14, 35, 248, 125, 1));
    for (i = 0; i < sizeof(a); i++) a[i] = i * 7 & 7; printf("  each:"); InitArea(&ai, ar, 24); InitTmpRas(&tr, ras, RASSIZE(640, 256)); rp->AreaInfo = &ai; rp->TmpRas = &tr; t = *rp; t.Layer = NULL; t.BitMap = NULL; b = AllocBitMap(320, 40, GetBitMapAttr(rp->BitMap, BMA_DEPTH), BMF_CLEAR, rp->BitMap);
    SAY("SetRast", SetRast(rp, 4)) SAY("ellipse", DrawEllipse(rp, 120, 70, 90, 50)) SAY("one", { rp->Flags |= ONE_DOT; DrawEllipse(rp, 110, 70, 70, 40); rp->Flags &= ~ONE_DOT; }) SAY("area", { AreaMove(rp, 60, 30); AreaDraw(rp, 220, 60); AreaDraw(rp, 90, 120); AreaEnd(rp); }) SAY("round", { AreaEllipse(rp, 130, 80, 60, 30); AreaEnd(rp); })
    SAY("outline", { SetOPen(rp, 3); AreaEllipse(rp, 100, 70, 40, 30); AreaEnd(rp); BNDRYOFF(rp); }) SAY("\n   flood", Flood(rp, 1, 5, 20)) SAY("mask", BltPattern(rp, (PLANEPTR)mask, 100, 60, 115, 67, 2)) SAY("template", BltTemplate((PLANEPTR)mask, 0, 2, rp, 130, 60, 16, 8)) SAY("poly", { WORD p[] = { 20, 30, 200, 90, 40, 130 }; Move(rp, 5, 5); PolyDraw(rp, 3, p); }) SAY("erase", EraseRect(rp, 60, 50, 140, 70))
    if (b) { t.BitMap = b; SetRast(&t, 5); SetAPen(&t, 3); RectFill(&t, 10, 5, 60, 30); SAY("\n   blit", BltBitMapRastPort(b, 5, 3, rp, 70, 40, 100, 30, 0xc0)) SAY("masked", BltMaskBitMapRastPort(b, 0, 0, rp, 110, 80, 16, 8, 0xe0, (PLANEPTR)mask)) SAY("clip", ClipBlit(&t, 0, 0, rp, 60, 90, 90, 30, 0xc0)) z.bsa_SrcX = 5; z.bsa_SrcY = 2; z.bsa_SrcWidth = 80; z.bsa_SrcHeight = 30; z.bsa_XSrcFactor = z.bsa_YSrcFactor = 2; z.bsa_XDestFactor = z.bsa_YDestFactor = 1; z.bsa_DestX = z.bsa_DestY = 0; z.bsa_SrcBitMap = z.bsa_DestBitMap = b; z.bsa_Flags = 0; }
    { struct RastPort l = *rp; l.Layer = NULL; if ((l.BitMap = AllocBitMap(640, 1, 8, 0, NULL))) { SAY("\n   lines", { WritePixelLine8(rp, 70, 33, 64, a, &l); }) SAY("array", WritePixelArray8(rp, 72, 40, 135, 63, a, &l)) memset(c, 0, sizeof(c)); { ULONG h = 0; ReadPixelLine8(rp, 60, 45, 64, c, &l); for (i = 0; i < 64; i++) h = h * 31 + c[i]; printf(" read %08lx", h); ReadPixelArray8(rp, 72, 40, 135, 47, a, &l); for (h = i = 0; i < 512; i++) h = h * 31 + a[i]; printf(" %08lx", h); } FreeBitMap(l.BitMap); } }
    SAY("chunky", WriteChunkyPixels(rp, 75, 70, 138, 93, a, 64)) SAY("raster", ScrollRaster(rp, 5, 4, 30, 20, 200, 110)) SAY("backfill", ScrollRasterBF(rp, -5, 4, 30, 20, 200, 110)) printf("\n"); WaitBlit(); if (b) FreeBitMap(b); rp->AreaInfo = NULL; rp->TmpRas = NULL; FreeMem(ras, RASSIZE(640, 256));
}
static void buffers(struct Screen *s, WORD n)
{
    struct ScreenBuffer *b[3]; struct MsgPort *safe = CreateMsgPort(), *disp = CreateMsgPort(); WORD i, k, ok = 0, ms = 0, md = 0; struct RastPort r; struct Message *m;
    for (i = 0; i < 3; i++) b[i] = NULL; for (i = 0; i < n; i++) b[i] = AllocScreenBuffer(s, NULL, i ? 0 : SB_SCREEN_BITMAP); printf("  %d buffers:", n); for (i = 0; i < n; i++) printf(" %s", b[i] ? "yes" : "no");
    for (i = 0; i < n && b[i]; i++) ; if (i == n) {
        for (i = 0; i < n; i++) if (b[i]->sb_DBufInfo) { b[i]->sb_DBufInfo->dbi_SafeMessage.mn_ReplyPort = safe; b[i]->sb_DBufInfo->dbi_DispMessage.mn_ReplyPort = disp; }
        for (k = 1; k <= 12; k++) {
            InitRastPort(&r); r.BitMap = b[k % n]->sb_BitMap; draw(&r, s->Width, s->Height, k & 7);
            for (i = 0; i < 50 && !ChangeScreenBuffer(s, b[k % n]); i++) WaitTOF(); if (i < 50) ok++;
            for (i = 0; i < 10 && !(m = GetMsg(disp)); i++) Delay(1); if (m) md++; for (i = 0; i < 10 && !(m = GetMsg(safe)); i++) Delay(1); if (m) ms++;
            printf("%s%08lx/%d", k % 6 == 1 ? "\n   " : " ", sum(&r, 0, 0, 300, 180, 3), s->RastPort.BitMap == b[k % n]->sb_BitMap);
        }
        printf("\n   changed %d shown %d safe %d", ok, md, ms); for (i = 0; i < 50 && !ChangeScreenBuffer(s, b[0]); i++) WaitTOF(); Delay(5); while (GetMsg(disp)) ; while (GetMsg(safe)) ;
    }
    printf("\n"); for (i = n - 1; i >= 0; i--) if (b[i]) { if (b[i]->sb_DBufInfo) b[i]->sb_DBufInfo->dbi_SafeMessage.mn_ReplyPort = b[i]->sb_DBufInfo->dbi_DispMessage.mn_ReplyPort = NULL; FreeScreenBuffer(s, b[i]); } DeleteMsgPort(safe); DeleteMsgPort(disp);
}
/* with an argument: only the chipset's screens, and how long each step takes in 1/50 s */
 static void lap(const char *what) { static LONG was; struct DateStamp d; LONG t; if (!timed) return; DateStamp(&d); t = d.ds_Minute * 3000 + d.ds_Tick; printf("   [%s %ld]\n", what, was ? t - was : 0); fflush(stdout); was = t; }
static void one(ULONG id, WORD depth)
{
    struct Screen *s; struct Window *w, *v; ULONG err = 0; struct DimensionInfo d; struct NameInfo n; n.Name[0] = 0; GetDisplayInfoData(NULL, (UBYTE *)&n, sizeof(n), DTAG_NAME, id); if (!GetDisplayInfoData(NULL, (UBYTE *)&d, sizeof(d), DTAG_DIMS, id)) return;
    printf("%08lx %s, %d planes\n", id, n.Name, depth); if (!(s = OpenScreenTags(NULL, SA_DisplayID, id, SA_Depth, depth, SA_Title, "A screen", SA_ShowTitle, TRUE, SA_Pens, (ULONG)"\xff\xff", SA_ErrorCode, (ULONG)&err, TAG_END))) { printf("  no screen, error %ld\n", err); return; }
    printf("  %dx%d depth %d id %08lx font %d\n", s->Width, s->Height, GetBitMapAttr(s->RastPort.BitMap, BMA_DEPTH), GetVPModeID(&s->ViewPort), s->RastPort.TxHeight); lap("open"); draw(&s->RastPort, s->Width, s->Height, 0); lap("draw"); printf("  drawn %08lx\n", sum(&s->RastPort, 0, 0, 300, 180, 2));
    w = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)s, WA_Left, 10, WA_Top, 20, WA_Width, 260, WA_Height, 150, WA_Title, (ULONG)"One", WA_Flags, WFLG_CLOSEGADGET | WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_SMART_REFRESH | WFLG_ACTIVATE, WA_MinWidth, 50, WA_MinHeight, 50, TAG_END);
    v = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)s, WA_Left, 90, WA_Top, 60, WA_Width, 200, WA_Height, 100, WA_Title, (ULONG)"Two", WA_Flags, WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_SIMPLE_REFRESH, TAG_END); Delay(10); lap("sum and windows");
    if (w && v) { every(s, w->RPort); WindowToFront(w); Delay(5); printf("  each: hidden %08lx\n", sum(&s->RastPort, 14, 35, 235, 125, 1)); WindowToBack(w); Delay(5); draw(w->RPort, 250, 145, 2); printf("  windows %08lx", sum(&s->RastPort, 14, 35, 248, 125, 1)); if (id == 0x29000) picture(&s->RastPort, 300, 180, "Test:p1.raw"); WindowToFront(w); Delay(10); printf(" front %08lx", sum(w->RPort, 0, 0, 250, 140, 2)); MoveWindow(w, 15, 12); SizeWindow(w, -40, -20); Delay(15); if (id == 0x29000) picture(w->RPort, 200, 120, "Test:p2.raw"); printf(" moved %08lx", sum(w->RPort, 5, 16, 195, 100, 1));
        SetPointer(w, NULL, 0, 0, 0, 0); ClearPointer(w); WindowToBack(w); Delay(10); printf(" back %08lx\n", sum(w->RPort, 5, 16, 195, 100, 1)); }
    lap("window work"); if (v) CloseWindow(v); if (w) CloseWindow(w); ScreenToBack(s); Delay(5); ScreenToFront(s); Delay(5); MoveScreen(s, 0, 20); Delay(5); MoveScreen(s, 0, -20); Delay(5); lap("depth, move"); buffers(s, 2); lap("2 buffers"); buffers(s, 3); lap("3 buffers");
    { struct RasInfo *ri = s->ViewPort.RasInfo;  ri->RyOffset = 0; ScrollVPort(&s->ViewPort); printf("  after %08lx, top %d", sum(&s->RastPort, 0, 0, 300, 180, 2), s->TopEdge); printf(", closed %d\n", CloseScreen(s)); }
}
int main(int argc, char **argv)
{
    static ULONG id[600]; WORD n = 0, i, k = 0; ULONG x = INVALID_ID; struct DisplayInfo di; while (n < 600 && (x = NextDisplayInfo(x)) != INVALID_ID) id[n++] = x;
    for (i = 0; i < n; i++) if ((id[i] & 0xffff0000) >= 0x40000000 && GetDisplayInfoData(NULL, (UBYTE *)&di, sizeof(di), DTAG_DISP, id[i]) && !di.NotAvailable) k++; printf("%d modes, %d of a card\n", n, k); fflush(stdout);
    timed = argc > 1; lap("start"); if (!timed) for (i = 0, k = 0; i < n; i++) if ((id[i] & 0xffff0000) >= 0x40000000 && GetDisplayInfoData(NULL, (UBYTE *)&di, sizeof(di), DTAG_DISP, id[i]) && !di.NotAvailable) { struct DimensionInfo d; GetDisplayInfoData(NULL, (UBYTE *)&d, sizeof(d), DTAG_DIMS, id[i]); if (d.Nominal.MaxX != 639 || k++ > 5) continue; one(id[i], d.MaxDepth); fflush(stdout); }
    one(0x29000, 2); one(0x21000, 4); one(0x29004, 3); printf("end\n"); return 0;
}
