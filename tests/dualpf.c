/* SPDX-License-Identifier: MPL-2.0 */
/* a dual playfield whose second half is not there (yet): what MakeVPort says and builds, and what a screen in such a mode has */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <graphics/gfxbase.h>
#include <graphics/videocontrol.h>
#include <graphics/copper.h>
#include <intuition/screens.h>
#include <stdio.h>
static void list(struct ViewPort *vp) { struct BitMap *b = vp->RasInfo->BitMap; ULONG a = 0; UBYTE seen = 0; struct CopList *c = vp->DspIns; int i; if (!c) { printf(" no list\n"); return; } printf(" %d:", c->Count); for (i = 0; i < c->Count && i < 200; i++) { struct CopIns *p = c->CopIns + i; if ((p->OpCode & 3) == COPPER_MOVE) { UWORD r = p->DESTADDR & 0xfff; if (r >= 0xe0 && r < 0x100 || r >= 0x180 && r < 0x1c0) { if (r >= 0x180) { if (!(p->OpCode & 0xc000)) seen++; continue; } if (!(r & 2)) a = (ULONG)(UWORD)p->DESTDATA << 16; else { int k; a |= (UWORD)p->DESTDATA; for (k = 0; k < b->Depth && !(a + 64 >= (ULONG)b->Planes[k] && a < (ULONG)b->Planes[k] + 64 + b->BytesPerRow); k++) ; printf(" %03x=%d%+ld", r - 2, k, k < b->Depth ? a - (ULONG)b->Planes[k] : 0); } } else printf(" %03x=%04x", r, (UWORD)p->DESTDATA); } else printf(" w%d,%d", p->VWAITPOS, p->HWAITPOS); } printf(" colours %d\n", seen); }
int main(void)
{
    static const ULONG mode[] = { 0x400, 0x8400, 0x404, 0x440 }; int m, k, d;
    for (m = 0; m < 4; m++) for (d = 1; d <= 4; d++) for (k = 0; k < 3; k++) {
        static struct View v; static struct ViewPort vp; static struct RasInfo r[2]; struct ColorMap *cm = GetColorMap(32); struct BitMap *b = AllocBitMap(640, 200, d, BMF_CLEAR | BMF_DISPLAYABLE, NULL); LONG e; InitView(&v); InitVPort(&vp); v.ViewPort = &vp; v.Modes = mode[m] & 4; vp.Modes = mode[m]; vp.DWidth = mode[m] & 0x8000 ? 640 : 320; vp.DHeight = 100; vp.RasInfo = r; vp.ColorMap = cm; r[0].BitMap = b; r[0].Next = k ? &r[1] : NULL; r[1].BitMap = k == 2 ? b : NULL; r[1].Next = NULL; r[0].RxOffset = r[0].RyOffset = r[1].RxOffset = r[1].RyOffset = 0;
        e = MakeVPort(&v, &vp); printf("%lx depth %d %s: %ld", mode[m], d, k ? k == 2 ? "two" : "no bitmap" : "no second", e); list(&vp); FreeVPortCopLists(&vp); FreeColorMap(cm); FreeBitMap(b); fflush(stdout); }
    for (m = 0; m < 4; m++) { struct Screen *s = OpenScreenTags(NULL, SA_DisplayID, mode[m], SA_Depth, 2, TAG_DONE); printf("screen %lx:", mode[m]); if (!s) { printf(" none\n"); continue; } printf(" next %d bitmap %d", s->ViewPort.RasInfo->Next != 0, s->ViewPort.RasInfo->Next && s->ViewPort.RasInfo->Next->BitMap); list(&s->ViewPort); fflush(stdout); CloseScreen(s); }
    return 0;
}
