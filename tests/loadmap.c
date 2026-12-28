/* SPDX-License-Identifier: MPL-2.0 */
/* what LoadView, ScrollVPort, ChangeVPBitMap, SetRGB4, LoadRGB4 and WaitTOF change: GfxBase, the copper lists, the time they take */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/view.h>
#include <graphics/sprite.h>
#include <graphics/videocontrol.h>
#include <graphics/displayinfo.h>
#include <proto/exec.h>
#include <proto/graphics.h>
struct GfxBase *GfxBase;
#ifdef OURS
#include "gfxcopy.h"
#endif
#define SIZE 560
static UBYTE old[SIZE], now[SIZE]; static struct View view, view2; static struct ViewPort vp[2]; static struct RasInfo ri[2]; static struct BitMap *bm[3]; static UWORD *lof, *shf, *lof2, *copy1, *copy2; static LONG n1, n2; static struct CopIns *mid; static LONG nm;
static const char *name(ULONG v)
{
    static char b[40]; struct View *w = v == (ULONG)&view ? &view : v == (ULONG)&view2 ? &view2 : NULL; if (w) return w == &view ? "view" : "view2"; if (lof && v >= (ULONG)lof && v < (ULONG)lof + 800) sprintf(b, "lof+%ld", v - (ULONG)lof); else if (shf && v >= (ULONG)shf && v < (ULONG)shf + 800) sprintf(b, "shf+%ld", v - (ULONG)shf); else if (lof2 && v >= (ULONG)lof2 && v < (ULONG)lof2 + 800) sprintf(b, "lof2+%ld", v - (ULONG)lof2); else if (v == (ULONG)GfxBase->copinit) return "copinit"; else sprintf(b, "%08lx", v); return b;
}
static void keep(void) { WaitTOF(); Disable(); CopyMem(GfxBase, old, SIZE); Enable(); if (lof) CopyMem(lof, copy1, n1 * 4); if (shf) CopyMem(shf, copy2, n1 * 4); }
static void look(const char *t, ULONG lines)
{
    int i; Disable(); CopyMem(GfxBase, now, SIZE); Enable(); printf("%s: %s\n ", t, lines > 250 ? "waited" : "at once");
    for (i = 34; i < SIZE; i += 4) { int o = i & ~3; ULONG a = *(ULONG *)(old + o), b = *(ULONG *)(now + o); if (a != b && o != 184 && o != 188) { printf(" [%d] %s", o, name(a)); printf(">%s", name(b)); } }
    { UWORD *w = (UWORD *)GfxBase->copinit; printf(" start %03x %03x", w[7], w[11]); }
    printf("\n "); if (lof) for (i = 0; i < n1; i++) if (((ULONG *)lof)[i] != ((ULONG *)copy1)[i]) printf(" L%03x=%04x>%04x", lof[2 * i], copy1[2 * i + 1], lof[2 * i + 1]); if (shf) for (i = 0; i < n1; i++) if (((ULONG *)shf)[i] != ((ULONG *)copy2)[i]) printf(" S%03x=%04x>%04x", shf[2 * i], copy2[2 * i + 1], shf[2 * i + 1]); printf("\n");
}
static ULONG beam(void) { ULONG a, b; do a = GfxBase->VBCounter, b = VBeamPos(); while (a != GfxBase->VBCounter); return a * 313 + b; }
static int upto = 99, stage;
#define T(t, x) if (stage++ < upto) { ULONG a; keep(); a = beam(); x; a = beam() - a; look(t, a); }
static int make(ULONG mode, int w, int h, int d)
{
    int i; memset(vp, 0, sizeof(vp)); memset(ri, 0, sizeof(ri)); for (i = 0; i < 3; i++) if (!(bm[i] = AllocBitMap(w + 64, h + 20, d, BMF_CLEAR | BMF_DISPLAYABLE, NULL))) return 0;
    InitView(&view); InitView(&view2); view.Modes = view2.Modes = mode & LACE; InitVPort(vp); vp->RasInfo = ri; ri[0].BitMap = bm[0]; ri[0].Next = mode & DUALPF ? ri + 1 : NULL; ri[1].BitMap = bm[1]; vp->DWidth = w; vp->DHeight = h; vp->Modes = mode; view.ViewPort = view2.ViewPort = vp; vp->ColorMap = GetColorMap(32); { struct TagItem t[3] = { { VTAG_ATTACH_CM_SET, (ULONG)vp }, { TAG_DONE } }; VideoControl(vp->ColorMap, t); }
    if (MakeVPort(&view, vp) || MrgCop(&view2) || MrgCop(&view)) return 0; lof = view.LOFCprList->start; shf = view.SHFCprList ? view.SHFCprList->start : NULL; lof2 = view2.LOFCprList->start; n1 = view.LOFCprList->MaxCount; return 1;
}
static void gone(void) { FreeVPortCopLists(vp); FreeCprList(view.LOFCprList); FreeCprList(view2.LOFCprList); if (view.SHFCprList) FreeCprList(view.SHFCprList); if (view2.SHFCprList) FreeCprList(view2.SHFCprList); FreeColorMap(vp->ColorMap); FreeBitMap(bm[0]); FreeBitMap(bm[1]); FreeBitMap(bm[2]); lof = shf = lof2 = NULL; }
int main(int c, char **v)
{
    struct View *was; struct DBufInfo *db; static const UWORD col[4] = { 0x123, 0x456, 0x789, 0xabc }; static const ULONG col32[] = { 2UL << 16 | 1, 0x11111111, 0x22222222, 0x33333333, 0x44444444, 0x55555555, 0x66666666, 0 }; int i, step = 0; static const ULONG modes[] = { 0, LACE, HIRES, HAM, DUALPF, SPRITES };
    setvbuf(stdout, NULL, _IOLBF, 0); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); if (c > 1) step = atoi(v[1]); if (c > 2) upto = atoi(v[2]);
