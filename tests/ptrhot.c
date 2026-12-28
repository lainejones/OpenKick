/* SPDX-License-Identifier: MPL-2.0 */
/* ptrhot MODE...: how far a pointer's own offset moves it in each mode, in 35 ns and lines; then two screens above each other: which one counts */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <graphics/gfxbase.h>
#include <graphics/sprite.h>
#include <intuition/intuitionbase.h>
#include <intuition/pointerclass.h>
#include <intuition/screens.h>
#include <stdio.h>
#include <stdlib.h>
static struct IOStdReq *io;
static void go(struct Screen *s, WORD x, WORD y) { static struct InputEvent e; static struct IEPointerPixel p; p.iepp_Screen = s; p.iepp_Position.X = x; p.iepp_Position.Y = y; e.ie_Class = IECLASS_NEWPOINTERPOS; e.ie_SubClass = IESUBCLASS_PIXEL; e.ie_Code = IECODE_NOBUTTON; e.ie_EventAddress = &p; io->io_Command = IND_WRITEEVENT; io->io_Data = &e; io->io_Length = sizeof(e); DoIO((struct IORequest *)io); Delay(3); }
static int ax, ay;
static void show(const char *n, int a, int b, BOOL first) { struct ExtSprite *e = (struct ExtSprite *)((struct GfxBase *)GfxBase)->SimpleSprites[0]; UWORD *d = e->es_SimpleSprite.posctldata, p = d[0], c = d[e->es_wordwidth > 1 && e->es_wordwidth < 5 ? e->es_wordwidth : 1]; int x = (p & 255) << 3 | (c & 1) << 2 | c >> 3 & 3, y = p >> 8 | (c >> 2 & 1) << 8 | (c >> 6 & 1) << 9; if (first) ax = x, ay = y; printf("  %s %d,%d: %d %d  %+d %+d  held %d,%d dbl %d high %d\n", n, a, b, x, y, x - ax, y - ay, e->es_SimpleSprite.x, e->es_SimpleSprite.y, p >> 7 & 1 & ((struct GfxBase *)GfxBase)->ScanDoubledSprites, ((c >> 8 | (c >> 1 & 1) << 8) - y) & 255); }
int main(int c, char **v)
{
    static UWORD __chip img[] = { 0, 0, 0xffff, 0, 0xffff, 0, 0xffff, 0, 0xffff, 0, 0, 0 }, bits[40]; static const WORD off[][2] = { { 0, 0 }, { -1, -1 }, { -2, -2 }, { -5, -7 }, { 3, 4 }, { -16, -16 } }; int k, i, r; struct MsgPort *p = CreateMsgPort(); struct BitMap b; InitBitMap(&b, 2, 16, 10); b.Planes[0] = b.Planes[1] = (PLANEPTR)bits; io = (struct IOStdReq *)CreateIORequest(p, sizeof(*io)); if (OpenDevice("input.device", 0, (struct IORequest *)io, 0)) return 20;
    for (k = 1; k < c; k++) { struct Screen *s = OpenScreenTags(NULL, SA_DisplayID, strtoul(v[k], 0, 16), SA_Depth, 2, TAG_DONE), *t; struct Window *w; printf("%s:\n", v[k]); if (!s) continue; w = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)s, WA_Activate, TRUE, TAG_DONE); Delay(5); go(s, 100, 60);
        for (i = 0; i < 6; i++) { SetPointer(w, img, 4, 16, off[i][0], off[i][1]); WaitTOF(); show("old", off[i][0], off[i][1], !i); } for (r = 0; r < 7; r++) { int y; for (y = 0; y < 6; y += y ? 2 : 3) { APTR o = NewObject(NULL, "pointerclass", POINTERA_BitMap, (ULONG)&b, POINTERA_XOffset, -4, POINTERA_YOffset, -4, POINTERA_WordWidth, 1, POINTERA_XResolution, r, POINTERA_YResolution, y, TAG_DONE); SetWindowPointer(w, WA_Pointer, (ULONG)o, TAG_DONE); WaitTOF(); show("class res", r, y, FALSE); SetWindowPointer(w, TAG_DONE); DisposeObject(o); } }
        CloseWindow(w); WaitTOF(); show("default", 0, 0, TRUE); go(s, 101, 61); show("default", 1, 1, FALSE);
        t = OpenScreenTags(NULL, SA_DisplayID, strtoul(v[k > 1 ? 1 : c - 1], 0, 16), SA_Depth, 2, SA_Top, 100, TAG_DONE); if (t) { static const WORD at[] = { 0, 10, 80, 98, 100, 120, 150 }; printf("  front screen %dx%d at %d\n", t->Width, t->Height, t->TopEdge); for (i = 0; i < 7; i++) { go(s, 101, at[i]); show("over the back one", 101, at[i], !i); } for (i = 0; i < 4; i++) { go(t, 101, at[i]); show("over the front one", 101, at[i], FALSE); } CloseScreen(t); }
        CloseScreen(s); fflush(stdout); }
    CloseDevice((struct IORequest *)io); return 0;
}
