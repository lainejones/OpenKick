/* SPDX-License-Identifier: MPL-2.0 */
/* VSprites: the copper instructions DrawGList makes for them, 3.1 (vsmap) and ours (vscmp). vsmap FROM TO [LIST] */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/view.h>
#include <graphics/copper.h>
#include <graphics/gels.h>
#include <graphics/collide.h>
#include <proto/exec.h>
#include <proto/graphics.h>
struct GfxBase *GfxBase;
#ifdef OURS
#include "gfxcopy.h"
#endif
static BOOL all; static ULONG seed; static UWORD rnd(UWORD n) { seed = seed * 1103515245UL + 12345; return (UWORD)(seed >> 16) % n; }
static LONG chip; static struct View view; static struct ViewPort vp; static struct RasInfo ri; static struct BitMap *bm; static UWORD *image; static struct VSprite vs[24], head, tail; static struct GelsInfo gi; static struct RastPort rp; static WORD next[8]; static WORD *last[8]; static UWORD col[24][3]; static struct collTable ct;
static const char *who(ULONG p) { static char b[30]; if (p >= (ULONG)image && p < (ULONG)image + 8000) sprintf(b, "I%ld+%ld", (p - (ULONG)image) / 200, (p - (ULONG)image) % 200); else if (GfxBase->copinit && p >= (ULONG)GfxBase->copinit && p < (ULONG)GfxBase->copinit + 220) sprintf(b, "c+%ld", p - (ULONG)GfxBase->copinit); else sprintf(b, "?"); return b; }
static void show(void)
{
    struct CopList *l = vp.SprIns; struct CopIns *i; int k; if (!l) { printf(" no list\n"); return; } printf(" list:"); for (k = 0, i = l->CopIns; k < l->Count; k++, i++) { if ((i->OpCode & 3) == 2) { l = l->Next; k = -1; if (!l) break; i = l->CopIns - 1; continue; } UWORD o = i->OpCode & 3; if (o == 1) printf("\n  w%d,%d", i->VWAITPOS, i->HWAITPOS); else if (o == 0 && (i->DESTADDR & 0xfff) >= 0x120 && (i->DESTADDR & 0xfff) < 0x140 && !(i->DESTADDR & 2)) { printf(" p%d=%s", (i->DESTADDR - 0x120 & 0x1c) >> 2, who((ULONG)(UWORD)i->DESTDATA << 16 | (UWORD)i[1].DESTDATA)); k++; i++; } else if (!o) printf(" %03x=%04x", i->DESTADDR & 0xfff, (UWORD)i->DESTDATA); else printf(" n%d", o); if (i->OpCode & 0xc000) printf("/%x", (UWORD)i->OpCode >> 14); }
    { struct CopList *q = vp.ClrIns; printf("\n colour list %d:", q != NULL); for (k = 0; q && k < q->Count; k++) { struct CopIns *c = &q->CopIns[k]; if ((c->OpCode & 3) == 2) { q = q->Next; k = -1; continue; } if ((c->OpCode & 3) == 1) printf("\n  w%d,%d", c->VWAITPOS, c->HWAITPOS); else printf(" %03x=%04x", c->DESTADDR & 0xfff, (UWORD)c->DESTDATA); } }
    printf("\n next"); for (k = 0; k < 8; k++) printf(" %d", next[k]); printf(" colours"); for (k = 0; k < 8; k++) if (!last[k]) printf(" -"); else if (last[k] >= (WORD *)col && last[k] < (WORD *)col + 72) printf(" %d", (int)((UWORD *)last[k] - col[0]) / 3); else printf(" ?"); printf("\n");
}
static void one(ULONG s, BOOL simple)
{
    static const ULONG m[] = { 0, HIRES, HIRES | SUPERHIRES, LACE, HIRES | LACE, HIRES | SUPERHIRES | LACE, DOUBLESCAN }; int i, k, res, n, r, dep; ULONG mode; seed = s; mode = m[simple ? 0 : rnd(7)]; res = mode & HIRES ? (mode & SUPERHIRES) == SUPERHIRES ? 4 : 2 : 1;
    InitView(&view); InitVPort(&vp); view.DxOffset = 129; view.DyOffset = 44; view.Modes = mode & LACE; dep = 1 + rnd(res == 1 ? 5 : 2); ri.BitMap = bm; vp.RasInfo = &ri; vp.DWidth = 320 * res; vp.DHeight = mode & LACE ? 200 : 100; if (!simple && !rnd(3)) vp.DxOffset = rnd(40), vp.DyOffset = rnd(40); vp.Modes = mode | SPRITES; view.ViewPort = &vp; vp.ColorMap = GetColorMap(32); (void)dep;
    InitRastPort(&rp); rp.BitMap = bm; memset(&gi, 0, sizeof(gi)); memset(vs, 0, sizeof(vs)); if (!(s % 3)) FreeSprite(0); gi.sprRsrvd = simple || rnd(2) ? 0xff : 1 + rnd(255); gi.nextLine = next; gi.lastColor = last; gi.leftmost = 1; gi.rightmost = 319; gi.topmost = 1; gi.bottommost = 99; gi.collHandler = &ct; InitGels(&head, &tail, &gi); rp.GelsInfo = &gi; for (i = 0; i < 8; i++) next[i] = 0, last[i] = NULL;
    fflush(stdout); printf("## %ld mode %lx at %d,%d reserved %02x next %d last %d\n", s, mode, vp.DxOffset, vp.DyOffset, (UBYTE)gi.sprRsrvd, gi.nextLine != NULL, gi.lastColor != NULL); n = simple ? 1 + rnd(4) : 1 + rnd(24); for (i = 0; i < 24; i++) for (k = 0; k < 3; k++) col[i][k] = rnd(4096);
    for (i = 0; i < n; i++) { struct VSprite *v = &vs[i]; v->Flags = VSPRITE | (rnd(6) ? 0 : MUSTDRAW); v->X = rnd(5) ? rnd(320 * res) : (int)rnd(500) - 60; v->Y = rnd(5) ? rnd(vp.DHeight) : (int)rnd(300) - 40; v->Height = 1 + rnd(30); v->Width = 1; v->Depth = 2; v->ImageData = (WORD *)(image + i * 100); v->SprColors = rnd(8) ? (WORD *)col[rnd(3) ? rnd(24) : 0] : NULL; v->PlanePick = 3; v->MeMask = v->HitMask = 0; AddVSprite(v, &rp); printf(" %d: %d,%d h %d flags %x colours %d\n", i, v->X, v->Y, v->Height, v->Flags, v->SprColors ? (int)((UWORD *)v->SprColors - col[0]) / 3 : -1); }
    fflush(stdout); if (MakeVPort(&view, &vp)) { printf("cannot\n"); FreeColorMap(vp.ColorMap); return; }
    { struct View *was = GfxBase->ActiView; WORD ox = rnd(3) ? 129 : 100 + rnd(50), oy = rnd(3) ? 44 : 30 + rnd(30); view.DxOffset = ox; view.DyOffset = oy; printf(" view %d,%d\n", ox, oy); MakeVPort(&view, &vp); MrgCop(&view); LoadView(&view); WaitTOF();
    for (r = 0; r < 2; r++) { SortGList(&rp); DrawGList(&rp, &vp); show(); printf(" flags"); for (i = 0; i < n; i++) printf(" %x", (UWORD)vs[i].Flags & ~VSOVERFLOW); printf(" old"); for (i = 0; i < n; i++) printf(" %d,%d", vs[i].OldX, vs[i].OldY); printf(" merge %ld\n", (LONG)MrgCop(&view)); if (view.LOFCprList) { int c; UWORD *w = view.LOFCprList->start; ULONG sum = 0; for (c = 0; c < view.LOFCprList->MaxCount; c++, w += 2) { if (all && (w[0] & 1 || w[0] < 0x90 && w[0] >= 0x80)) printf("\n   %04x,%04x:", w[0], w[1]); else if (all) printf(" %03x", w[0]); if (w[0] == 0xffff) break; if (w[0] < 0x90 && !(w[0] & 1) || w[0] >= 0xe0 && w[0] < 0x100) continue; if (w[0] >= 0x120 && w[0] < 0x140) sum = sum * 33 + (w[0] & 2 ? (UWORD)(w[1] - (UWORD)(ULONG)image) : 0); else sum = sum * 33 + w[0] + (w[0] & 1 ? 0 : w[1]); } printf(" merged %d %lx\n", c, sum); } for (i = 0; i < n; i++) if (rnd(2)) vs[i].Y += (int)rnd(9) - 4, vs[i].X += (int)rnd(9) - 4; }
    LoadView(was); WaitTOF(); WaitTOF(); }
    FreeVPortCopLists(&vp); if (view.LOFCprList) FreeCprList(view.LOFCprList); if (view.SHFCprList) FreeCprList(view.SHFCprList); FreeColorMap(vp.ColorMap);
}
int main(int c, char **v)
{
    ULONG i, a = c > 1 ? atol(v[1]) : 1, b = c > 2 ? atol(v[2]) : a; all = c > 3 && *v[3] == 'a'; setvbuf(stdout, NULL, _IOFBF, 16384); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39);
#ifdef OURS
    rom = GfxBase; GfxBase = ours = copy(); frames(TRUE);
#endif
    chip = AvailMem(MEMF_CHIP); image = AllocMem(8000, MEMF_CHIP | MEMF_CLEAR); bm = AllocBitMap(1344, 220, 2, BMF_CLEAR | BMF_DISPLAYABLE, NULL); for (i = 0; i < 4000; i++) image[i] = i; for (i = a; i <= b; i++) one(i, c > 3 && *v[3] == 's'), fflush(stdout);
    WaitBlit(); FreeBitMap(bm); FreeMem(image, 8000); chip -= AvailMem(MEMF_CHIP); if (chip > 0) printf("chip memory kept: %ld\n", chip);
#ifdef OURS
    frames(FALSE);
#endif
    printf("ended\n"); return 0;
}