#ifdef OURS
    rom = GfxBase; GfxBase = ours = copy(); frames(TRUE);
#endif
    if (c > 1 && *v[1] == 's') { static const ULONG m[] = { 0, HIRES, HAM }; was = GfxBase->ActiView; for (i = 0; i < 3; i++) { static ULONG l[32 * 3 + 2]; struct SimpleSprite sp; UWORD *d = AllocMem(100, MEMF_CHIP | MEMF_CLEAR); int k; if (!make(m[i], m[i] & HIRES ? 640 : 320, 200, m[i] & HAM ? 6 : 4)) return 5; l[0] = 32UL << 16; sp.posctldata = d; sp.height = 16; sp.num = 0; LoadView(&view); WaitTOF(); printf("mode %lx, 100 calls in lines:", m[i]);
#define S(t, x) { ULONG a = beam(); for (k = 0; k < 100; k++) x; a = beam() - a; printf(" %s %ld", t, a); }
        S("MakeVPort", MakeVPort(&view, vp)) S("MrgCop", MrgCop(&view)) S("LoadView", LoadView(&view)) S("ScrollVPort", (ri[0].RxOffset = k & 31, ScrollVPort(vp))) S("SetRGB4", SetRGB4(vp, k & 15, k & 15, 3, 4)) S("SetRGB32", SetRGB32(vp, k & 15, (ULONG)k << 25, 3, 4)) S("LoadRGB4", LoadRGB4(vp, col, 4)) S("LoadRGB32", (l[1 + k % 90] = (ULONG)k << 24, LoadRGB32(vp, l))) S("MoveSprite", MoveSprite(vp, &sp, k, k)) printf("\n"); LoadView(was); WaitTOF(); WaitTOF(); FreeSprite(0); FreeMem(d, 100); gone(); }
#ifdef OURS
        frames(FALSE);
#endif
        printf("ended\n"); return 0; }
    copy1 = AllocMem(8000, MEMF_PUBLIC); copy2 = AllocMem(8000, MEMF_PUBLIC); was = GfxBase->ActiView; Forbid();
    for (i = 0; i < 6; i++) if (c < 2 || i == step) {
        printf("## mode %lx\n", modes[i]); if (!make(modes[i], modes[i] & HIRES ? 640 : 320, 100, modes[i] & HAM ? 6 : 2)) { printf("cannot\n"); continue; } keep();
        T("LoadView", LoadView(&view)); T("nothing", ; ); T("the same", LoadView(&view)); T("other", LoadView(&view2)); T("NULL", LoadView(NULL)); T("back", LoadView(&view));
        T("WaitTOF", WaitTOF()); T("WaitTOF after", WaitTOF()); T("WaitBOVP", WaitBOVP(vp)); { ULONG p; WaitTOF(); WaitBOVP(vp); p = VBeamPos(); printf("  line after WaitBOVP %s\n", p >= 0x2c + 99 && p < 0x2c + 110 ? "near the end" : "elsewhere"); }
        ri[0].RxOffset = 5; ri[0].RyOffset = 3; T("scroll 5,3", ScrollVPort(vp)); ri[0].RxOffset = 37; T("scroll 37", ScrollVPort(vp)); ri[0].BitMap = bm[2]; T("scroll bitmap", ScrollVPort(vp)); ri[1].RxOffset = 20; T("scroll second", ScrollVPort(vp)); vp->DxOffset = 3; T("moved viewport", ScrollVPort(vp)); vp->DxOffset = 0; T("moved back", ScrollVPort(vp));
        db = AllocDBufInfo(vp); T("change", ChangeVPBitMap(vp, bm[1], db)); printf("  bitmap %d\n", ri[0].BitMap == bm[1] ? 1 : ri[0].BitMap == bm[2] ? 2 : 0); T("change back", ChangeVPBitMap(vp, bm[0], db));
        { struct MsgPort *p = CreateMsgPort(), *q = CreateMsgPort(); static const WORD at[] = { 10, 60, 160, 300 }; int k; db->dbi_SafeMessage.mn_ReplyPort = p; db->dbi_DispMessage.mn_ReplyPort = q; keep(); for (k = 0; k < 4; k++) { struct Message *m; LONG a, sf = -1, e = -1, sl = 0, el = 0; while (VBeamPos() >= 5) ; while (VBeamPos() < at[k]) ; a = GfxBase->VBCounter; ChangeVPBitMap(vp, bm[(ULONG)(k & 1 ? 0 : 1)], db); while (sf < 0 || e < 0) { LONG l = VBeamPos(); if (sf < 0 && GetMsg(p)) sf = GfxBase->VBCounter - a, sl = l; if (e < 0 && GetMsg(q)) e = GfxBase->VBCounter - a, el = l; if (GfxBase->VBCounter - a > 10) break; } printf("changed at line %d: safe after %ld frames, line %ld, displayed after %ld, line %ld\n", at[k], sf, sl & ~7, e, el & ~7); } DeleteMsgPort(p); DeleteMsgPort(q); look("with messages", 0); } FreeDBufInfo(db);
        T("SetRGB4", SetRGB4(vp, 1, 1, 2, 3)); T("SetRGB4 17", SetRGB4(vp, 17, 4, 5, 6)); T("SetRGB32", SetRGB32(vp, 2, 0x12345678, 0x9abcdef0, 0x13579bdf)); T("LoadRGB4", LoadRGB4(vp, col, 4)); T("LoadRGB32", LoadRGB32(vp, col32)); printf("  colours"); { int k; for (k = 0; k < 20; k++) printf(" %03lx", GetRGB4(vp->ColorMap, k)); printf("\n"); }
        { struct CopList *l = vp->DspIns; int k; printf("  list"); for (k = 0; k < l->Count; k++) if ((l->CopIns[k].OpCode & 3) == 0 && ((l->CopIns[k].DESTADDR & 0xfff) >= 0x180 || (l->CopIns[k].DESTADDR & 0xfff) == 0x102 || (l->CopIns[k].DESTADDR & 0xfff) == 0x108)) printf(" %03x=%04x", l->CopIns[k].DESTADDR & 0xfff, (UWORD)l->CopIns[k].DESTDATA); printf("\n"); }
        T("colour 0", SetRGB4(vp, 0, 7, 8, 9)); T("colour 0 of 32", SetRGB32(vp, 0, 0x12345678, 0x9abcdef0, 0x13579bdf)); T("list", LoadRGB4(vp, col, 4)); T("only the map", SetRGB32CM(vp->ColorMap, 0, 0x99000000, 0x99000000, 0x11000000)); T("shown", LoadView(&view)); T("made", MakeVPort(&view, vp)); T("merged", MrgCop(&view)); T("shown", LoadView(&view));
        T("nothing", LoadView(NULL)); T("changed when off", SetRGB4(vp, 0, 3, 3, 3)); view.Modes |= 0x5000; T("view modes", LoadView(&view));
        if (stage < upto) { struct ViewPort *u = &vp[1]; *u = *vp; u->Next = NULL; u->DspIns = u->SprIns = u->ClrIns = NULL; u->UCopIns = NULL; vp->Next = u; vp->DyOffset = 120; u->DxOffset = 0; u->ColorMap = GetColorMap(32); SetRGB32CM(u->ColorMap, 0, 0xff000000, 0x11000000, 0); MakeVPort(&view, vp); MakeVPort(&view, u); T("merged two", MrgCop(&view)); lof = view.LOFCprList->start; shf = view.SHFCprList ? view.SHFCprList->start : NULL; n1 = view.LOFCprList->MaxCount < 1900 ? view.LOFCprList->MaxCount : 1900; { UWORD *h = u->ColorMap->ColorTable, *l = u->ColorMap->LowColorBits; printf("colour 0 in the maps: %x %x, attached: %x %x flags %x %x\n", h[0], l[0], *(UWORD *)vp->ColorMap->ColorTable, *(UWORD *)vp->ColorMap->LowColorBits, u->ColorMap->Flags, vp->ColorMap->Flags); } T("shown two", LoadView(&view)); T("colour 0 above", SetRGB4(u, 0, 1, 15, 1)); T("colour 0 below", SetRGB4(vp, 0, 1, 1, 15)); u->Modes |= VP_HIDE; T("above hidden", MrgCop(&view)); T("shown", LoadView(&view)); T("colour 0 hidden", SetRGB4(u, 0, 2, 2, 2)); T("scrolled hidden", (u->RasInfo->RxOffset = 5, ScrollVPort(u))); u->Modes &= ~VP_HIDE; T("back again", MrgCop(&view)); T("colour 0", SetRGB4(u, 0, 4, 4, 4)); vp->Next = NULL; T("taken out", MrgCop(&view)); T("colour of it", SetRGB4(u, 0, 5, 5, 5)); T("scrolled", (u->RasInfo->RxOffset = 9, ScrollVPort(u))); vp->Next = u; T("in again", MrgCop(&view)); vp->Next = NULL; T("out, old list", SetRGB4(u, 0, 6, 6, 6)); T("shown without", LoadView(&view)); T("colour now", SetRGB4(u, 0, 7, 7, 7)); FreeVPortCopLists(u); FreeColorMap(u->ColorMap); vp->Next = NULL; }
        LoadView(was); WaitTOF(); WaitTOF(); gone();
    }
    Permit();
#ifdef OURS
    frames(FALSE);
#endif
    printf("ended\n"); return 0;
}
