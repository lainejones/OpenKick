/* SPDX-License-Identifier: MPL-2.0 */
/* fills: does each way to fill reach the picture of a window on the Workbench? Run it under a setup with patches (Picasso96), with 3.1 and with ours. A window over a painted one, then every call: points inside, read back */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/layers.h>
#include <graphics/gfxmacros.h>
#include <stdio.h>
struct Library *LayersBase;
static struct Window *w;
static void look(const char *n) { struct RastPort *r = w->RPort; int i; printf("%-12s", n); for (i = 0; i < 12; i++) printf(" %d", (int)ReadPixel(r, 12 + i * 15, 14 + i % 4 * 9)); printf("\n"); }
static void paint(void) { SetAPen(w->RPort, 1); SetDrMd(w->RPort, JAM1); { int i; for (i = 0; i < 45; i++) { Move(w->RPort, 5, 12 + i); Draw(w->RPort, 194, 12 + i); } } }
static struct Window *open(ULONG f) { return OpenWindowTags(NULL, WA_Left, 100, WA_Top, 80, WA_Width, 200, WA_Height, 60, WA_Flags, f, WA_Title, (ULONG)"fills", TAG_END); }
int main(void)
{
    static const ULONG kind[] = { WFLG_SMART_REFRESH, WFLG_SIMPLE_REFRESH, WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH, WFLG_GIMMEZEROZERO }; struct Window *u; int k; struct RastPort *r; struct BitMap *b;
    LayersBase = OpenLibrary("layers.library", 39); if (!(w = u = open(0))) return 20; paint(); look("below");
    for (k = 0; k < 4; k++) {
        if (!(w = open(kind[k] | WFLG_ACTIVATE))) continue; r = w->RPort; printf("window %lx, bitmap %lx flags %x depth %d, drawmode %d mask %x\n", kind[k], (ULONG)r->BitMap ? 1L : 0L, r->BitMap->Flags, r->BitMap->Depth, r->DrawMode, r->Mask); look("fresh");
        paint(); look("lines"); SetAPen(r, 2); RectFill(r, 5, 12, 190, 50); look("RectFill"); SetAPen(r, 3); SetDrMd(r, COMPLEMENT); RectFill(r, 5, 12, 190, 50); look("complement"); SetDrMd(r, JAM1);
        paint(); EraseRect(r, 5, 12, 190, 50); look("EraseRect"); paint(); if (kind[k] & WFLG_GIMMEZEROZERO) { SetRast(r, 2); look("SetRast"); paint(); }
        ScrollRaster(r, 0, 20, 5, 12, 190, 50); look("ScrollRaster"); paint(); ScrollRasterBF(r, 0, 20, 5, 12, 190, 50); look("ScrollRasterBF"); paint(); Move(r, 5, 20); ClearEOL(r); look("ClearEOL"); paint(); Move(r, 5, 20); ClearScreen(r); look("ClearScreen");
        if ((b = AllocBitMap(200, 60, 8, BMF_CLEAR, NULL))) { paint(); BltBitMapRastPort(b, 0, 0, r, 5, 12, 180, 40, 0xc0); look("BltBMRP"); FreeBitMap(b); }
        paint(); ClipBlit(r, 5, 12, r, 5, 12, 180, 40, 0); look("ClipBlit 0"); paint(); ClipBlit(r, 5, 12, r, 5, 12, 180, 40, 0x50); look("ClipBlit 50"); paint(); CloseWindow(w);
    }
    if ((w = open(0))) {                           /* the call that layers.library clears with, in all its forms */
        struct BitMap *m = w->RPort->BitMap; int x = w->LeftEdge + 5, y = w->TopEdge + 12, i; static const UBYTE term[] = { 0, 0xf0, 0x50, 0xc0, 0x30, 0x0a };
        for (i = 0; i < 6; i++) { char t[20]; paint(); BltBitMap(m, x, y, m, x, y, 190, 40, term[i], 0xff, NULL); sprintf(t, "same %02x", term[i]); look(t); }
        for (i = 0; i < 3; i++) { paint(); BltBitMap(m, x, y, m, x + 1, y, 180, 40, i ? i > 1 ? 0x30 : 0xc0 : 0, 0xff, NULL); look("moved"); }
        paint(); WaitTOF(); BltBitMap(m, x, y, m, x, y, 190, 40, 0, 0xff, NULL); Delay(3); look("same later"); CloseWindow(w); }
    w = u; look("below again"); CloseWindow(u); return 0;
}
