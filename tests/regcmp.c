/* SPDX-License-Identifier: MPL-2.0 */
/* regcmp: what a call leaves in d1, a0, a1 and the flags. Not documented, but there are programs that count on it: a1 kept by SetIntVector(), a branch right behind AllocMem().
 * One line a call; tests/regtest.py compares 3.1's with ours. "kept": as it went in; Z, N: right for d0 (as after TST.L) */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/interrupts.h>
#include <exec/execbase.h>
#include <exec/semaphores.h>
#include <exec/io.h>
#include <hardware/intbits.h>
#include <dos/dosextens.h>
#include <dos/datetime.h>
#include <dos/dostags.h>
#include <graphics/gfxbase.h>
#include <graphics/rastport.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <intuition/screens.h>
#include <utility/tagitem.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>
struct Regs { ULONG d[8], a[7]; } in, out; volatile UBYTE zf, nf; ULONG target, savesp;
extern void docall(void);
asm("_docall: movem.l d2-d7/a2-a6,-(sp)\n move.l sp,_savesp\n movem.l _in,d0-d7/a0-a6\n pea 1f\n move.l _target,-(sp)\n rts\n"
    "1: movem.l d0-d7/a0-a6,_out\n seq _zf\n smi _nf\n move.l _savesp,sp\n movem.l (sp)+,d2-d7/a2-a6\n rts\n");
