/* SPDX-License-Identifier: MPL-2.0 */
/* ptrpos MODE...: a screen in each mode, the mouse sent to several places: where intuition says it is and which place the sprite gets (the words the chips read) */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <graphics/gfxbase.h>
#include <graphics/sprite.h>
#include <graphics/gfxmacros.h>
#include <graphics/monitor.h>
#include <graphics/copper.h>
#include <graphics/view.h>
#include <intuition/intuitionbase.h>
#include <intuition/screens.h>
#include <stdio.h>
#include <stdlib.h>
static struct IOStdReq *io; static struct Screen *s;
static void go(WORD x, WORD y) { static struct InputEvent e; static struct IEPointerPixel p; p.iepp_Screen = s; p.iepp_Position.X = x; p.iepp_Position.Y = y; e.ie_Class = IECLASS_NEWPOINTERPOS; e.ie_SubClass = IESUBCLASS_PIXEL; e.ie_Code = IECODE_NOBUTTON; e.ie_Qualifier = 0; e.ie_EventAddress = &p; io->io_Command = IND_WRITEEVENT; io->io_Data = &e; io->io_Length = sizeof(e); DoIO((struct IORequest *)io); Delay(3); }
static void rel(WORD x, WORD y) { static struct InputEvent e; e.ie_Class = IECLASS_RAWMOUSE; e.ie_SubClass = 0; e.ie_Code = IECODE_NOBUTTON; e.ie_Qualifier = IEQUALIFIER_RELATIVEMOUSE; e.ie_X = x; e.ie_Y = y; io->io_Command = IND_WRITEEVENT; io->io_Data = &e; io->io_Length = sizeof(e); DoIO((struct IORequest *)io); Delay(3); }
static void show(const char *n, int a, int b) { struct IntuitionBase *i = (struct IntuitionBase *)IntuitionBase; struct SimpleSprite *p = ((struct GfxBase *)GfxBase)->SimpleSprites[0]; printf("  %s %d,%d: mouse %d,%d screen %d,%d", n, a, b, i->MouseX, i->MouseY, s->MouseX, s->MouseY); if (p && p->posctldata) printf(" sprite %04x %04x", p->posctldata[0], p->posctldata[((struct ExtSprite *)p)->es_wordwidth == 1 || ((struct ExtSprite *)p)->es_wordwidth > 4 ? 1 : ((struct ExtSprite *)p)->es_wordwidth]); printf("\n"); }
int main(int c, char **v)
{
    static const WORD at[][2] = { { 0, 0 }, { 1, 1 }, { 2, 2 }, { 3, 3 }, { 100, 50 }, { 101, 51 }, { 319, 199 }, { 319, 255 }, { 639, 511 } }; int k, i; struct MsgPort *p = CreateMsgPort(); io = (struct IOStdReq *)CreateIORequest(p, sizeof(*io)); if (OpenDevice("input.device", 0, (struct IORequest *)io, 0)) return 20;
    for (k = 1; k < c; k++) { ULONG err = 0; s = OpenScreenTags(NULL, SA_DisplayID, strtoul(v[k], 0, 16), SA_Depth, 2, SA_ErrorCode, (ULONG)&err, TAG_DONE); if (!s) { printf("%s: no screen, error %ld\n", v[k], err); continue; } printf("%s: %dx%d at %d,%d\n", v[k], s->Width, s->Height, s->LeftEdge, s->TopEdge); Delay(5);
        { struct GfxBase *g = (struct GfxBase *)GfxBase; struct MonitorSpec *m = g->ActiView && g->ActiView->Modes & EXTEND_VSTRUCT ? ((struct ViewExtra *)GfxLookUp(g->ActiView))->Monitor : NULL; struct ExtSprite *e = (struct ExtSprite *)g->SimpleSprites[0]; struct CopIns *i; int n; if (!m) m = g->current_monitor; printf(" monitor %s flags %04x ratio %ld,%ld scandbl %02x fmode %04x ext %02x soft %02x\n", m->ms_Node.xln_Name, m->ms_Flags, m->ratioh, m->ratiov, g->ScanDoubledSprites, g->SpriteFMode, g->ExtSprites, g->SoftSprites); for (i = s->ViewPort.DspIns->CopIns, n = 0; n < s->ViewPort.DspIns->Count; n++, i++) if (!(i->OpCode & 3) && (i->DESTADDR & 0xfff) == 0x1fc) printf(" 1fc=%04x\n", (UWORD)i->DESTDATA); printf(" data"); for (n = 0; n < 60; n += 2) printf(" %04x", e->es_SimpleSprite.posctldata[n]); printf("\n"); }
        for (i = 0; i < 9; i++) { go(at[i][0], at[i][1]); show("to", at[i][0], at[i][1]); } rel(-3000, -3000); show("rel", -3000, -3000); rel(3000, 3000); show("rel", 3000, 3000); rel(-101, -101); show("rel", -101, -101); rel(-1, -1); show("rel", -1, -1); rel(-1, -1); show("rel", -1, -1); CloseScreen(s); fflush(stdout); }
    CloseDevice((struct IORequest *)io); return 0;
}
