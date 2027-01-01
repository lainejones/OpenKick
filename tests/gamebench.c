/* SPDX-License-Identifier: MPL-2.0 */
/* gamebench: started by a boot block, without DOS, as a game is, so it runs on 1.3 too: how often things can be done in a second, and how much of the processor the system leaves. Tells through the serial port's register. tests/gamebench.py */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/io.h>
#include <graphics/gfxbase.h>
#include <graphics/gels.h>
#include <graphics/view.h>
#include <graphics/rastport.h>
#include <graphics/sprite.h>
#include <graphics/text.h>
#include <hardware/custom.h>
#include <hardware/blit.h>
#include <hardware/intbits.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#define custom (*(volatile struct Custom *)0xdff000)
#define W 320
#define H 200
struct ExecBase *SysBase; struct GfxBase *GfxBase;
static struct View view; static struct ViewPort vp; static struct RasInfo ri; static struct BitMap bm; static struct RastPort rp; static UWORD *chip; static volatile ULONG frames; static UWORD cols[32]; static LONG n;
static void out(const char *s) { for (; *s; s++) { while (!(custom.serdatr & 0x2000)) ; custom.serdat = 0x100 | (UBYTE)*s; } }
static void num(ULONG v) { char b[12]; int i = 11; b[i] = 0; do { ULONG q = 0, r = 0; int k; for (k = 31; k >= 0; k--) { r = r << 1 | (v >> k & 1); if (r >= 10) { r -= 10; q |= 1UL << k; } } b[--i] = '0' + r; v = q; } while (v); out(b + i); }
extern void vbs(void); __asm(".text\n .even\n_vbs: addq.l #1,(a1)\n moveq #0,d0\n rts\n");
static void wait(ULONG f) { ULONG a = frames; while (frames - a < f) ; }
static void mask(void) { BltMaskBitMapRastPort(&bm, 0, 0, &rp, 33 + (n & 63), 40, 32, 32, 0xe0, (PLANEPTR)chip); }
static void copy(void) { BltBitMap(&bm, 0, 0, &bm, 100 + (n & 15), 60, 32, 32, 0xc0, 0xff, NULL); }
static void copybig(void) { BltBitMap(&bm, 0, 0, &bm, 5, 100, 300, 90, 0xc0, 0xff, NULL); }
static void copyrp(void) { BltBitMapRastPort(&bm, 0, 0, &rp, 100 + (n & 15), 60, 32, 32, 0xc0); }
static void clip(void) { ClipBlit(&rp, 0, 0, &rp, 100 + (n & 15), 60, 32, 32, 0xc0); }
static void fill(void) { SetAPen(&rp, n & 7); RectFill(&rp, 10 + (n & 15), 10, 40, 40); }
static void clear(void) { BltClear((APTR)chip, 1000, 0); }
static void rast(void) { SetRast(&rp, n & 7); }
static void scroll(void) { ScrollRaster(&rp, 0, 1, 10, 10, 200, 100); }
static void text(void) { Move(&rp, 8, 20); Text(&rp, "SCORE 001200", 12); }
static void line(void) { Move(&rp, 20 + (n & 31), 20); Draw(&rp, 90 + (n & 15), 70); }
static void own(void) { OwnBlitter(); WaitBlit(); DisownBlitter(); }
static void rgb(void) { LoadRGB4(&vp, cols, 8); }
static void setrgb(void) { SetRGB4(&vp, n & 7, n & 15, 3, 4); }
static void vport(void) { ri.RxOffset = n & 15; ScrollVPort(&vp); ri.RxOffset = 0; }
static void make(void) { MakeVPort(&view, &vp); MrgCop(&view); LoadView(&view); }
static void beam(void) { VBeamPos(); }
static void semi(void) { Forbid(); Permit(); Disable(); Enable(); }
static void mem(void) { APTR p = AllocMem(100, MEMF_ANY); if (p) FreeMem(p, 100); }
/* the blitter by hand: how fast is the bus with the system's display and interrupts on */
static void raw(void) { WaitBlit(); custom.bltcon0 = 0x9f0; custom.bltcon1 = 0; custom.bltafwm = custom.bltalwm = 0xffff; custom.bltamod = custom.bltdmod = 0; custom.bltapt = chip; custom.bltdpt = (APTR)((UBYTE *)chip + 2000); custom.bltsize = 30 << 6 | 20; }
/* a bob of 32 x 32 in three planes, with a saved background */
static struct VSprite vh, vt, vs; static struct Bob bob; static struct GelsInfo gi;
static void bobs(void) { vs.X = 20 + (n & 63); vs.Y = 30 + (n & 31); SortGList(&rp); DrawGList(&rp, &vp); WaitBlit(); }
static struct { const char *name; void (*f)(void); } T[] = { { "masked blit 32x32", mask }, { "BltBitMap 32x32", copy }, { "BltBitMap 300x90", copybig }, { "BltBitMapRastPort 32", copyrp }, { "ClipBlit 32x32", clip }, { "RectFill", fill }, { "BltClear", clear }, { "SetRast", rast }, { "ScrollRaster", scroll }, { "Text 12", text }, { "Draw", line }, { "OwnBlitter WaitBlit", own }, { "LoadRGB4", rgb }, { "SetRGB4", setrgb }, { "ScrollVPort", vport }, { "MakeVPort MrgCop Load", make }, { "VBeamPos", beam }, { "Forbid Disable", semi }, { "AllocMem FreeMem", mem }, { "blitter by hand", raw }, { "a bob", bobs } };
static ULONG spin(ULONG f) { ULONG a = frames, c = 0; while (frames == a) ; a = frames; while (frames - a < f) c++; return c; }
void start(void)
{
    static struct Interrupt vi; int i, k; ULONG a;
    custom.serper = 30; SysBase = *(struct ExecBase **)4; GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 0);
    out("\nversion "); num(SysBase->LibNode.lib_Version); out(" code at "); num((ULONG)start); out(" chip "); num(AvailMem(MEMF_CHIP)); out(" other "); num(AvailMem(MEMF_FAST)); out("\n");
    chip = AllocMem(8000, MEMF_CHIP | MEMF_CLEAR); for (i = 0; i < 2000; i++) chip[i] = i * 0x1357; vi.is_Node.ln_Type = NT_INTERRUPT; vi.is_Data = (APTR)&frames; vi.is_Code = (APTR)vbs; AddIntServer(INTB_VERTB, &vi);
    out("DMACON "); num(custom.dmaconr); out(" INTENA "); num(custom.intenar); out("\n"); out("free, system's display: "); num(spin(50)); out("\n");
    InitView(&view); InitVPort(&vp); InitBitMap(&bm, 3, W + 32, H); for (i = 0; i < 3; i++) { bm.Planes[i] = AllocMem((W + 32) / 8 * H, MEMF_CHIP | MEMF_CLEAR); } for (i = 0; i < 32; i++) cols[i] = i * 0x123;
    InitRastPort(&rp); rp.BitMap = &bm; ri.BitMap = &bm; vp.RasInfo = &ri; vp.DWidth = W; vp.DHeight = H; vp.ColorMap = GetColorMap(32); view.ViewPort = &vp; MakeVPort(&view, &vp); MrgCop(&view); LoadView(&view); WaitTOF(); WaitTOF(); custom.dmacon = 0x8100;                                         /* 1.3 leaves the display off for a boot block */
    for (i = 0; i < 4000; i++) *((UBYTE *)bm.Planes[0] + i) = i * 7; out("free, own screen: "); num(spin(50)); out(" DMACON "); num(custom.dmaconr); out("\n");
    out("font "); num(rp.Font->tf_XSize); out(" x "); num(rp.Font->tf_YSize); out("\n"); rp.GelsInfo = &gi; gi.nextLine = AllocMem(64, MEMF_PUBLIC | MEMF_CLEAR); gi.lastColor = AllocMem(64, MEMF_PUBLIC | MEMF_CLEAR); gi.collHandler = AllocMem(64, MEMF_PUBLIC | MEMF_CLEAR); gi.sprRsrvd = -4; InitGels(&vh, &vt, &gi);
    vs.Flags = SAVEBACK | OVERLAY; vs.Height = 32; vs.Width = 2; vs.Depth = 3; vs.ImageData = (APTR)chip; vs.CollMask = AllocMem(128, MEMF_CHIP | MEMF_CLEAR); vs.BorderLine = AllocMem(4, MEMF_CHIP | MEMF_CLEAR); vs.PlanePick = 7; vs.VSBob = &bob; bob.BobVSprite = &vs; bob.SaveBuffer = AllocMem(6 * 32 * 3, MEMF_CHIP | MEMF_CLEAR); bob.ImageShadow = vs.CollMask; InitMasks(&vs); AddBob(&bob, &rp);
    for (k = 0; k < sizeof(T) / sizeof(*T); k++) { wait(1); a = frames; n = 0; while (frames - a < 25) { T[k].f(); n++; } WaitBlit(); out(T[k].name); out(": "); num(n); out("\n"); }
    out("WaitTOF and free: "); { ULONG c = 0; a = frames; while (frames - a < 50) { ULONG f; WaitTOF(); f = frames; while (frames == f) c++; } num(c); } out("\nend\n"); for (;;) WaitTOF();
}