static char keep[4096]; static int quiet, fill;
static const char *mark(ULONG i, ULONG o) { return o == i ? "kept" : o == out.d[0] ? "d0" : !o ? "0" : "other"; }
static ULONG call(APTR base, LONG off, const char *name, ULONG d0, ULONG d1, ULONG a0, ULONG a1)
{
    static const char *const no[2] = { "wrong", "right" }; int i; ULONG r;
    in.d[0] = d0; in.d[1] = d1; in.a[0] = a0; in.a[1] = a1; in.a[6] = (ULONG)base; target = (ULONG)base + off; docall(); r = out.d[0];
    fill += sprintf(keep + fill, "%-22s d0 %-4s Z %s N %s d1 %s a0 %s a1 %s", name, r ? "set" : "0", no[!r == !!zf], no[((LONG)r < 0) == !!nf], mark(d1, out.d[1]), mark(a0, out.a[0]), mark(a1, out.a[1]));
    for (i = 2; i < 8; i++) if (in.d[i] != out.d[i]) fill += sprintf(keep + fill, " D%d LOST", i);
    for (i = 2; i < 7; i++) if (in.a[i] != out.a[i]) fill += sprintf(keep + fill, " A%d LOST", i);
    keep[fill++] = 10; if (!quiet) { fwrite(keep, 1, fill, stdout); fflush(stdout); fill = 0; } return r;
}
#define M0 0x5A5A0010
#define M1 0x5A5A0021
#define MA 0x5A5A0032
#define MB 0x5A5A0042
#define X(n, o, a, b, c, d) call(SysBase, -(o), n, (ULONG)(a), (ULONG)(b), (ULONG)(c), (ULONG)(d))
#define D(n, o, a) call(DOSBase, -(o), n, M0, (ULONG)(a), MA, MB)
#define G(n, o, a, b, c, d) call(GfxBase, -(o), n, (ULONG)(a), (ULONG)(b), (ULONG)(c), (ULONG)(d))
#define I(n, o, a, b, c, d) call(IntuitionBase, -(o), n, (ULONG)(a), (ULONG)(b), (ULONG)(c), (ULONG)(d))
extern struct ExecBase *SysBase; extern struct DosLibrary *DOSBase; struct GfxBase *GfxBase; struct IntuitionBase *IntuitionBase;
static ULONG never(void) { return 0; }
extern void irq(void); asm("_irq: moveq #0,d0\n rts\n");
static void fexec(void)
{
    static struct Interrupt i; static struct List l; static struct Node n[4]; static struct SignalSemaphore s; static UBYTE b1[256], b2[256]; static struct MemList ml; struct MsgPort *p; struct IORequest *io; struct Message *m; ULONG r, k; APTR o; struct Library *u;
    static struct MemHeader mh; static ULONG pool[256];
    r = X("AllocMem", 198, 1000, 1, MA, MB); X("FreeMem", 210, 1000, M1, MA, r); r = X("AllocMem clear", 198, 1000, 0x10001, MA, MB); X("FreeMem", 210, 1000, M1, MA, r); X("AllocMem none", 198, 0x7000000, 0, MA, MB); X("AllocMem 0", 198, 0, 0, MA, MB); r = X("AllocMem reverse", 198, 64, 0x40002, MA, MB); X("FreeMem", 210, 64, M1, MA, r); X("FreeMem 0", 210, 0, M1, MA, 0);
    r = X("AllocVec", 684, 1000, 1, MA, MB); X("FreeVec", 690, M0, M1, MA, r); X("FreeVec 0", 690, M0, M1, MA, 0); X("AllocVec none", 684, 0x7000000, 0, MA, MB); X("AvailMem", 216, M0, 0, MA, MB); X("AvailMem largest", 216, M0, 0x20002, MA, MB); X("TypeOfMem", 534, M0, M1, MA, SysBase); X("TypeOfMem rom", 534, M0, M1, MA, 0xf80000);
    r = (ULONG)AllocMem(1024, MEMF_PUBLIC); FreeMem((APTR)r, 1024); r = X("AllocAbs", 204, 512, M1, MA, r); if (r) X("FreeMem", 210, 512, M1, MA, r);
    mh.mh_Attributes = 1; mh.mh_First = (struct MemChunk *)pool; mh.mh_First->mc_Next = NULL; mh.mh_First->mc_Bytes = 1024; mh.mh_Lower = pool; mh.mh_Upper = pool + 256; mh.mh_Free = 1024; r = X("Allocate", 186, 100, M1, &mh, MB); X("Deallocate", 192, 100, M1, &mh, r); X("Allocate none", 186, 5000, M1, &mh, MB);
    ml.ml_NumEntries = 1; ml.ml_ME[0].me_Un.meu_Reqs = 1; ml.ml_ME[0].me_Length = 100; r = X("AllocEntry", 222, M0, M1, &ml, MB); X("FreeEntry", 228, M0, M1, r, MB);
    l.lh_Head = (struct Node *)&l.lh_Tail; l.lh_Tail = NULL; l.lh_TailPred = (struct Node *)&l; for (k = 0; k < 4; k++) n[k].ln_Name = k & 1 ? "odd" : "even", n[k].ln_Pri = k;
    X("AddHead", 240, M0, M1, &l, &n[0]); X("AddTail", 246, M0, M1, &l, &n[1]); X("Insert", 234, M0, M1, &l, &n[2]); X("Enqueue", 270, M0, M1, &l, &n[3]); X("FindName", 276, M0, M1, &l, "odd"); X("FindName none", 276, M0, M1, &l, "none"); X("Remove", 252, M0, M1, MA, &n[2]); X("RemHead", 258, M0, M1, &l, MB); X("RemTail", 264, M0, M1, &l, MB); X("RemTail", 264, M0, M1, &l, MB); X("RemHead none", 258, M0, M1, &l, MB); X("RemTail none", 264, M0, M1, &l, MB);
    i.is_Node.ln_Type = NT_INTERRUPT; i.is_Node.ln_Name = "regcmp"; i.is_Code = irq; o = (APTR)X("SetIntVector", 162, INTB_RBF, M1, MA, &i); X("SetIntVector back", 162, INTB_RBF, M1, MA, o); o = (APTR)X("SetIntVector audio", 162, INTB_AUD3, M1, MA, &i); X("SetIntVector back", 162, INTB_AUD3, M1, MA, o); X("AddIntServer", 168, INTB_VERTB, M1, MA, &i); X("RemIntServer", 174, INTB_VERTB, M1, MA, &i); i.is_Node.ln_Type = 0; X("Cause", 180, M0, M1, MA, &i); Delay(2);
    quiet = 1; X("Disable", 120, M0, M1, MA, MB); X("Enable", 126, M0, M1, MA, MB); X("Forbid", 132, M0, M1, MA, MB); quiet = 0; X("Permit", 138, M0, M1, MA, MB); X("SetSR", 144, 0, 0, MA, MB); X("GetCC", 528, M0, M1, MA, MB); X("CacheClearU", 636, M0, M1, MA, MB); X("CacheControl", 648, 0, 0, MA, MB); X("CacheClearE", 642, 256, 0x808, b1, MB);
    r = X("FindTask 0", 294, M0, M1, MA, 0); X("FindTask name", 294, M0, M1, MA, "input.device"); X("FindTask none", 294, M0, M1, MA, "nobody"); X("SetTaskPri", 300, 0, M1, MA, r); X("SetSignal", 306, 0, 0, MA, MB); X("SetSignal some", 306, 0x10000000, 0x10000000, MA, MB); X("Wait", 318, 0x10000000, M1, MA, MB); X("SetExcept", 312, 0, 0, MA, MB); X("Signal", 324, 0x20000000, M1, MA, r); r = X("AllocSignal", 330, -1, M1, MA, MB); X("FreeSignal", 336, r, M1, MA, MB); r = X("AllocTrap", 342, -1, M1, MA, MB); X("FreeTrap", 348, r, M1, MA, MB);
    r = X("CreateMsgPort", 666, M0, M1, MA, MB); p = (struct MsgPort *)r; r = X("CreateIORequest", 654, 48, M1, p, MB); io = (struct IORequest *)r; m = &io->io_Message; X("PutMsg", 366, M0, M1, p, m); X("WaitPort", 384, M0, M1, p, MB); X("GetMsg", 372, M0, M1, p, MB); X("GetMsg none", 372, M0, M1, p, MB); X("ReplyMsg", 378, M0, M1, MA, m); X("GetMsg", 372, M0, M1, p, MB); p->mp_Node.ln_Name = "regcmp.port"; X("AddPort", 354, M0, M1, MA, p); X("FindPort", 390, M0, M1, MA, "regcmp.port"); X("FindPort none", 390, M0, M1, MA, "regcmp none"); X("RemPort", 360, M0, M1, MA, p);
    X("OpenDevice", 444, 0, 0, "timer.device", io); io->io_Command = 9; ((ULONG *)io)[8] = 0; ((ULONG *)io)[9] = 1000; X("DoIO", 456, M0, M1, MA, io); ((ULONG *)io)[8] = 0; ((ULONG *)io)[9] = 20000; X("SendIO", 462, M0, M1, MA, io); X("CheckIO", 468, M0, M1, MA, io); X("WaitIO", 474, M0, M1, MA, io); X("CheckIO done", 468, M0, M1, MA, io); ((ULONG *)io)[8] = 5; X("SendIO", 462, M0, M1, MA, io); X("AbortIO", 480, M0, M1, MA, io); X("WaitIO aborted", 474, M0, M1, MA, io); X("CloseDevice", 450, M0, M1, MA, io); X("OpenDevice none", 444, 0, 0, "no.device", io); X("DeleteIORequest", 660, M0, M1, io, MB); X("DeleteMsgPort", 672, M0, M1, p, MB);
    r = X("OpenLibrary", 552, 0, M1, MA, "graphics.library"); X("CloseLibrary", 414, M0, M1, MA, r); X("OpenLibrary none", 552, 99, M1, MA, "graphics.library"); X("OpenLibrary nofile", 552, 0, M1, MA, "none.library"); r = X("OldOpenLibrary", 408, M0, M1, MA, "graphics.library"); u = (struct Library *)r; X("CloseLibrary", 414, M0, M1, MA, u); X("SumLibrary", 426, M0, M1, MA, u); X("OpenResource", 498, 0, M1, MA, "ciaa.resource"); X("OpenResource none", 498, 0, M1, MA, "no.resource"); X("FindResident", 96, M0, M1, MA, "dos.library"); X("FindResident none", 96, M0, M1, MA, "no.library");
    X("InitSemaphore", 558, M0, M1, &s, MB); X("ObtainSemaphore", 564, M0, M1, &s, MB); X("AttemptSemaphore", 576, M0, M1, &s, MB); X("ReleaseSemaphore", 570, M0, M1, &s, MB); X("ReleaseSemaphore", 570, M0, M1, &s, MB); X("ObtainShared", 678, M0, M1, &s, MB); X("ReleaseSemaphore", 570, M0, M1, &s, MB); X("AttemptShared", 720, M0, M1, &s, MB); X("ReleaseSemaphore", 570, M0, M1, &s, MB); s.ss_Link.ln_Name = "regcmp.sem"; X("AddSemaphore", 600, M0, M1, MA, &s); X("FindSemaphore", 594, M0, M1, MA, "regcmp.sem"); X("FindSemaphore none", 594, M0, M1, MA, "no sem"); X("RemSemaphore", 606, M0, M1, MA, &s);
    X("CopyMem", 624, 100, M1, b1, b2); X("CopyMem odd", 624, 99, M1, b1 + 1, b2); X("CopyMemQuick", 630, 128, M1, b1, b2); r = X("CreatePool", 696, 1, 4096, MA, MB); k = X("AllocPooled", 708, 100, M1, r, MB); X("FreePooled", 714, 100, M1, r, k); X("DeletePool", 702, M0, M1, r, MB);
}
static void fdos(void)
{
    static struct FileInfoBlock __attribute__((aligned(4))) f; static UBYTE b[128]; ULONG h, l, k;
#define E(n, o, a, b, c) (in.d[2] = (ULONG)(b), in.d[3] = (ULONG)(c), D(n, o, a))
    h = E("Open new", 30, "RAM:rc", MODE_NEWFILE, 0); E("Write", 48, h, "one\ntwo\n", 8); E("Seek", 66, h, 0, OFFSET_BEGINNING); E("Read", 42, h, b, 4); E("Read rest", 42, h, b, 100); E("Read end", 42, h, b, 100); E("FGetC end", 306, h, 0, 0); E("FPutC", 312, h, 'x', 0); E("Flush", 360, h, 0, 0); E("Close", 36, h, 0, 0); E("Open none", 30, "RAM:none", MODE_OLDFILE, 0); E("IoErr", 132, M1, 0, 0);
    l = E("Lock", 84, "RAM:rc", SHARED_LOCK, 0); E("Examine", 102, l, &f, 0); k = E("DupLock", 96, l, 0, 0); E("UnLock", 90, k, 0, 0); k = E("ParentDir", 210, l, 0, 0); E("Examine dir", 102, k, &f, 0); E("ExNext", 108, k, &f, 0); E("Info", 114, k, b, 0); l = l; { ULONG q = E("CurrentDir", 126, k, 0, 0); E("CurrentDir back", 126, q, 0, 0); } E("UnLock", 90, k, 0, 0); E("UnLock", 90, l, 0, 0); E("UnLock 0", 90, 0, 0, 0); E("Lock none", 84, "RAM:none", SHARED_LOCK, 0);
    E("Rename", 78, "RAM:rc", "RAM:rd", 0); E("SetProtection", 186, "RAM:rd", 0, 0); E("SetComment", 180, "RAM:rd", "c", 0); E("DeleteFile", 72, "RAM:rd", 0, 0); E("DeleteFile none", 72, "RAM:rd", 0, 0); k = E("CreateDir", 120, "RAM:rx", 0, 0); E("UnLock", 90, k, 0, 0); E("DeleteFile dir", 72, "RAM:rx", 0, 0); E("DateStamp", 192, b, 0, 0); E("Delay", 198, 1, 0, 0); E("Input", 54, M1, 0, 0); k = E("Output", 60, M1, 0, 0); E("IsInteractive", 216, k, 0, 0); k = E("LoadSeg", 150, "C:List", 0, 0); E("UnLoadSeg", 156, k, 0, 0); E("LoadSeg none", 150, "C:none", 0, 0); E("DeviceProc", 174, "RAM:", 0, 0); E("DeviceProc none", 174, "NOTHERE", 0, 0); E("Execute", 222, "Echo >NIL: x", 0, 0); k = E("AllocDosObject", 228, DOS_FIB, 0, 0); E("FreeDosObject", 234, DOS_FIB, k, 0); E("FilePart", 870, "RAM:a/b", 0, 0); E("CheckSignal", 792, 0x1000, 0, 0); E("SetIoErr", 462, 0, 0, 0); E("GetVar none", 906, "novar", b, 80); E("Cli", 492, M1, 0, 0);
}
static void fgfx(void)
{
    static struct RastPort rp; static struct BitMap bm; static struct View v; static struct SimpleSprite sp; static UWORD pat[2]; static struct TextAttr ta = { "topaz.font", 8, 0, 1 }; ULONG k; struct Region *r; static struct Rectangle q = { 1, 1, 9, 9 }; struct ViewPort *vp = &IntuitionBase->ActiveScreen->ViewPort; APTR view = GfxBase->ActiView; (void)v; (void)sp; (void)pat;
    in.d[2] = 64; G("InitBitMap", 390, 1, 64, &bm, MB); G("InitRastPort", 198, M0, M1, MA, &rp); rp.BitMap = &bm; k = G("AllocRaster", 492, 64, 64, MA, MB); bm.Planes[0] = (APTR)k; in.d[2] = 0; G("SetRast", 234, 0, M1, MA, &rp); G("SetAPen", 342, 1, M1, MA, &rp); G("SetBPen", 348, 0, M1, MA, &rp); G("SetDrMd", 354, 1, M1, MA, &rp); G("Move", 240, 3, 4, MA, &rp); G("Draw", 246, 20, 20, MA, &rp); in.d[2] = 9; in.d[3] = 9; G("RectFill", 306, 2, 2, MA, &rp); G("WritePixel", 324, 5, 5, MA, &rp); G("ReadPixel", 318, 5, 5, MA, &rp); G("ReadPixel out", 318, 500, 5, MA, &rp); G("Move", 240, 3, 20, MA, &rp); G("Text", 60, 3, M1, "abc", &rp); G("TextLength", 54, 3, M1, "abc", &rp);
    quiet = 1; G("OwnBlitter", 456, M0, M1, MA, MB); G("WaitBlit", 228, M0, M1, MA, MB); quiet = 0; G("DisownBlitter", 462, M0, M1, MA, MB); G("WaitTOF", 270, M0, M1, MA, MB); G("VBeamPos", 384, M0, M1, MA, MB); G("BltClear", 300, 64, 0, MA, k); k = G("OpenFont", 72, M0, M1, &ta, MB); G("SetFont", 66, k, M1, MA, &rp); G("CloseFont", 78, M0, M1, MA, k); G("FreeRaster", 498, 64, 64, bm.Planes[0], MB);
    k = G("GetColorMap", 570, 32, M1, MA, MB); G("GetRGB4", 582, 1, M1, k, MB); G("GetRGB4 out", 582, 500, M1, k, MB); G("FreeColorMap", 576, M0, M1, k, MB); r = (struct Region *)G("NewRegion", 516, M0, M1, MA, MB); G("OrRectRegion", 510, M0, M1, r, &q); G("ClearRegion", 528, M0, M1, r, MB); G("DisposeRegion", 534, M0, M1, r, MB); k = G("GetSprite", 408, -1, M1, &sp, MB); G("FreeSprite", 414, k, M1, MA, MB); G("InitView", 360, M0, M1, MA, &v); G("LoadView 0", 222, M0, M1, MA, 0); G("LoadView", 222, M0, M1, MA, view); G("MrgCop", 210, M0, M1, MA, view); G("WaitBOVP", 402, M0, M1, vp, MB);
}
static void fint(void)
{
    static struct NewWindow nw = { 10, 20, 200, 60, 0, 1, IDCMP_CLOSEWINDOW, WFLG_DRAGBAR | WFLG_CLOSEGADGET, NULL, NULL, "regcmp", NULL, NULL, 0, 0, 0, 0, WBENCHSCREEN }; static struct NewScreen ns = { 0, 0, 320, 200, 1, 0, 1, 0, CUSTOMSCREEN | SCREENQUIET, NULL, "regcmp", NULL, NULL }; static UBYTE b[128]; static struct IntuiText it = { 1, 0, 1, 0, 0, NULL, "text", NULL }; ULONG s, w;
    w = I("OpenWindow", 204, M0, M1, &nw, MB); I("ViewPortAddress", 300, M0, M1, w, MB); I("SetWindowTitles", 276, M0, M1, w, "a"); I("MoveWindow", 168, 4, 0, w, MB); I("ActivateWindow", 450, M0, M1, w, MB); I("WindowToBack", 306, M0, M1, w, MB); I("WindowToFront", 312, M0, M1, w, MB); I("RefreshWindowFrame", 456, M0, M1, w, MB); I("ModifyIDCMP", 150, 0, M1, w, MB); in.a[2] = 0; I("ClearPointer", 60, M0, M1, w, MB); I("CloseWindow", 72, M0, M1, w, MB);
    s = I("OpenScreen", 198, M0, M1, &ns, MB); I("ShowTitle", 282, 0, M1, s, MB); I("ScreenToBack", 246, M0, M1, s, MB); I("ScreenToFront", 252, M0, M1, s, MB); I("MakeScreen", 378, M0, M1, s, MB); I("RethinkDisplay", 390, M0, M1, MA, MB); I("RemakeDisplay", 384, M0, M1, MA, MB); I("ViewAddress", 294, M0, M1, MA, MB); I("CloseScreen", 66, M0, M1, s, MB);
    I("IntuiTextLength", 330, M0, M1, &it, MB); I("GetPrefs", 132, 100, M1, b, MB); quiet = 1; s = I("LockIBase", 414, 0, M1, MA, MB); quiet = 0; I("UnlockIBase", 420, M0, M1, s, MB); s = I("LockPubScreen", 510, M0, M1, 0, MB); I("UnlockPubScreen", 516, M0, M1, 0, s); I("WBenchToFront", 342, M0, M1, MA, MB); I("OpenWorkBench", 210, M0, M1, MA, MB); s = 0; in.a[2] = MB; I("CurrentTime", 84, M0, M1, b, b + 4); I("DisplayBeep", 96, M0, M1, IntuitionBase->ActiveScreen, MB); memset(b, 0, 128); s = I("AllocRemember", 396, 100, 1, b + 8, MB); I("FreeRemember", 408, -1, M1, b + 8, MB);
}
int main(int argc, char **argv)
{
    int i; for (i = 2; i < 8; i++) in.d[i] = 0x33330000 + i; for (i = 2; i < 6; i++) in.a[i] = 0x44440000 + i * 2; (void)never;
    GfxBase = (APTR)OpenLibrary("graphics.library", 0); IntuitionBase = (APTR)OpenLibrary("intuition.library", 0);
    switch (argc > 1 ? argv[1][0] : 'e') { case 'e': fexec(); break; case 'd': fdos(); break; case 'g': fgfx(); break; case 'i': fint(); }
    printf("end\n"); CloseLibrary((APTR)IntuitionBase); CloseLibrary((APTR)GfxBase); return 0;
}
