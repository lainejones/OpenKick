/* SPDX-License-Identifier: MPL-2.0 */
/* clickspy X Y [X2 Y2]: clicks there (+X: twice) on the front screen and lists the calls of graphics.library that follow, from all tasks but input.device and this one: when, how long, with what. For two ROMs on the same
 * machine. X = -1: only the screen, its windows and its first and last pens; -2: the active window gets a good size too */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <graphics/gfxbase.h>
#include <graphics/rastport.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/timer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct IntuitionBase *IntuitionBase; struct GfxBase *GfxBase; struct Device *TimerBase;
static struct IOStdReq *in; static struct Task *me;
#define FUNCS X(BltBitMap, 0x1e) X(BltTemplate, 0x24) X(ClearEOL, 0x2a) X(Text, 0x3c) X(SetFont, 0x42) X(SetRast, 0xea) X(Move, 0xf0) X(Draw, 0xf6) X(AreaEnd, 0x108) X(BltClear, 0x12c) X(RectFill, 0x132) X(BltPattern, 0x138) \
    X(ReadPixel, 0x13e) X(WritePixel, 0x144) X(Flood, 0x14a) X(PolyDraw, 0x150) X(SetAPen, 0x156) X(SetBPen, 0x15c) X(SetDrMd, 0x162) X(ScrollRaster, 0x18c) X(ClipBlit, 0x228) X(BltBitMapRastPort, 0x25e) X(BltMaskBitMapRastPort, 0x27c) \
    X(EraseRect, 0x32a) X(LoadRGB32, 0x372) X(SetRGB32, 0x354) X(SetRGB4, 0x120) X(ObtainPen, 0x3ba) X(ReleasePen, 0x3b4) X(ObtainBestPenA, 0x348) X(AllocBitMap, 0x396) X(FreeBitMap, 0x39c) X(BitMapScale, 0x2a6) X(WriteChunkyPixels, 0x420) X(WritePixelLine8, 0x306) X(WritePixelArray8, 0x312)
static const struct { const char *name; UWORD off; } f[] = {
#define X(n, o) { #n, o },
    FUNCS
#undef X
};
#define N (sizeof(f) / sizeof(*f))
#define MAX 600
struct rec { LONG n; ULONG r[15], t0, t1; char who[20]; UBYTE a, b, mode, mask; };
static struct rec *recs; struct rec junk; static volatile LONG count; static volatile BOOL on; static UWORD code[N][6]; static ULONG hz;
APTR k_old[N];
static ULONG now(void) { struct EClockVal v; hz = ReadEClock(&v); return v.ev_lo; }
static BOOL rp(int o) { return o == 0x3c || o == 0xf6 || o == 0x132 || o == 0x138 || o == 0x24 || o == 0x14a || o == 0x144; }
struct rec *before(LONG n, ULONG *r)
{
    struct rec *l; struct Task *t = SysBase->ThisTask; if (!on || t == me || count >= MAX || !strcmp(t->tc_Node.ln_Name, "input.device")) return &junk; Forbid(); l = recs + count++; Permit(); l->n = n; CopyMem(r, l->r, 60); strncpy(l->who, t->tc_Node.ln_Name, 19);
    if (rp(f[n].off)) { struct RastPort *p = (struct RastPort *)(f[n].off == 0x24 ? r[9] : r[9]); l->a = p->FgPen; l->b = p->BgPen; l->mode = p->DrawMode; l->mask = p->Mask; } l->t1 = 0; l->t0 = now(); return l;
}
void after(struct rec *l) { if (l != &junk) l->t1 = now(); }
extern void stub(void);
/* on the stack: number, caller. The record's address and a way back go below the caller */
__asm("	.even\n_stub: subq.l #8,sp\n movem.l d0-d7/a0-a6,-(sp)\n move.l sp,-(sp)\n move.l 72(sp),-(sp)\n jsr _before\n addq.l #8,sp\n move.l 68(sp),d1\n move.l d0,68(sp)\n move.l #_back,64(sp)\n lsl.l #2,d1\n lea _k_old,a0\n move.l 0(a0,d1.l),60(sp)\n movem.l (sp)+,d0-d7/a0-a6\n rts\n"
      "_back: movem.l d0-d1/a0-a1,-(sp)\n move.l 16(sp),-(sp)\n jsr _after\n addq.l #4,sp\n movem.l (sp)+,d0-d1/a0-a1\n addq.l #4,sp\n rts\n");
