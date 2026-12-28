/* SPDX-License-Identifier: MPL-2.0 */
/* intcmp show [SCENE...]   prints what intuition.library does with classes, objects, images, borders and texts
 * intcmp ours [SCENE...]   the same with our calls (src/intuition)
 * intcmp rnd FROM TO [KIND]  3.1's calls and ours with the same random input: draw (classic images, borders, texts), object (images of the classes), ic (models and connections), misc, sys (system images)
 * intcmp speed              the time of both, in microseconds
 * tests/inttest.py runs it. */
#include <exec/types.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <intuition/classes.h>
#include <intuition/imageclass.h>
#include <intuition/icclass.h>
#include <intuition/pointerclass.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <graphics/gfxmacros.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
struct IntuitionBase *IntuitionBase; struct GfxBase *GfxBase; struct Library *UtilityBase;
unsigned long __stack = 40000;
#define R(r) __asm(#r)
static ULONG domethod(Class *c, APTR o, APTR msg) { return CallHookPkt(&c->cl_Dispatcher, o, msg); }
static ULONG meth(APTR o, ULONG id, ULONG a, ULONG b, ULONG c, ULONG d, ULONG e, ULONG f) { ULONG m[7]; m[0] = id; m[1] = a; m[2] = b; m[3] = c; m[4] = d; m[5] = e; m[6] = f; return domethod(OCLASS(o), o, m); }
#include "../src/intuition/calls.h"
#define X(n, o) extern void i_##n(void);
CALLS
#undef X
struct ours { struct IntuitionBase pub; struct GfxBase *gfx; struct Library *utility; struct MinList classes; struct timeval dblclick; };     /* as in intuition.h */
static struct IntuitionBase *rom, *ours;
static void stop(void) { printf("a call that is not ours\n"); }
static void setup(void)
{
    static const struct { WORD off; void (*f)(void); } c[] = {
#define X(n, o) { o, i_##n },
        CALLS { 0 } };
#undef X
    UBYTE *m = AllocMem(1500 + sizeof(struct ours), MEMF_PUBLIC | MEMF_CLEAR); struct ours *b = (struct ours *)(m + 1500); struct Preferences p; int i;
    rom = IntuitionBase; ours = (struct IntuitionBase *)b; for (i = 6; i < 1500; i += 6) { *(UWORD *)((UBYTE *)b - i) = 0x4ef9; *(APTR *)((UBYTE *)b - i + 2) = stop; } for (i = 0; c[i].off; i++) *(APTR *)((UBYTE *)b - c[i].off + 2) = c[i].f; CacheClearU();
    b->pub = *rom; b->gfx = GfxBase; b->utility = UtilityBase; GetPrefs(&p, sizeof(p)); b->dblclick = p.DoubleClick; { register struct ours *a6 __asm("a6") = b; __asm volatile ("jsr _i_classes" : : "r" (a6) : "d0", "d1", "a0", "a1", "cc", "memory"); }
}
static struct RastPort rp; static struct BitMap bm; static UWORD pens[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, ~0 }; static struct DrawInfo di;
#define W 96
#define H 40
static void fresh(void) { int i; InitRastPort(&rp); rp.BitMap = &bm; for (i = 0; i < 4; i++) memset(bm.Planes[i], i == 3 ? 0xff : 0, W / 8 * H); SetAPen(&rp, 14); SetBPen(&rp, 13); }    /* background 8 */
static void look(const char *n, int w, int h)
{
    int x, y; printf("%s: ap %d bp %d dm %d cp %d,%d pat %d mask %x flags %x font %d\n", n, rp.FgPen, rp.BgPen, rp.DrawMode, rp.cp_x, rp.cp_y, rp.AreaPtrn != 0, rp.Mask, rp.Flags, rp.Font != GfxBase->DefaultFont);
    for (y = 0; y < h; y++) { for (x = 0; x < w; x++) { ULONG p = ReadPixel(&rp, x, y); putchar(p == 8 ? '.' : "0123456789abcdef"[p & 15]); } putchar('\n'); }
}
static void image(const char *n, struct Image *i) { printf("%s: %d,%d %dx%d d%d data %s pick %d onoff %d next %s\n", n, i->LeftEdge, i->TopEdge, i->Width, i->Height, i->Depth, i->ImageData ? "yes" : "0", i->PlanePick, i->PlaneOnOff, i->NextImage ? "yes" : "0"); }
static void attrs(const char *n, APTR o) { ULONG t; int i; printf("%s get:", n); for (i = 1; i < 0x24; i++) { ULONG v = 0xdeadbeef; t = GetAttr(IA_Dummy + i, o, &v); if (t || v != 0xdeadbeef) printf(" %x=%lu:%lx", i, t, v > 0x10000 && v != 0xdeadbeef ? 0x99999 : v); } printf("\n"); }
static ULONG disp(register Class *c R(a0), register APTR o R(a2), register ULONG *m R(a1))
{
    printf(" [%lx", m[0]); if (m[0] == OM_NEW || m[0] == OM_SET || m[0] == OM_UPDATE || m[0] == OM_NOTIFY) { struct TagItem *t, *s = (struct TagItem *)m[1]; while ((t = NextTagItem(&s))) printf(" %lx=%lx", t->ti_Tag, t->ti_Data > 0x10000 ? 0x99999 : t->ti_Data); if (m[0] == OM_UPDATE || m[0] == OM_NOTIFY) printf(" flags %lx", m[3]); printf(" gi %lx", m[2]); }
    printf("]"); return CallHookPkt(&c->cl_Super->cl_Dispatcher, o, m);
}
static void cls(const char *n, Class *c) { if (!c) { printf("%s none\n", n); return; } printf("%s: id %s super %s off %d size %d sub %ld obj %ld flags %lx res %lx\n", n, c->cl_ID ? (char *)c->cl_ID : "-", c->cl_Super ? (char *)c->cl_Super->cl_ID : "-", c->cl_InstOffset, c->cl_InstSize, c->cl_SubclassCount, c->cl_ObjectCount, c->cl_Flags, c->cl_Reserved); }
#define SCENE(n) if (all || !strcmp(what, n)) { printf("== %s\n", n);
#define END }
#define NEW(id, ...) ({ ULONG _t[] = { __VA_ARGS__, 0, 0 }; NewObjectA(NULL, (STRPTR)id, (struct TagItem *)_t); })
#define SET(o, ...) ({ ULONG _t[] = { __VA_ARGS__, 0, 0 }; SetAttrsA(o, (struct TagItem *)_t); })
static ULONG fold(void);
static void show(const char *what)
{
    static const char *names[] = { "rootclass", "imageclass", "frameiclass", "sysiclass", "fillrectclass", "gadgetclass", "propgclass", "strgclass", "buttongclass", "frbuttonclass", "groupgclass", "icclass", "modelclass", "itexticlass", "pointerclass" };
    int all = !*what, i, j; ULONG mem;
    SCENE("class")
        for (i = 0; i < 15; i++) { APTR o; Class *c = MakeClass(NULL, (STRPTR)names[i], NULL, 4, 0); printf("%-14s ", names[i]); if (!c) { printf("none\n"); continue; } cls("super", c->cl_Super); printf("  own off %d size %d %ld ud %lx entry %d sub %d\n", c->cl_InstOffset, c->cl_InstSize, c->cl_Flags, c->cl_UserData, c->cl_Dispatcher.h_Entry != 0, c->cl_Dispatcher.h_SubEntry != 0); printf("  free %d\n", FreeClass(c)); }
        { Class *a, *b, *c; APTR o, p; mem = AvailMem(0); a = MakeClass((STRPTR)"test.a", (STRPTR)"rootclass", NULL, 6, 0); printf("size %ld\n", mem - AvailMem(0)); a->cl_Dispatcher.h_Entry = (APTR)disp; cls("a", a);
          printf("same id, not added: "); b = MakeClass((STRPTR)"test.a", (STRPTR)"rootclass", NULL, 6, 0); cls("b", b); if (b) FreeClass(b);
          printf("new by name before AddClass %d\n", NewObjectA(NULL, (STRPTR)"test.a", NULL) != 0); AddClass(a); cls("added", a); b = MakeClass((STRPTR)"test.a", (STRPTR)"rootclass", NULL, 6, 0); printf("same id, added: "); cls("b", b); if (b) FreeClass(b);
          b = MakeClass((STRPTR)"Test.A", (STRPTR)"rootclass", NULL, 6, 0); printf("other case: "); cls("b", b); if (b) FreeClass(b);
          b = MakeClass((STRPTR)"test.b", (STRPTR)"test.a", NULL, 3, 0); b->cl_Dispatcher.h_Entry = (APTR)disp; cls("b", b); cls("a", a); c = MakeClass(NULL, NULL, b, 1, 0x1234); c->cl_Dispatcher.h_Entry = (APTR)disp; cls("c", c); FreeClass(c);
          mem = AvailMem(0); o = NewObjectA(b, NULL, NULL); printf("\nobject size %ld class ok %d\n", mem - AvailMem(0), OCLASS(o) == b); cls("b", b); cls("a", a); printf("free with object %d ", FreeClass(b)); cls("b", b);
          printf("set %ld", SetAttrsA(o, NULL)); { ULONG v = 5; ULONG r = GetAttr(IA_Left, o, &v); printf(" get %ld %ld", r, v); } printf(" unknown %ld\n", meth(o, 0x777, 0, 0, 0, 0, 0, 0));
          { struct List l; struct Node *n; APTR st; p = NewObjectA(a, NULL, NULL); l.lh_Head = (struct Node *)&l.lh_Tail; l.lh_Tail = 0; l.lh_TailPred = (struct Node *)&l.lh_Head; printf(" addtail %ld", meth(o, OM_ADDTAIL, (ULONG)&l, 0, 0, 0, 0, 0)); printf(" addtail %ld", meth(p, OM_ADDTAIL, (ULONG)&l, 0, 0, 0, 0, 0));
            st = l.lh_Head; { APTR x; while ((x = NextObject(&st))) printf(" next %d", x == o ? 1 : x == p ? 2 : 9); } printf(" remove %ld", meth(o, OM_REMOVE, 0, 0, 0, 0, 0, 0)); printf(" remove %ld\n", meth(p, OM_REMOVE, 0, 0, 0, 0, 0, 0)); }
          printf("notify %ld", meth(o, OM_NOTIFY, 0, 0, 0, 0, 0, 0)); printf(" update %ld", meth(o, OM_UPDATE, 0, 0, 0, 0, 0, 0)); printf(" dispose %ld\n", meth(o, OM_DISPOSE, 0, 0, 0, 0, 0, 0)); DisposeObject(p); cls("b", b); cls("a", a);
          printf("free a with subclass %d; ", FreeClass(a)); cls("a", a); printf("new by name after that %d\n", (p = NewObjectA(NULL, (STRPTR)"test.a", NULL)) != 0); if (p) DisposeObject(p); printf("free b %d a %d\n", FreeClass(b), FreeClass(a));
          printf("no super: "); cls("", MakeClass((STRPTR)"q", (STRPTR)"nosuchclass", NULL, 0, 0)); printf("no such %d\n", NewObjectA(NULL, (STRPTR)"nosuchclass", NULL) != 0); printf("null dispose\n"); DisposeObject(NULL); }
    END
    SCENE("image")
        { struct Image *im; static UWORD d[] = { 0xf0f0, 0x8001, 0x8001, 0xf0f0 }; ULONG v; im = NEW("imageclass", TAG_IGNORE, 0); image("empty", im); attrs("empty", im); printf("set %ld", SET(im, IA_Left, 3)); printf(" set0 %ld", SET(im, TAG_IGNORE, 0)); printf(" setun %ld", SET(im, 0x80000999, 0)); printf(" setpen %ld", SET(im, IA_FGPen, 3)); printf(" setall %ld\n", SET(im, IA_Left, -5, IA_Top, 7, IA_Width, 12, IA_Height, 4, IA_FGPen, 0x105, IA_BGPen, 2, IA_Data, (ULONG)d)); image("set", im); attrs("set", im);
          for (i = 0; i < 6; i++) { static const WORD pt[] = { -5, 7, 6, 10, 7, 10, 6, 11, -6, 7, 0, 6 }; ULONG m[2]; m[0] = IM_HITTEST; m[1] = (ULONG)(UWORD)pt[i * 2] << 16 | (UWORD)pt[i * 2 + 1]; printf(" hit %ld/%d", domethod(OCLASS(im), im, m), PointInImage(m[1], im)); }
          printf("\n"); for (i = 0x202; i < 0x20c; i++) if (i != 0x203 && i != 0x207) { ULONG m[8]; fresh(); m[0] = i; m[1] = (ULONG)&rp; m[2] = 10 << 16 | 2; if (i == 0x202 || i == 0x206) { m[3] = 0; m[4] = (ULONG)&di; m[5] = 8 << 16 | 3; } else m[3] = 8 << 16 | 3; if (i == 0x208) { m[1] = 2 << 16 | 8; m[2] = 20 << 16 | 20; } v = domethod(OCLASS(im), im, m); printf("%x -> %ld ", i, v); look("m", 32, 14); }
          { struct IBox a = { 1, 2, 30, 8 }, b = { 9, 9, 9, 9 }; v = meth(im, IM_FRAMEBOX, (ULONG)&a, (ULONG)&b, 0, 0, 0, 0); printf("framebox %ld %d,%d %dx%d\n", v, b.Left, b.Top, b.Width, b.Height); } DisposeObject(im);
          im = NEW("imageclass", IA_Data, (ULONG)d, IA_Width, 16, IA_Height, 4, IA_Pens, (ULONG)pens, IA_LineWidth, 3); image("new", im); attrs("new", im); DisposeObject(im); }
    END
    SCENE("frame")
        { struct Image *im = NEW("frameiclass", TAG_IGNORE, 0); image("empty", im); attrs("frame", im); fresh(); DrawImageState(&rp, im, 2, 1, 0, &di); look("empty", 20, 14); DisposeObject(im);
          for (i = 0; i < 8; i++) for (j = 0; j < 4; j++) { char n[40]; struct IBox a = { 1, 2, 30, 8 }, b = { 9, 9, 40, 20 }; ULONG v; im = NEW("frameiclass", IA_FrameType, i, IA_Left, 1, IA_Top, 1, IA_Width, 18, IA_Height, 9, IA_Recessed, j & 1, IA_EdgesOnly, j >> 1); fresh(); DrawImageState(&rp, im, 1, 1, 0, &di); sprintf(n, "type %d recessed %d edges %d", i, j & 1, j >> 1); if (i < 5) look(n, 24, 12);
              if (!j) { attrs("t", im); v = meth(im, IM_FRAMEBOX, (ULONG)&a, (ULONG)&b, (ULONG)&di, 0, 0, 0); printf("framebox %ld %d,%d %dx%d", v, b.Left, b.Top, b.Width, b.Height); b.Left = b.Top = 9; b.Width = 40; b.Height = 20; v = meth(im, IM_FRAMEBOX, (ULONG)&a, (ULONG)&b, (ULONG)&di, 1, 0, 0); printf("  specify %ld %d,%d %dx%d", v, b.Left, b.Top, b.Width, b.Height); v = meth(im, IM_FRAMEBOX, (ULONG)&a, (ULONG)&b, 0, 0, 0, 0); printf("  noinfo %ld %d,%d %dx%d\n", v, b.Left, b.Top, b.Width, b.Height); } DisposeObject(im); }
          im = NEW("frameiclass", IA_Width, 12, IA_Height, 6); for (i = 1; i < 10; i++) { char n[20]; fresh(); DrawImageState(&rp, im, 1, 1, i, &di); sprintf(n, "state %d", i); look(n, 16, 8); } fresh(); DrawImageState(&rp, im, 1, 1, 0, NULL); look("no drawinfo", 16, 8); fresh(); DrawImageState(&rp, im, 1, 1, 1, NULL); look("no drawinfo sel", 16, 8);
          SET(im, IA_FGPen, 9, IA_BGPen, 10); image("pens", im); fresh(); DrawImageState(&rp, im, 1, 1, 0, &di); look("pens set", 16, 8); fresh(); DrawImage(&rp, im, 1, 1); look("drawimage", 16, 8); printf("set %ld %ld %ld\n", SET(im, IA_Recessed, 1), SET(im, IA_Width, 14), SET(im, TAG_IGNORE, 0)); SET(im, IA_Recessed, 0);
          { ULONG m[6]; fresh(); m[0] = IM_DRAWFRAME; m[1] = (ULONG)&rp; m[2] = 1 << 16 | 1; m[3] = 0; m[4] = (ULONG)&di; m[5] = 20 << 16 | 10; printf("drawframe %ld ", domethod(OCLASS(im), im, m)); look("", 24, 12); m[0] = IM_ERASEFRAME; m[3] = 10 << 16 | 5; printf("eraseframe %ld ", domethod(OCLASS(im), im, m)); look("", 24, 12); EraseImage(&rp, im, 1, 1); look("erase", 24, 12); } DisposeObject(im);
          for (i = 0; i < 4; i++) for (j = 1; j < 5; j++) { char n[40]; im = NEW("frameiclass", IA_FrameType, i, IA_Width, j, IA_Height, 5 - j); fresh(); DrawImageState(&rp, im, 1, 1, 0, &di); sprintf(n, "small %d %dx%d", i, j, 5 - j); look(n, 12, 7); DisposeObject(im); } }
    END
    SCENE("fill")
        { static UWORD pat[] = { 0xaaaa, 0x5555 }; struct Image *im = NEW("fillrectclass", TAG_IGNORE, 0); image("empty", im); attrs("fill", im); fresh(); DrawImageState(&rp, im, 2, 1, 0, &di); look("empty", 20, 10); SET(im, IA_Width, 12, IA_Height, 6, IA_FGPen, 5, IA_BGPen, 6); fresh(); DrawImageState(&rp, im, 2, 1, 0, &di); look("plain", 20, 10); printf("setmode %ld pattern %ld\n", SET(im, IA_Mode, JAM1), SET(im, IA_APattern, (ULONG)pat, IA_APatSize, 1)); attrs("fill", im);
          for (i = 0; i < 4; i++) { char n[20]; SET(im, IA_Mode, i); for (j = 0; j < 3; j++) { fresh(); DrawImageState(&rp, im, 2, 1, j, j ? NULL : &di); sprintf(n, "mode %d state %d", i, j); look(n, 20, 8); } } { ULONG m[6]; fresh(); m[0] = IM_DRAWFRAME; m[1] = (ULONG)&rp; m[2] = 1 << 16 | 1; m[3] = 0; m[4] = (ULONG)&di; m[5] = 20 << 16 | 8; printf("drawframe %ld ", domethod(OCLASS(im), im, m)); look("", 24, 10); } DisposeObject(im); }
    END
    SCENE("itext")
        { static struct TextAttr ta = { (STRPTR)"topaz.font", 8, 0, 0 }; static struct IntuiText t2 = { 3, 0, JAM1, 10, 9, &ta, (STRPTR)"j", NULL }, t = { 2, 5, JAM2, 1, 1, &ta, (STRPTR)"Ag", &t2 }; struct Image *im = NEW("itexticlass", TAG_IGNORE, 0); image("empty", im); attrs("itext", im); fresh(); DrawImageState(&rp, im, 2, 1, 0, &di); look("empty", 10, 3); printf("set %ld\n", SET(im, IA_Data, (ULONG)&t, IA_FGPen, 7)); image("set", im);
          for (i = 0; i < 3; i++) { fresh(); DrawImageState(&rp, im, 2, 1, i, &di); look("text", 32, 20); } DisposeObject(im); fresh(); PrintIText(&rp, &t, 3, 0); look("printitext", 32, 20); printf("length %ld", IntuiTextLength(&t)); t.ITextFont = NULL; printf(" %ld\n", IntuiTextLength(&t)); t.ITextFont = &ta; }
    END
    SCENE("ic")
        { static struct TagItem map[] = { { IA_Left, IA_Top }, { IA_Width, 0x80000123 }, { IA_Top, 0 }, { 0, 0 } }; Class *a = MakeClass((STRPTR)"spy", (STRPTR)"imageclass", NULL, 0, 0); APTR o, ic, ic2, mo, x; ULONG t[] = { IA_Left, 4, IA_Width, 5, IA_Top, 6, IA_Height, 7, 0, 0 }; a->cl_Dispatcher.h_Entry = (APTR)disp;
          o = NewObjectA(a, NULL, NULL); ic = NEW("icclass", ICA_TARGET, (ULONG)o); printf("\nic notify"); printf(" -> %lx", meth(ic, OM_NOTIFY, (ULONG)t, 0, 0, 0, 0, 0)); printf("\nic update"); printf(" -> %lx", meth(ic, OM_UPDATE, (ULONG)t, 0, 1, 0, 0, 0)); printf("\nic set"); printf(" -> %lx", SET(ic, IA_Left, 1)); printf("\nmap %lx", SET(ic, ICA_MAP, (ULONG)map)); printf("\nic update"); printf(" -> %lx", meth(ic, OM_UPDATE, (ULONG)t, 0, 1, 0, 0, 0)); printf("\nmap after %lx %lx  tags after %lx %lx", map[0].ti_Tag, map[0].ti_Data, t[0], t[2]);
          printf("\nloops %lx", meth(ic, ICM_SETLOOP, 0, 0, 0, 0, 0, 0)); printf(" %lx", meth(ic, ICM_CHECKLOOP, 0, 0, 0, 0, 0, 0)); printf(" %lx", meth(ic, ICM_SETLOOP, 0, 0, 0, 0, 0, 0)); printf(" %lx ", meth(ic, ICM_CHECKLOOP, 0, 0, 0, 0, 0, 0)); printf("update"); printf(" -> %lx", meth(ic, OM_UPDATE, (ULONG)t, 0, 0, 0, 0, 0)); printf(" clear %lx", meth(ic, ICM_CLEARLOOP, 0, 0, 0, 0, 0, 0)); printf(" %lx", meth(ic, ICM_CHECKLOOP, 0, 0, 0, 0, 0, 0)); meth(ic, ICM_CLEARLOOP, 0, 0, 0, 0, 0, 0);
          { ULONG v = 77; ULONG r = GetAttr(ICA_TARGET, ic, &v); printf("\nget %lx %d", r, v == (ULONG)o); r = GetAttr(ICA_MAP, ic, &v); printf(" %lx %d", r, v == (ULONG)map); }
          ic2 = NEW("icclass", ICA_TARGET, (ULONG)o); mo = NEW("modelclass", ICA_TARGET, (ULONG)o); printf("\naddmember"); printf(" %lx", meth(mo, OM_ADDMEMBER, (ULONG)ic, 0, 0, 0, 0, 0)); printf(" %lx", meth(mo, OM_ADDMEMBER, (ULONG)ic2, 0, 0, 0, 0, 0)); printf("\nmodel notify"); printf(" -> %lx", meth(mo, OM_NOTIFY, (ULONG)t, 0, 0, 0, 0, 0)); printf("\nmodel update"); printf(" -> %lx", meth(mo, OM_UPDATE, (ULONG)t, 0, 1, 0, 0, 0)); printf("\nmodel set"); printf(" -> %lx", SET(mo, IA_Left, 3));
          printf("\nremmember"); printf(" %lx", meth(mo, OM_REMMEMBER, (ULONG)ic2, 0, 0, 0, 0, 0)); printf("\nupdate"); printf(" -> %lx", meth(mo, OM_UPDATE, (ULONG)t, 0, 1, 0, 0, 0)); mem = AvailMem(0); printf("\ndispose"); DisposeObject(mo); printf(" freed %ld", AvailMem(0) - mem); DisposeObject(ic2); printf("\nspy dispose"); DisposeObject(o); printf(" free %d\n", FreeClass(a)); }
    END
    SCENE("sys")
        for (j = 0; j < 3; j++) for (i = 0; i < 18; i++) { int k; struct Image *im = NEW("sysiclass", SYSIA_Which, i, SYSIA_Size, j, SYSIA_DrawInfo, (ULONG)&di); printf("which %x size %d: ", i, j); if (!im) { printf("none\n"); continue; } image("", im); if (!j) attrs("sys", im);
            for (k = 0; k < 9; k++) { ULONG f; char n[8]; fresh(); DrawImageState(&rp, im, 1, 1, k, &di); f = fold(); if (k == 0 || k == 1 || k == 5 || k == 6) { sprintf(n, "s%d", k); look(n, im->Width + 2 < W ? im->Width + 2 : W, im->Height + 2 < 36 ? im->Height + 2 : 36); } else printf("s%d %lx\n", k, f); } DisposeObject(im); }
    END
    SCENE("syssize")
        { static const WORD wh[][2] = { { 0, 0 }, { 30, 0 }, { 0, 20 }, { 30, 20 }, { 12, 8 }, { 7, 5 }, { 60, 34 } }; static const UBYTE fy[] = { 6, 8, 9, 11, 13, 16, 20, 24 }; for (i = 0; i < 18; i++) { if (i == 4 || i > 5 && i < 10) continue; for (j = 0; j < 7; j++) { ULONG t[13]; struct Image *im; int k = 0; t[k++] = SYSIA_Which; t[k++] = i; t[k++] = SYSIA_DrawInfo; t[k++] = (ULONG)&di; if (wh[j][0]) { t[k++] = IA_Width; t[k++] = wh[j][0]; } if (wh[j][1]) { t[k++] = IA_Height; t[k++] = wh[j][1]; } t[k] = 0; im = NewObjectA(0, (STRPTR)"sysiclass", (APTR)t); if (im) { fresh(); DrawImageState(&rp, im, 1, 1, 0, &di); printf("%d: %dx%d -> %dx%d at %d", i, wh[j][0], wh[j][1], im->Width, im->Height, im->LeftEdge); if (j == 3 || j == 4) look("", im->Width + 2, im->Height + 2); else printf("\n"); DisposeObject(im); } else printf("%d none\n", i); }
              for (j = 0; j < 8; j++) { struct TextFont f = *di.dri_Font; struct Image *im; f.tf_YSize = fy[j]; f.tf_Baseline = fy[j] * 3 / 4; im = NEW("sysiclass", SYSIA_Which, i, SYSIA_DrawInfo, (ULONG)&di, SYSIA_ReferenceFont, (ULONG)&f); if (im) { printf(" f%d %dx%d", fy[j], im->Width, im->Height); DisposeObject(im); } } printf("\n"); } }
    END
    SCENE("sysfont")
        { static const UBYTE fy[] = { 11, 13, 16, 24 }; for (i = 14; i < 18; i++) for (j = 0; j < 4; j++) { struct TextFont f = *di.dri_Font; struct Image *im; f.tf_YSize = fy[j]; f.tf_Baseline = fy[j] * 3 / 4; im = NEW("sysiclass", SYSIA_Which, i, SYSIA_DrawInfo, (ULONG)&di, SYSIA_ReferenceFont, (ULONG)&f); fresh(); DrawImageState(&rp, im, 1, 1, 1, &di); printf("%d font %d", i, fy[j]); look("", im->Width + 2, im->Height + 2); DisposeObject(im); }
          for (j = 0; j < 4; j++) { static const UBYTE x[] = { 22, 22, 22, 44, 44, 44, 11, 22 }; struct DrawInfo d = di; d.dri_Resolution.X = x[j * 2]; d.dri_Resolution.Y = x[j * 2 + 1]; printf("res %d,%d:", x[j * 2], x[j * 2 + 1]); for (i = 0; i < 18; i++) { int k; if (i == 4 || i > 5 && i < 10) continue; for (k = 0; k < 3; k++) { struct Image *im = NEW("sysiclass", SYSIA_Which, i, SYSIA_DrawInfo, (ULONG)&d, SYSIA_Size, k); printf(" %d/%d:%dx%d", i, k, im->Width, im->Height); DisposeObject(im); } } printf("\n"); } }
    END
    SCENE("sysmono")
        { static UWORD mono[] = { 0, 1, 1, 1, 1, 1, 0, 0, 1, 0, 1, 1, ~0 }, four[] = { 0, 1, 1, 2, 1, 3, 1, 0, 2, 1, 2, 1, ~0 }; int k; for (k = 0; k < 3; k++) { struct DrawInfo d = di; d.dri_Pens = k < 2 ? mono : four; d.dri_Depth = k < 2 ? 1 : 2; d.dri_Flags = k ? 0 : DRIF_NEWLOOK; for (i = 0; i < 18; i++) { static const UBYTE st[] = { 0, 1, 5 }; struct Image *im = NEW("sysiclass", SYSIA_Which, i, SYSIA_DrawInfo, (ULONG)&d); if (!im) continue; for (j = 0; j < 3; j++) { fresh(); DrawImageState(&rp, im, 1, 1, st[j], &d); printf("m%d w%d s%d", k, i, st[j]); look("", im->Width + 2, im->Height + 2); } DisposeObject(im); } } }
    END
    SCENE("sysdirect")        /* ours only: with too many sizes to keep a picture of it is drawn directly, which has to look the same */
        { int n = 0, bad = 0; for (i = 0; i < 18; i++) for (j = 0; j < 12; j++) { struct DrawInfo d = di; struct Image *a, *b; ULONG f; int k; d.dri_Flags = j & 1 ? DRIF_NEWLOOK : 0; a = NEW("sysiclass", SYSIA_Which, i, SYSIA_DrawInfo, (ULONG)&d, SYSIA_Size, j / 2 % 3); b = NEW("sysiclass", SYSIA_Which, i, SYSIA_DrawInfo, (ULONG)&d, SYSIA_Size, j / 2 % 3); if (!a) continue; k = b->Height; for (b->Height = 1; b->Height < 8; b->Height++) DrawImageState(&rp, b, 1, 1, 0, &d); b->Height = k; k = j / 6 ? 1 : 5; fresh(); DrawImageState(&rp, a, 1, 1, k, &d); f = fold(); fresh(); DrawImageState(&rp, b, 1, 1, k, &d); n++; if (f != fold()) { bad++; printf("%d %d differs\n", i, j); } DisposeObject(a); DisposeObject(b); } printf("direct: %d compared, %d differ\n", n, bad); }
    END
    SCENE("sysset")
        { struct Image *im = NEW("sysiclass", SYSIA_Which, 3, SYSIA_DrawInfo, (ULONG)&di); printf("set %ld", SET(im, IA_Left, 3)); image("", im); printf("set %ld", SET(im, IA_Width, 9, IA_Height, 7)); image("", im); fresh(); DrawImageState(&rp, im, 1, 1, 0, &di); look("", 24, 14); printf("which %ld", SET(im, SYSIA_Which, 2)); image("", im); printf("pens %ld", SET(im, IA_FGPen, 3, IA_BGPen, 1)); image("", im); fresh(); DrawImageState(&rp, im, 1, 1, 0, &di); look("", 24, 14); fresh(); DrawImage(&rp, im, 1, 1); look("nodi", 24, 14); DisposeObject(im); }
    END
    SCENE("sysno1") { struct Image *im = NEW("sysiclass", SYSIA_DrawInfo, (ULONG)&di); printf("no which %d\n", im != 0); if (im) { image("", im); DisposeObject(im); } im = NEW("sysiclass", SYSIA_Which, 99, SYSIA_DrawInfo, (ULONG)&di); printf("which 99 %d\n", im != 0); if (im) DisposeObject(im); } END
    SCENE("sysno2") { struct Image *im = NEW("sysiclass", SYSIA_Which, 3); printf("no info %d\n", im != 0); if (im) { image("", im); fresh(); DrawImageState(&rp, im, 1, 1, 0, &di); look("", 24, 14); DisposeObject(im); } } END
    SCENE("sysno3") { struct Image *im = NEW("sysiclass", SYSIA_Which, 3, IA_Pens, (ULONG)pens); printf("pens %d\n", im != 0); if (im) { image("", im); fresh(); DrawImageState(&rp, im, 1, 1, 0, &di); look("", 24, 14); DisposeObject(im); } } END
    SCENE("pointer")
        { static struct BitMap pb; APTR o; static UWORD pd[2][16] = { { 0x8001, 0x4002, 0xffff }, { 0x1111, 0x2222, 0x3333 } }; UWORD *pc = AllocMem(400, MEMF_CHIP | MEMF_CLEAR); ULONG v, r; InitBitMap(&pb, 2, 16, 12); CopyMem(pd, pc, 6); CopyMem(pd[1], pc + 20, 6); pb.Planes[0] = (PLANEPTR)pc; pb.Planes[1] = (PLANEPTR)(pc + 20);
          o = NEW("pointerclass", TAG_IGNORE, 0); printf("nothing %d\n", o != 0); if (o) DisposeObject(o); mem = AvailMem(0); o = NEW("pointerclass", POINTERA_BitMap, (ULONG)&pb, POINTERA_XOffset, -3, POINTERA_YOffset, -4); printf("bitmap %d taken %ld\n", o != 0, mem - AvailMem(0));
          for (i = 0; i < 12; i++) { v = 77; r = GetAttr(POINTERA_Dummy + i, o, &v); printf(" %d:%ld,%lx", i, r, v > 0x10000 ? 0x99999 : v); } v = 0; r = GetAttr(0x80039000, o, &v); printf(" sprite %ld", r); printf("\nset %ld\n", SET(o, POINTERA_XOffset, -1)); { UWORD *w = (UWORD *)o; for (i = 0; i < 7; i++) printf(" %x", w[i]); } printf("\n"); DisposeObject(o); printf("left %ld\n", mem - AvailMem(0)); FreeMem(pc, 400); }
    END
    SCENE("info")
        { struct Screen *s = LockPubScreen(0); struct DrawInfo *d, *e; int n; for (n = 0; n < 4; n++) { if (n == 1) { static UWORD pp[] = { ~0 }; s = OpenScreenTags(0, SA_Depth, 2, SA_Pens, (ULONG)pp, SA_Behind, 1, TAG_DONE); } if (n == 2) s = OpenScreenTags(0, SA_Depth, 1, SA_Behind, 1, TAG_DONE); if (n == 3) { static UWORD pp[] = { 3, 2, 1, 0, 1, ~0 }; s = OpenScreenTags(0, SA_Depth, 4, SA_Pens, (ULONG)pp, SA_DisplayID, 0x8000, SA_Behind, 1, TAG_DONE); } if (!s) { printf("no screen\n"); continue; }
            d = GetScreenDrawInfo(s); e = GetScreenDrawInfo(s); printf("screen %d: same %d version %d numpens %d depth %d res %d,%d flags %lx font %d check %d amiga %d res %lx %lx %lx pens", n, d == e, d->dri_Version, d->dri_NumPens, d->dri_Depth, d->dri_Resolution.X, d->dri_Resolution.Y, d->dri_Flags, d->dri_Font == s->RastPort.Font, d->dri_CheckMark != 0, d->dri_AmigaKey != 0, d->dri_Reserved[0], d->dri_Reserved[1], d->dri_Reserved[2]); for (i = 0; i < 14; i++) printf(" %x", d->dri_Pens[i]); printf(" inside screen %ld\n", (LONG)d - (LONG)s); if (d->dri_CheckMark) { image("check", d->dri_CheckMark); image("amiga", d->dri_AmigaKey); } FreeScreenDrawInfo(s, d); FreeScreenDrawInfo(s, e); if (n) CloseScreen(s); else UnlockPubScreen(0, s); } }
    END
    SCENE("misc")
        { struct Remember *r = NULL, *q; APTR p; mem = AvailMem(0); p = AllocRemember(&r, 100, MEMF_PUBLIC); printf("remember %d size %ld taken %ld next %d", r->Memory == p, r->RememberSize, mem - AvailMem(0), r->NextRemember != 0); q = r; AllocRemember(&r, 20, 0); printf(" order %d", r->NextRemember == q); printf(" too big %d %d", AllocRemember(&r, 0x7ffffff0, 0) != 0, r->NextRemember == q); FreeRemember(&r, TRUE); printf(" left %ld r %d", mem - AvailMem(0), r != 0); p = AllocRemember(&r, 100, 0); FreeRemember(&r, FALSE); printf(" kept %ld r %d\n", mem - AvailMem(0), r != 0); FreeMem(p, 100);
          { struct Preferences pr; GetPrefs(&pr, sizeof(pr)); printf("dbl %ld %ld:", pr.DoubleClick.tv_secs, pr.DoubleClick.tv_micro); for (i = 0; i < 12; i++) { static const ULONG c[] = { 10, 0, 11, 0, 10, 0, 11, 499999, 10, 0, 11, 500000, 10, 0, 11, 500001, 10, 900000, 12, 100000, 10, 900000, 12, 399999, 10, 900000, 12, 400000, 10, 900000, 12, 400001, 10, 5, 10, 0, 10, 0, 9, 0, 10, 0, 12, 0, 0xffffffff, 0, 0, 0 }; printf(" %d", DoubleClick(c[i * 4], c[i * 4 + 1], c[i * 4 + 2], c[i * 4 + 3])); } printf("\n"); } }
    END
}
static ULONG seed; static ULONG rnd(ULONG n) { seed = seed * 1103515245 + 12345; return (seed >> 8 & 0xffff) % n; }
static char lg[2][6000]; static int ln, side; 
static void note(const char *f, ...) { va_list a; va_start(a, f); if (ln < 5800) ln += vsprintf(lg[side] + ln, f, a); va_end(a); }
static ULONG fold(void) { ULONG s = 0; int i, j; for (i = 0; i < 4; i++) { ULONG *p = (ULONG *)bm.Planes[i]; for (j = 0; j < W / 32 * H; j++) s = (s << 5 | s >> 27) + p[j]; } return s; }
static ULONG spy(register Class *c R(a0), register APTR o R(a2), register ULONG *m R(a1))
{
    note("[%lx", m[0]); if (m[0] == OM_NEW || m[0] == OM_SET || m[0] == OM_UPDATE || m[0] == OM_NOTIFY) { struct TagItem *t, *s = (struct TagItem *)m[1]; while ((t = NextTagItem(&s))) note(" %lx=%lx", t->ti_Tag, t->ti_Data); if (m[0] == OM_UPDATE || m[0] == OM_NOTIFY) note(" f%lx", m[3]); note(" g%lx", m[2]); }
    note("]"); return CallHookPkt(&c->cl_Super->cl_Dispatcher, o, m);
}
static UWORD *chip; static UWORD tagpat[8] = { 0xaaaa, 0x5555, 0xf0f0, 0x0f0f, 0x1234, 0x8001, 0xffff, 0x3c3c };
static struct TextAttr fonts[4] = { { (STRPTR)"topaz.font", 8, 0, 0 }, { (STRPTR)"topaz.font", 9, 0, 0 }, { (STRPTR)"topaz.font", 8, FSF_BOLD, 0 }, { (STRPTR)"topaz.font", 8, FSF_UNDERLINED | FSF_ITALIC, 0 } };
static UBYTE shot[2][30][W * H]; static int nshot; static BOOL pics;
static void state(void) { if (pics && nshot < 30) { int x, y; for (y = 0; y < H; y++) for (x = 0; x < W; x++) shot[side][nshot][y * W + x] = ReadPixel(&rp, x, y); } nshot++; note("| ap %d bp %d dm %d cp %d,%d mask %x fl %x lp %x pic %lx\n", rp.FgPen, rp.BgPen, rp.DrawMode, rp.cp_x, rp.cp_y, rp.Mask, rp.Flags, rp.LinePtrn, fold()); }
static void before(void) { int i, j; for (i = 0; i < 4; i++) for (j = 0; j < W / 16 * H; j++) ((UWORD *)bm.Planes[i])[j] = rnd(65536); InitRastPort(&rp); rp.BitMap = &bm; SetAPen(&rp, rnd(16)); SetBPen(&rp, rnd(16)); SetDrMd(&rp, rnd(8)); if (!rnd(4)) rp.Mask = rnd(16); if (!rnd(4)) SetDrPt(&rp, rnd(65536)); Move(&rp, rnd(50), rnd(30)); }
static void k_draw(void)
{
    static struct Image im[3]; static struct Border bo[3]; static struct IntuiText tx[3]; static WORD xy[3][10]; static char str[3][12]; int i, n = 1 + rnd(3), j, kind = rnd(5); WORD x = rnd(12) - 2, y = rnd(8); BOOL plain; before();
    for (i = 0; i < n; i++) {
        im[i].LeftEdge = rnd(20); im[i].TopEdge = 2 + rnd(10); im[i].Width = 1 + rnd(50); im[i].Height = 1 + rnd(15); im[i].Depth = rnd(5); im[i].ImageData = chip + rnd(200); im[i].PlanePick = rnd(3) ? rnd(16) : rnd(256); im[i].PlaneOnOff = rnd(256); im[i].NextImage = i < n - 1 ? &im[i + 1] : 0;
        bo[i].LeftEdge = 4 + rnd(10); bo[i].TopEdge = rnd(10); bo[i].FrontPen = rnd(16); bo[i].BackPen = rnd(16); bo[i].DrawMode = rnd(4); bo[i].Count = rnd(6); bo[i].XY = xy[i]; for (j = 0; j < 10; j++) xy[i][j] = rnd(j & 1 ? 20 : 60); bo[i].NextBorder = i < n - 1 ? &bo[i + 1] : 0;
        tx[i].LeftEdge = 4 + rnd(10); tx[i].TopEdge = rnd(12); tx[i].FrontPen = rnd(16); tx[i].BackPen = rnd(16); tx[i].DrawMode = rnd(8); tx[i].ITextFont = rnd(3) ? &fonts[rnd(4)] : 0; tx[i].IText = (STRPTR)str[i]; j = rnd(6); str[i][j] = 0; while (j--) str[i][j] = 33 + rnd(90); tx[i].NextText = i < n - 1 ? &tx[i + 1] : 0;
    }
    if (kind == 0) DrawImage(&rp, im, x, y); else if (kind == 1) DrawImageState(&rp, im, x, y, rnd(9), &di); else if (kind == 2) DrawBorder(&rp, bo, x, y); else if (kind == 3) { PrintIText(&rp, tx, x, y); note("len %ld", IntuiTextLength(tx)); } else { EraseImage(&rp, im, x, y); for (i = 0; i < 6; i++) note("%d", PointInImage((ULONG)rnd(60) << 16 | rnd(24), im)); note("%d", PointInImage(0, 0)); }
    for (i = 0; i < n; i++) if (kind == 2) note("<%d,%d m%d c%d>", bo[i].LeftEdge, bo[i].TopEdge, bo[i].DrawMode, bo[i].Count); else if (kind == 3) note("<%d,%d f%d b%d m%d font %d st %d '%s'>", tx[i].LeftEdge, tx[i].TopEdge, tx[i].FrontPen, tx[i].BackPen, tx[i].DrawMode, tx[i].ITextFont ? tx[i].ITextFont->ta_YSize : 0, tx[i].ITextFont ? tx[i].ITextFont->ta_Style : 0, str[i]); note("draw %d n %d x %d y %d mode %d count %d font %d style %d pick %x on %x %d,%d %dx%d d%d ", kind, n, x, y, kind == 2 ? bo[0].DrawMode : tx[0].DrawMode, bo[0].Count, tx[0].ITextFont ? tx[0].ITextFont->ta_YSize : 0, tx[0].ITextFont ? tx[0].ITextFont->ta_Style : 0, im[0].PlanePick, im[0].PlaneOnOff, im[0].LeftEdge, im[0].TopEdge, im[0].Width, im[0].Height, im[0].Depth); state();
}
static struct TagItem *tags(int kind)
{
    static struct TagItem t[16]; int n = 0, i; 
#define T(a, b) (t[n].ti_Tag = (a), t[n++].ti_Data = (b))
    T(IA_Width, 14 + rnd(36)); T(IA_Height, 8 + rnd(16));       /* smaller frames: 3.1 draws lines all over the picture, ours do not */
    if (rnd(2)) T(IA_Left, rnd(9)); if (rnd(2)) T(IA_Top, rnd(6)); if (rnd(2)) T(IA_FGPen, rnd(16)); if (rnd(2)) T(IA_BGPen, rnd(16));
    if (kind == 0) T(IA_Data, (ULONG)(chip + rnd(100))); if (kind == 1) { if (rnd(3)) T(IA_FrameType, rnd(4)); if (rnd(2)) T(IA_Recessed, rnd(3)); if (rnd(3) == 0) T(IA_EdgesOnly, rnd(3)); } if (kind == 2) { if (rnd(2)) { T(IA_APattern, (ULONG)tagpat); T(IA_APatSize, rnd(4)); } if (rnd(2)) T(IA_Mode, rnd(8)); }
    if (!rnd(4)) T(0x80012345, 7); t[n].ti_Tag = 0; return t;
}
static void k_object(void)
{
    static const char *cl[] = { "imageclass", "frameiclass", "fillrectclass", "itexticlass" }; static struct IntuiText tx; int k = rnd(4), i, n; struct Image *im; ULONG v, m[6]; before(); tx.LeftEdge = rnd(5); tx.TopEdge = rnd(5); tx.FrontPen = 3; tx.BackPen = 4; tx.DrawMode = rnd(4); tx.ITextFont = rnd(2) ? &fonts[rnd(4)] : 0; tx.IText = (STRPTR)"Text"; tx.NextText = 0;
    im = NewObjectA(0, (STRPTR)cl[k], tags(k)); if (!im) { note("no object\n"); return; } if (k == 3) note("s%ld ", SET(im, IA_Data, (ULONG)&tx));
    for (n = 0; n < 4; n++) {
        if (!rnd(3)) note("set %ld ", SetAttrsA(im, tags(k))); for (i = 1; i < 0x24; i++) { v = 77; note("%ld", GetAttr(IA_Dummy + i, im, &v)); note(":%lx ", v); } note("%d %d %d %d %x %x\n", im->LeftEdge, im->TopEdge, im->Width, im->Height, im->PlanePick, im->PlaneOnOff);
        i = rnd(6); m[1] = (ULONG)&rp; m[2] = rnd(16) << 16 | rnd(8); m[3] = rnd(9); note("state %ld ", m[3]); m[4] = rnd(2) ? (ULONG)&di : 0; m[5] = (14 + rnd(30)) << 16 | (8 + rnd(20)); note("%s op %d ", cl[k], i);
        if (i == 0) DrawImageState(&rp, im, rnd(10), rnd(8), m[3], (APTR)m[4]); else if (i == 1) DrawImage(&rp, im, rnd(10), rnd(8)); else if (i == 2) EraseImage(&rp, im, rnd(10), rnd(8)); else if (i == 3) { struct RastPort s = rp; m[1] = (ULONG)&s; m[0] = IM_DRAWFRAME; domethod(OCLASS(im), im, m); }
        else if (i == 4) { m[0] = IM_ERASEFRAME; m[3] = m[5]; note("%ld", domethod(OCLASS(im), im, m)); m[0] = IM_HITFRAME; m[1] = rnd(50) << 16 | rnd(30); m[2] = m[5]; note(" %ld %d", domethod(OCLASS(im), im, m), PointInImage(m[1], im)); }
        else { struct IBox a, b; a.Left = rnd(40) - 20; a.Top = rnd(40) - 20; a.Width = rnd(50); a.Height = rnd(50); b.Left = b.Top = 5; b.Width = rnd(60); b.Height = rnd(60); m[0] = IM_FRAMEBOX; m[1] = (ULONG)&a; m[2] = (ULONG)&b; m[3] = m[4]; m[4] = rnd(2); note("%ld %ld:", domethod(OCLASS(im), im, m), m[4]); note(" %d %d %d %d  %d %d %d %d", a.Left, a.Top, a.Width, a.Height, b.Left, b.Top, b.Width, b.Height); }
        state();
    }
    DisposeObject(im);
}
/* system images: attributes, sizes, the edges and that nothing outside is touched; the symbols are our own. Not the edges of the round button in other sizes and of the menu's two signs */
static void k_sys(void)
{
    static UWORD p2[14], mono[] = { 0, 1, 1, 1, 1, 1, 0, 0, 1, 0, 1, 1, ~0 }; struct DrawInfo d = di; struct TextFont f = *di.dri_Font; ULONG t[16], v; int k = 0, i, j, n, which = rnd(20), x, y, sized = 0; struct Image *im; before(); for (i = 0; i < 12; i++) p2[i] = rnd(8); p2[12] = ~0; if (rnd(2)) d.dri_Pens = p2; d.dri_Depth = 1 + rnd(8); if (!rnd(3)) d.dri_Flags = 0; if (d.dri_Depth == 1) d.dri_Pens = mono; f.tf_XSize = 4 + rnd(16); f.tf_YSize = 6 + rnd(24); f.tf_Baseline = f.tf_YSize * 3 / 4; if (rnd(2)) d.dri_Font = &f;
    t[k++] = SYSIA_Which; t[k++] = which; t[k++] = SYSIA_DrawInfo; t[k++] = (ULONG)&d; if (rnd(3)) { t[k++] = SYSIA_Size; t[k++] = rnd(3); } if (!rnd(3)) { t[k++] = IA_Width; t[k++] = 12 + rnd(50); sized = 1; } if (!rnd(2)) { t[k++] = IA_Height; t[k++] = 8 + rnd(24); sized = 1; } if (!rnd(3)) { t[k++] = SYSIA_ReferenceFont; t[k++] = (ULONG)&f; } t[k] = 0;
    note("which %d", which); for (i = 2; i < k; i += 2) if (t[i] != SYSIA_DrawInfo) note(" %lx=%ld", t[i] & 0xff, t[i] == SYSIA_ReferenceFont ? f.tf_YSize : t[i + 1]); im = NewObjectA(0, (STRPTR)"sysiclass", (APTR)t); if (!im) { note(" none\n"); return; }
    for (n = 0; n < 3; n++) {
        for (i = 1; i < 0x24; i++) { if (i == (IA_Data & 0xff)) continue; v = 77; note(" %ld", GetAttr(IA_Dummy + i, im, &v)); note(":%lx", v); } note(" is %d,%d %dx%d pick %x %x\n", im->LeftEdge, im->TopEdge, im->Width, im->Height, im->PlanePick, im->PlaneOnOff);
        fresh(); i = rnd(9); note("state %d ", i); j = im->LeftEdge + 2; DrawImageState(&rp, im, 2, 1, i, &d);
        if (pics) { printf("%s which %d state %d pens", side ? "ours" : "3.1", which, i); for (y = 0; y < 12; y++) printf(" %d", d.dri_Pens[y]); printf(" depth %d flags %ld", d.dri_Depth, d.dri_Flags); look("", im->Width + 5, im->Height + 4); }
        for (y = 0; y < H; y++) for (x = 0; x < W; x++) { BOOL out = x < j || x >= j + im->Width || y < im->TopEdge + 1 || y > im->TopEdge + im->Height, edge = !out && (x == j || x == j + im->Width - 1 || y == im->TopEdge + 1 || y == im->TopEdge + im->Height); v = ReadPixel(&rp, x, y); if (out && v != 8) note("outside %d,%d ", x, y); if (edge && (which < 15 || which == 15 && !sized)) note("%lx", v); }
        note(" %d %d %d\n", rp.FgPen, rp.DrawMode, rp.Mask); if (rnd(2)) note("set %ld", SET(im, IA_Left, i = rnd(3), IA_Top, j = rnd(3)));
    }
    DisposeObject(im);
}
static void k_ic(void)
{
    static struct TagItem maps[3][5]; APTR o[8]; int n = 2 + rnd(6), i, j, kind[8]; BOOL in[8]; int tg[8], mp[8]; Class *a = MakeClass((STRPTR)"spy", (STRPTR)"modelclass", 0, 6, 0); if (!a) { note("no class\n"); return; } a->cl_Dispatcher.h_Entry = (APTR)spy;
    for (i = 0; i < 3; i++) { for (j = 0; j < 4; j++) { maps[i][j].ti_Tag = 0x80000000 + rnd(6); maps[i][j].ti_Data = rnd(5) ? 0x80000000 + rnd(6) : 0; } maps[i][rnd(5)].ti_Tag = 0; }
    for (i = 0; i < n; i++) { ULONG t[8]; j = 0; in[i] = 0; kind[i] = rnd(3); if (i && rnd(4)) { t[j++] = ICA_TARGET; t[j++] = (ULONG)o[tg[i] = rnd(i)]; } else tg[i] = -1; mp[i] = -1; if (rnd(2)) { t[j++] = ICA_MAP; t[j++] = (ULONG)maps[mp[i] = rnd(3)]; } t[j] = 0; { int w = ln; o[i] = kind[i] == 0 ? NewObjectA(0, (STRPTR)"icclass", (APTR)t) : kind[i] == 1 ? NewObjectA(0, (STRPTR)"modelclass", (APTR)t) : NewObjectA(a, 0, (APTR)t); ln = w; } }     /* (addresses differ: not in the log) */
    for (i = 1; i < n; i++) if (kind[i] && !rnd(2)) { j = rnd(i); if (!in[j]) { ULONG r = meth(o[i], OM_ADDMEMBER, (ULONG)o[j], 0, 0, 0, 0, 0); note("add %d to %d %ld\n", j, i, r); in[j] = 1; } }
    if (rnd(2)) { int w = ln; j = rnd(n); SET(o[j], ICA_TARGET, (ULONG)o[tg[j] = rnd(n)]); ln = w; } for (i = 0; i < n; i++) note("%d: kind %d to %d map %d\n", i, kind[i], tg[i], mp[i]);             /* may be a circle */
    for (i = 0; i < 5; i++) { ULONG t[9]; for (j = 0; j < 8; j += 2) { t[j] = 0x80000000 + rnd(6); t[j + 1] = rnd(100); } t[8] = 0; j = rnd(n); note("to %d kind %d: ", j, kind[j]); { int w = rnd(8); note("what %d ", w); switch (w) { case 0: note("%ld", meth(o[j], ICM_SETLOOP, 0, 0, 0, 0, 0, 0)); break; case 1: note("%ld", meth(o[j], ICM_CHECKLOOP, 0, 0, 0, 0, 0, 0)); break; case 2: note("%ld", SetAttrsA(o[j], (APTR)t)); break; case 3: note("%ld", meth(o[j], OM_NOTIFY, (ULONG)t, 0, rnd(2), 0, 0, 0)); break; default: note("%ld", meth(o[j], OM_UPDATE, (ULONG)t, 0, rnd(2), 0, 0, 0)); } } note(" tags"); for (j = 0; j < 8; j++) note(" %lx", t[j]); note("\n"); }
    for (i = 0; i < n; i++) if (!in[i]) DisposeObject(o[i]); note("free %d", FreeClass(a)); note("\n");
}
static void k_misc(void)
{
    ULONG s = rnd(2) ? rnd(4) : 0xfffffffe + rnd(4), u = rnd(1000000 / 16) * 16, s2 = s + rnd(4) - 1, u2 = rnd(2) ? rnd(1000000 / 16) * 16 : (u + 20000 + rnd(3) - 1) % 1000000; note("dbl %lu.%lu %lu.%lu", s, u, s2, u2); note(" %d\n", DoubleClick(s, u, s2, u2)); 
    { ULONG a = 0, b = 0; CurrentTime(&a, &b); note("time %d\n", a == rom->Seconds || a + 1 == rom->Seconds || a == IntuitionBase->Seconds); }
    { struct Remember *r = 0; int i, n = rnd(5); ULONG mem = AvailMem(0), size[5]; for (i = 0; i < n; i++) { size[i] = rnd(9) ? rnd(3000) + 1 : 0x7ffffff0; note("%d", AllocRemember(&r, size[i], rnd(2) ? MEMF_CLEAR : MEMF_CHIP) != 0); } { struct Remember *q; for (q = r; q; q = q->NextRemember) note(" %ld", q->RememberSize); } FreeRemember(&r, TRUE); note(" left %ld %d\n", mem - AvailMem(0), r != 0); }
    { static const char *ids[] = { "rootclass", "imageclass", "ImageClass", "frameiclass", "none", "x.a", "x.b", "" }; Class *a[6]; int i, j; APTR ob[6]; for (i = 0; i < 6; i++) { a[i] = MakeClass(rnd(4) ? (STRPTR)ids[rnd(8)] : 0, (STRPTR)ids[rnd(8)], i && rnd(2) ? a[rnd(i)] : 0, rnd(20), rnd(9)); ob[i] = 0; if (a[i]) { a[i]->cl_Dispatcher.h_Entry = (APTR)spy; note(" %d,%d", a[i]->cl_InstOffset, a[i]->cl_InstSize); if (rnd(2) && a[i]->cl_ID) AddClass(a[i]); if (rnd(2)) { ob[i] = NewObjectA(a[i], 0, 0); note("o%d", ob[i] != 0); } } else note(" -"); }
      for (j = 0; j < 40; j++) { i = rnd(6); if (!a[i]) continue; if (rnd(2) && ob[i]) { DisposeObject(ob[i]); ob[i] = 0; } else { int f; if (rnd(3) == 0) RemoveClass(a[i]); f = FreeClass(a[i]); note(" f%d:%d", i, f); if (f) a[i] = 0; } } for (i = 0; i < 6; i++) if (ob[i]) DisposeObject(ob[i]); for (j = 0; j < 6; j++) for (i = 5; i >= 0; i--) if (a[i] && FreeClass(a[i])) a[i] = 0; note("\n"); }
}
static void compare(void)
{
    int i, x, y; for (i = 0; i < nshot && i < 30; i++) if (memcmp(shot[0][i], shot[1][i], W * H)) { printf("picture %d: before / 3.1 / ours\n", i); for (y = 0; y < H; y++) { if (!memcmp(shot[0][i] + y * W, shot[1][i] + y * W, W)) continue; printf("%2d ", y); for (x = 0; x < W; x++) putchar("0123456789abcdef"[shot[0][i][y * W + x]]); printf("\n   "); for (x = 0; x < W; x++) putchar(shot[0][i][y * W + x] == shot[1][i][y * W + x] ? '.' : "0123456789abcdef"[shot[1][i][y * W + x]]); putchar('\n'); } return; }
}
static void random1(int from, int to, const char *kind)
{
    static const struct { const char *n; void (*f)(void); } k[] = { { "draw", k_draw }, { "object", k_object }, { "ic", k_ic }, { "misc", k_misc }, { "sys", k_sys } }; int i, j, n = 0, bad = 0; ULONG mem;
    for (i = from; i < to; i++) for (j = 0; j < 5; j++) {
        if (*kind && strcmp(kind, k[j].n)) continue; for (side = 0; side < 2; side++) { IntuitionBase = side ? ours : rom; seed = i * 77 + j; rnd(9); ln = nshot = 0; lg[side][0] = 0; if (i == from + 5) mem = AvailMem(0); k[j].f(); if (i == from + 5 && mem != AvailMem(0)) printf("%s %d side %d: %ld bytes left\n", k[j].n, i, side, mem - AvailMem(0)); }
        IntuitionBase = rom; n++; if (strcmp(lg[0], lg[1])) { char *p = lg[0], *q = lg[1], *a = p, *b = q; if (bad++ < 6) { while (*p == *q) { if (*p == '\n') a = p + 1, b = q + 1; p++; q++; } printf("%s %d differs\n 3.1:  %.*s\n ours: %.*s\n", k[j].n, i, (int)strcspn(a, "\n") > 600 ? 600 : (int)strcspn(a, "\n"), a, (int)strcspn(b, "\n") > 600 ? 600 : (int)strcspn(b, "\n"), b); if (pics) { printf("%s", lg[0]); compare(); } } }
    }
    printf("%d compared, %d differ\n", n, bad);
}
static ULONG ticks(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }
static void speed(void)
{
    static struct Image im = { 2, 2, 24, 12, 4, 0, 15, 0, 0 }, one = { 2, 2, 16, 10, 1, 0, 1, 0, 0 }; static WORD xy[] = { 0, 10, 0, 0, 60, 0, 60, 10, 0, 10 }; static struct Border bo = { 1, 1, 1, 0, JAM1, 5, xy, 0 }; static struct IntuiText tx = { 1, 0, JAM2, 2, 2, 0, (STRPTR)"Button", 0 }, tf; static const char *n[] = { "DrawImage 24x12, 4 planes", "DrawImage 16x10, 1 plane", "DrawBorder, a box", "PrintIText, 6 letters", "PrintIText, with font", "IntuiTextLength", "frame drawn, 60x14", "frame made and gone", "GetAttr", "SetAttrs, 2 tags", "model, 2 members", "AllocRemember, freed", "depth gadget drawn", "check mark box drawn", "close gadget made and gone" };
    int i, s; ULONG k, t, e; im.ImageData = one.ImageData = chip; tf = tx; tf.ITextFont = &fonts[0]; fresh();
    for (i = 0; i < 15; i++) {
        printf("%-28s", n[i]);
        for (s = 0; s < 2; s++) {
            APTR f, m, a, b, g, h; struct TagItem tl[3]; ULONG v; struct Remember *r = 0; IntuitionBase = s ? ours : rom; f = NEW("frameiclass", IA_Width, 60, IA_Height, 14); g = NEW("sysiclass", SYSIA_Which, DEPTHIMAGE, SYSIA_DrawInfo, (ULONG)&di); h = NEW("sysiclass", SYSIA_Which, CHECKIMAGE, SYSIA_DrawInfo, (ULONG)&di); m = NEW("modelclass", TAG_IGNORE, 0); a = NEW("icclass", ICA_TARGET, (ULONG)f); b = NEW("icclass", ICA_TARGET, (ULONG)f); meth(m, OM_ADDMEMBER, (ULONG)a, 0, 0, 0, 0, 0); meth(m, OM_ADDMEMBER, (ULONG)b, 0, 0, 0, 0, 0); tl[0].ti_Tag = IA_Left; tl[0].ti_Data = 1; tl[1].ti_Tag = IA_Top; tl[1].ti_Data = 1; tl[2].ti_Tag = 0;
            t = ticks(); while ((e = ticks()) == t); t = e; k = 0;
            do { int q; for (q = 0; q < 20; q++) switch (i) { case 0: DrawImage(&rp, &im, 1, 1); break; case 1: DrawImage(&rp, &one, 1, 1); break; case 2: DrawBorder(&rp, &bo, 1, 1); break; case 3: PrintIText(&rp, &tx, 1, 1); break; case 4: PrintIText(&rp, &tf, 1, 1); break; case 5: IntuiTextLength(&tx); break; case 6: DrawImageState(&rp, f, 1, 1, 0, &di); break; case 7: DisposeObject(NewObjectA(0, (STRPTR)"frameiclass", tl)); break; case 8: GetAttr(IA_Width, f, &v); break; case 9: SetAttrsA(f, tl); break; case 10: meth(m, OM_UPDATE, (ULONG)tl, 0, 0, 0, 0, 0); break; case 11: AllocRemember(&r, 100, 0); FreeRemember(&r, TRUE); break; case 12: DrawImageState(&rp, g, 1, 1, 0, &di); break; case 13: DrawImageState(&rp, h, 1, 1, 1, &di); break; case 14: DisposeObject(NEW("sysiclass", SYSIA_Which, CLOSEIMAGE, SYSIA_DrawInfo, (ULONG)&di)); } k += 20; } while ((e = ticks()) - t < 40);
            printf(" %s %6lu.%lu", s ? "ours" : "3.1", (e - t) * 20000 / k, (e - t) * 200000 / k % 10); DisposeObject(m); DisposeObject(f); DisposeObject(g); DisposeObject(h); IntuitionBase = rom;
        }
        printf("\n");
    }
}
int main(int c, char **v)
{
    int i; IntuitionBase = (APTR)OpenLibrary((STRPTR)"intuition.library", 39); GfxBase = (APTR)OpenLibrary((STRPTR)"graphics.library", 39); UtilityBase = OpenLibrary((STRPTR)"utility.library", 39);
    InitBitMap(&bm, 4, W, H); for (i = 0; i < 4; i++) bm.Planes[i] = AllocMem(W / 8 * H, MEMF_CHIP | MEMF_CLEAR); di.dri_Version = 2; di.dri_NumPens = 12; di.dri_Pens = pens; di.dri_Font = GfxBase->DefaultFont; di.dri_Depth = 4; di.dri_Resolution.X = 22; di.dri_Resolution.Y = 22; di.dri_Flags = DRIF_NEWLOOK;
    if (c < 2) return 20; setup(); chip = AllocMem(4000, MEMF_CHIP); for (i = 0; i < 2000; i++) chip[i] = rnd(65536); if (!strcmp(v[1], "ours")) IntuitionBase = ours; if (!strcmp(v[1], "speed")) speed(); else if (!strcmp(v[1], "rnd")) random1(atoi(v[2]), atoi(v[3]), (pics = c > 5, c > 4 ? v[4] : "")); else { if (c == 2) show(""); for (i = 2; i < c; i++) show(v[i]); }
    for (i = 0; i < 4; i++) FreeMem(bm.Planes[i], W / 8 * H); FreeMem(chip, 4000); printf("ended\n"); return 0;
}
