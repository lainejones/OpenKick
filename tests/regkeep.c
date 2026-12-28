/* SPDX-License-Identifier: MPL-2.0 */
/* regkeep: which of d1, a0 and a1 are the same after a call as before. The rules say that none has to be, but old programs go on using them. Letters: kept; -: changed; r: d0 is meant to be a result */
#include <exec/execbase.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <graphics/rastport.h>
#include <intuition/intuitionbase.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/layers.h>
#include <stdio.h>
#include <string.h>
struct IntuitionBase *IntuitionBase; struct GfxBase *GfxBase; struct Library *LayersBase;
ULONG in[12], out[4]; APTR base; LONG lvo;		/* d0-d7 a0-a3 */
extern void go(void);
__asm__("	.text\n	.globl _go\n_go:	movem.l d2-d7/a2-a6,-(sp)\n	move.l _base,a6\n	move.l _lvo,a4\n	add.l a6,a4\n	movem.l _in,d0-d7/a0-a3\n	jsr (a4)\n	movem.l d0/d1/a0/a1,_out\n	movem.l (sp)+,d2-d7/a2-a6\n	rts\n");
#define N 0x5a5a5a5a
static void c(const char *n, APTR b, LONG l, ULONG d0, ULONG d1, ULONG d2, ULONG d3, ULONG a0, ULONG a1, ULONG a2)
{
	ULONG a1in = a1 == N ? 0x00123456 : a1, a0in = a0 == N ? 0x00654320 : a0, d1in = d1 == N ? 0x77001234 : d1, d0in = d0 == N ? 0x66004321 : d0;
	memset(in, 0, sizeof in); in[0] = d0in; in[1] = d1in; in[2] = d2; in[3] = d3; in[8] = a0in; in[9] = a1in; in[10] = a2; base = b; lvo = l; go();
	printf("%-18s %s %s %s %s %08lx %08lx %08lx %08lx\n", n, out[0] == d0in ? "d0" : "--", out[1] == d1in ? "d1" : "--", out[2] == a0in ? "a0" : "--", out[3] == a1in ? "a1" : "--", out[0], out[1], out[2], out[3]); if (SysBase->IDNestCnt < 0 && SysBase->TDNestCnt < 0) fflush(stdout);
}
int main(void)
{
	static struct NewWindow nw = { 20, 20, 300, 100, 0, 1, IDCMP_CLOSEWINDOW, WFLG_CLOSEGADGET | WFLG_SIZEGADGET | WFLG_DRAGBAR | WFLG_DEPTHGADGET, 0, 0, "regs", 0, 0, 50, 30, 640, 200, WBENCHSCREEN };
	static struct NewScreen ns = { 0, 0, 320, 200, 2, 0, 1, 0, CUSTOMSCREEN | SCREENBEHIND }; static struct Message msg; static UBYTE ch[] = "abc"; static ULONG sem[20]; static struct List lh; static struct Node nd; static struct IntuiText it = { 1, 0, 1, 2, 2, 0, "text", 0 };
	struct Window *w; struct Screen *s; struct RastPort *rp; struct MsgPort *p; ULONG W, R, S; APTR I, G, X; static struct Gadget gad = { 0, 10, 30, 40, 12, GFLG_GADGHCOMP, GACT_RELVERIFY, GTYP_BOOLGADGET }; BPTR f;
	IntuitionBase = (APTR)OpenLibrary("intuition.library", 36); GfxBase = (APTR)OpenLibrary("graphics.library", 36); I = IntuitionBase; G = GfxBase; X = SysBase;
	w = OpenWindow(&nw); s = OpenScreen(&ns); rp = w->RPort; W = (ULONG)w; printf("window %lx rp %lx screen %lx\n", w, rp, s); R = (ULONG)rp; S = (ULONG)s; p = CreateMsgPort();
#define MV Delay(4)
	c("MoveWindow", I, -168, 3, 2, 0, 0, W, N, 0); MV; c("SizeWindow", I, -288, 3, 2, 0, 0, W, N, 0); MV; c("WindowToFront", I, -312, N, N, 0, 0, W, N, 0); MV; c("WindowToBack", I, -306, N, N, 0, 0, W, N, 0); MV; c("ActivateWindow", I, -450, N, N, 0, 0, W, N, 0); MV;
	c("WindowLimits", I, -318, 60, 40, 640, 200, W, N, 0); c("SetWindowTitles", I, -276, N, N, 0, 0, W, (ULONG)ch, (ULONG)-1); c("SetPointer", I, -270, 1, 16, 0, 0, W, (ULONG)AllocVec(200, MEMF_CHIP | MEMF_CLEAR), 0); c("ClearPointer", I, -60, N, N, 0, 0, W, N, 0); c("ModifyIDCMP", I, -150, 0x200, N, 0, 0, W, N, 0); c("ReportMouse", I, -234, 0, N, 0, 0, W, N, 0);
	c("MoveScreen", I, -162, 0, 5, 0, 0, S, N, 0); c("ScreenToFront", I, -252, N, N, 0, 0, S, N, 0); c("ScreenToBack", I, -246, N, N, 0, 0, S, N, 0); c("ShowTitle", I, -282, 0, N, 0, 0, S, N, 0); c("MakeScreen", I, -378, N, N, 0, 0, S, N, 0); c("RethinkDisplay", I, -390, N, N, 0, 0, N, N, 0); c("RemakeDisplay", I, -384, N, N, 0, 0, N, N, 0);
	c("ViewPortAddress", I, -300, N, N, 0, 0, W, N, 0); c("ViewAddress", I, -294, N, N, 0, 0, N, N, 0); c("DisplayBeep", I, -96, N, N, 0, 0, S, N, 0); c("CurrentTime", I, -84, N, N, 0, 0, (ULONG)&sem[0], (ULONG)&sem[1], 0); c("PrintIText", I, -216, 5, 5, 0, 0, R, (ULONG)&it, 0); c("IntuiTextLength", I, -330, N, N, 0, 0, (ULONG)&it, N, 0);
	c("AddGadget", I, -42, 0, N, 0, 0, W, (ULONG)&gad, 0); c("RefreshGadgets", I, -222, N, N, 0, 0, (ULONG)&gad, W, 0); c("OffGadget", I, -174, N, N, 0, 0, (ULONG)&gad, W, 0); c("OnGadget", I, -186, N, N, 0, 0, (ULONG)&gad, W, 0); c("RemoveGadget", I, -228, N, N, 0, 0, W, (ULONG)&gad, 0); c("BeginRefresh", I, -354, N, N, 0, 0, W, N, 0); c("EndRefresh", I, -366, 1, N, 0, 0, W, N, 0); c("RefreshWindowFrame", I, -456, N, N, 0, 0, W, N, 0);
	c("WBenchToFront", I, -342, N, N, 0, 0, N, N, 0); c("OpenWorkBench", I, -210, N, N, 0, 0, N, N, 0); c("DoubleClick", I, -102, 1, 2, 3, 4, N, N, 0); c("GetPrefs", I, -132, 20, N, 0, 0, (ULONG)sem, N, 0); c("LockIBase", I, -414, 0, N, 0, 0, N, N, 0); c("UnlockIBase", I, -420, N, N, 0, 0, out[0], N, 0); fflush(stdout);
	c("SetAPen", G, -342, 1, N, 0, 0, N, R, 0); c("SetBPen", G, -348, 0, N, 0, 0, N, R, 0); c("SetDrMd", G, -354, 1, N, 0, 0, N, R, 0); c("Move", G, -240, 10, 10, 0, 0, N, R, 0); c("Draw", G, -246, 50, 30, 0, 0, N, R, 0); c("Text", G, -60, 3, N, 0, 0, (ULONG)ch, R, 0); c("TextLength", G, -54, 3, N, 0, 0, (ULONG)ch, R, 0); c("WritePixel", G, -324, 5, 5, 0, 0, N, R, 0); c("ReadPixel", G, -318, 5, 5, 0, 0, N, R, 0);
	c("RectFill", G, -306, 5, 5, 20, 20, N, R, 0); c("SetRast", G, -234, 0, N, 0, 0, N, R, 0); c("ScrollRaster", G, -396, 1, 1, 5, 5, N, R, 0); c("WaitTOF", G, -270, N, N, 0, 0, N, N, 0); c("WaitBlit", G, -228, N, N, 0, 0, N, N, 0); c("OwnBlitter", G, -456, N, N, 0, 0, N, N, 0); c("DisownBlitter", G, -462, N, N, 0, 0, N, N, 0); c("WaitBOVP", G, -402, N, N, 0, 0, (ULONG)&s->ViewPort, N, 0);
	c("SetRGB4", G, -288, 1, 2, 3, 4, (ULONG)&s->ViewPort, N, 0); c("GetRGB4", G, -582, 1, N, 0, 0, (ULONG)s->ViewPort.ColorMap, N, 0); c("LoadRGB4", G, -192, 1, N, 0, 0, (ULONG)&s->ViewPort, (ULONG)sem, 0); c("VBeamPos", G, -384, N, N, 0, 0, N, N, 0); c("BltClear", G, -300, 100, 0, 0, 0, N, (ULONG)AllocVec(200, MEMF_CHIP | MEMF_CLEAR), 0); c("ClearEOL", G, -42, N, N, 0, 0, N, R, 0); c("SetSoftStyle", G, -90, 0, 7, 0, 0, N, R, 0); c("AskSoftStyle", G, -84, N, N, 0, 0, N, R, 0); c("InitRastPort", G, -198, N, N, 0, 0, N, (ULONG)AllocVec(200, MEMF_CLEAR), 0); c("InitBitMap", G, -390, 2, 320, 200, 0, (ULONG)AllocVec(200, MEMF_CLEAR), N, 0); c("ScrollVPort", G, -588, N, N, 0, 0, (ULONG)&s->ViewPort, N, 0); fflush(stdout);
	c("Forbid", X, -132, N, N, 0, 0, N, N, 0); c("Permit", X, -138, N, N, 0, 0, N, N, 0); c("Disable", X, -120, N, N, 0, 0, N, N, 0); c("Enable", X, -126, N, N, 0, 0, N, N, 0); c("FindTask", X, -294, N, N, 0, 0, N, 0, 0); c("SetSignal", X, -306, 0, 0, 0, 0, N, N, 0); c("Signal", X, -324, 0x2000, N, 0, 0, N, (ULONG)FindTask(0), 0); c("PutMsg", X, -366, N, N, 0, 0, (ULONG)p, (ULONG)&msg, 0); c("GetMsg", X, -372, N, N, 0, 0, (ULONG)p, N, 0); c("GetMsg empty", X, -372, N, N, 0, 0, (ULONG)p, N, 0); SetSignal(0, 0x2000);
	c("AllocMem", X, -198, 100, 1, 0, 0, N, N, 0); c("FreeMem", X, -210, 100, N, 0, 0, N, out[0], 0); c("AvailMem", X, -216, N, 1, 0, 0, N, N, 0); c("CopyMem", X, -624, 16, N, 0, 0, (ULONG)sem, (ULONG)(sem + 8), 0); lh.lh_Head = (struct Node *)&lh.lh_Tail; lh.lh_TailPred = (struct Node *)&lh.lh_Head; nd.ln_Name = "n";
	c("AddHead", X, -240, N, N, 0, 0, (ULONG)&lh, (ULONG)&nd, 0); c("Remove", X, -252, N, N, 0, 0, N, (ULONG)&nd, 0); c("AddTail", X, -246, N, N, 0, 0, (ULONG)&lh, (ULONG)&nd, 0); c("FindName", X, -276, N, N, 0, 0, (ULONG)&lh, (ULONG)"n", 0); c("RemTail", X, -264, N, N, 0, 0, (ULONG)&lh, N, 0); c("Enqueue", X, -270, N, N, 0, 0, (ULONG)&lh, (ULONG)&nd, 0); c("RemHead", X, -258, N, N, 0, 0, (ULONG)&lh, N, 0); memset(sem, 0, sizeof sem); c("InitSemaphore", X, -558, N, N, 0, 0, (ULONG)sem, N, 0); c("ObtainSemaphore", X, -564, N, N, 0, 0, (ULONG)sem, N, 0); c("ReleaseSemaphore", X, -570, N, N, 0, 0, (ULONG)sem, N, 0); c("SetTaskPri", X, -300, 0, N, 0, 0, N, (ULONG)FindTask(0), 0); c("CacheClearU", X, -636, N, N, 0, 0, N, N, 0); c("OpenLibrary", X, -552, 0, N, 0, 0, N, (ULONG)"graphics.library", 0); c("CloseLibrary", X, -414, N, N, 0, 0, N, out[0], 0); c("AllocSignal", X, -330, -1, N, 0, 0, N, N, 0); c("FreeSignal", X, -336, out[0], N, 0, 0, N, N, 0);
#define D(n, l, a, b, e) c(n, DOSBase, l, N, a, b, e, N, N, 0)
	{ static struct FileInfoBlock *fib; ULONG h, l; static struct InfoData *id; static LONG ds[3]; fib = AllocVec(sizeof *fib, MEMF_CLEAR); id = AllocVec(sizeof *id, MEMF_CLEAR);
	D("Output", -60, N, 0, 0); D("Input", -54, N, 0, 0); D("IoErr", -132, N, 0, 0); D("Delay", -198, 1, 0, 0); D("DateStamp", -192, (ULONG)ds, 0, 0);
	D("Open new", -30, (ULONG)"Ram:x", 1006, 0); h = out[0]; D("Write", -48, h, (ULONG)"hello", 5); D("Seek", -66, h, 0, -1); D("Seek 2", -66, h, 3, 0); D("Seek 3", -66, h, 2, 0); D("Read", -42, h, (ULONG)ds, 4); D("Seek bad", -66, h, 99, 0); D("IsInteractive", -216, h, 0, 0); D("Close", -36, h, 0, 0); D("Open no", -30, (ULONG)"Ram:none", 1005, 0); D("IoErr", -132, N, 0, 0); D("Write 0", -48, Output(), (ULONG)ds, 0);
	D("Lock", -84, (ULONG)"Ram:x", -2, 0); l = out[0]; D("DupLock", -96, l, 0, 0); D("UnLock", -90, out[0], 0, 0); D("Examine", -102, l, (ULONG)fib, 0); D("ExNext", -108, l, (ULONG)fib, 0); D("Info", -114, l, (ULONG)id, 0); D("ParentDir", -210, l, 0, 0); UnLock(out[0]); D("UnLock", -90, l, 0, 0); D("Lock no", -84, (ULONG)"Ram:none", -2, 0);
	D("CreateDir", -120, (ULONG)"Ram:d", 0, 0); D("UnLock", -90, out[0], 0, 0); D("Rename", -78, (ULONG)"Ram:x", (ULONG)"Ram:y", 0); D("SetProtection", -186, (ULONG)"Ram:y", 0, 0); D("SetComment", -180, (ULONG)"Ram:y", (ULONG)"c", 0); D("DeleteFile", -72, (ULONG)"Ram:y", 0, 0); D("DeleteFile no", -72, (ULONG)"Ram:y", 0, 0); D("CurrentDir", -126, 0, 0, 0); D("CurrentDir", -126, out[0], 0, 0);
	D("LoadSeg", -150, (ULONG)"Test:regkeep", 0, 0); D("UnLoadSeg", -156, out[0], 0, 0); D("LoadSeg no", -150, (ULONG)"Ram:none", 0, 0); D("DeviceProc", -174, (ULONG)"Ram:", 0, 0); D("WaitForChar", -204, Input(), 1, 0); D("Execute", -222, (ULONG)"Echo x >Ram:z", 0, 0); }
	CloseScreen(s); CloseWindow(w); return 0;
}