static void hook(BOOL go)
{
    int i; for (i = 0; i < (int)N; i++) { code[i][0] = 0x4879; *(ULONG *)&code[i][1] = i; code[i][3] = 0x4ef9; *(APTR *)&code[i][4] = stub; } CacheClearU();
    Forbid(); for (i = 0; i < (int)N; i++) if (go) { k_old[i] = SetFunction((struct Library *)GfxBase, -(LONG)f[i].off, (APTR)code[i]); } else SetFunction((struct Library *)GfxBase, -(LONG)f[i].off, k_old[i]); Permit(); if (!go) Delay(25);
}
static void ev(UBYTE cl, UWORD c, UWORD q, WORD x, WORD y)
{
    static struct InputEvent e; memset(&e, 0, sizeof(e)); e.ie_Class = cl; e.ie_Code = c; e.ie_Qualifier = q; e.ie_X = x; e.ie_Y = y; in->io_Command = IND_WRITEEVENT; in->io_Data = &e; in->io_Length = sizeof(e); in->io_Flags = 0; DoIO((struct IORequest *)in);
}
static void dump(ULONG t)
{
    LONG i, k; ULONG sum = 0; on = FALSE; Delay(10); for (i = 0; i < count; i++) { struct rec *l = recs + i; ULONG us = (l->t1 - l->t0) * 1000 / (hz / 1000); static const UBYTE quiet[] = { 0xf0 / 2, 0x156 / 2, 0x15c / 2, 0x162 / 2, 0x42 / 2 }; BOOL q = FALSE;
        for (k = 0; k < 5; k++) if (f[l->n].off / 2 == quiet[k]) q = TRUE; sum += us; if (q && us < 1000) continue;
        printf("%7ld %6ld us %-10.10s %-18s", (LONG)((l->t0 - t) * 1000 / (hz / 1000)), us, l->who, f[l->n].name); for (k = 0; k < 7; k++) printf(" %d", (WORD)l->r[k]); if (rp(f[l->n].off)) printf(" | pens %d %d mode %d mask %x", l->a, l->b, l->mode, l->mask); if (f[l->n].off == 0x3c) printf(" '%.*s'", (int)(l->r[0] & 31), (char *)l->r[8]); printf("\n"); }
    printf("%ld calls, %ld us\n\n", count, sum); fflush(stdout);
}
int main(int c, char **v)
{
    struct MsgPort *p = CreateMsgPort(); static struct timerequest tr; int i; struct Screen *s; struct Window *w; ULONG t, rgb[3]; IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); me = FindTask(0);
    if (OpenDevice("timer.device", UNIT_ECLOCK, (struct IORequest *)&tr, 0)) return 20; TimerBase = tr.tr_node.io_Device; in = (struct IOStdReq *)CreateIORequest(p, sizeof(*in)); if (OpenDevice("input.device", 0, (struct IORequest *)in, 0) || !(recs = AllocVec(sizeof(*recs) * MAX, MEMF_CLEAR | MEMF_PUBLIC))) return 20;
    s = IntuitionBase->FirstScreen; printf("exec %d.%d, screen %d x %d, depth %ld, mode %lx, bitmap flags %lx\n", SysBase->LibNode.lib_Version, SysBase->LibNode.lib_Revision, s->Width, s->Height, GetBitMapAttr(s->RastPort.BitMap, BMA_DEPTH), GetVPModeID(&s->ViewPort), GetBitMapAttr(s->RastPort.BitMap, BMA_FLAGS));
    for (w = s->FirstWindow; w; w = w->NextWindow) printf("window %d,%d %d x %d '%s'\n", w->LeftEdge, w->TopEdge, w->Width, w->Height, w->Title ? (char *)w->Title : "");
    { int n = s->ViewPort.ColorMap->Count; printf("%d pens:", n); for (i = 0; i < n; i++) if (i < 8 || i >= n - 8) { GetRGB32(s->ViewPort.ColorMap, i, 1, rgb); printf(" %d=%02lx%02lx%02lx", i, rgb[0] >> 24, rgb[1] >> 24, rgb[2] >> 24); } printf("\n"); } if (c > 1 && atoi(v[1]) == -2 && (w = IntuitionBase->ActiveWindow)) ChangeWindowBox(w, 110, 50, 500, 300);
    if (c < 3 || atoi(v[1]) < 0) return 0;
    hook(TRUE); for (i = 1; i + 1 < c; i += 2) { ev(IECLASS_POINTERPOS, 0, 0, atoi(v[i]), atoi(v[i + 1])); Delay(10); count = 0; on = TRUE; t = now(); ev(IECLASS_RAWMOUSE, IECODE_LBUTTON, IEQUALIFIER_LEFTBUTTON, 0, 0); Delay(5); ev(IECLASS_RAWMOUSE, IECODE_LBUTTON | IECODE_UP_PREFIX, 0, 0, 0); if (v[i][0] == '+') { Delay(5); ev(IECLASS_RAWMOUSE, IECODE_LBUTTON, IEQUALIFIER_LEFTBUTTON, 0, 0); Delay(5); ev(IECLASS_RAWMOUSE, IECODE_LBUTTON | IECODE_UP_PREFIX, 0, 0, 0); } Delay(75); printf("click at %s,%s: pointer at %d,%d, active '%s'\n", v[i], v[i + 1], s->MouseX, s->MouseY, IntuitionBase->ActiveWindow && IntuitionBase->ActiveWindow->Title ? (char *)IntuitionBase->ActiveWindow->Title : "-"); dump(t); } hook(FALSE); return 0;
}
