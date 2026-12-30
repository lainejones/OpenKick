/* SPDX-License-Identifier: MPL-2.0 */
/* wbmem - when does Workbench bring the free memory in its screen title up to date? Holds 1 MB while its own window goes, frees it, then does one thing at a time. "old": the title still has the number from before. */
#include <exec/types.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>
struct IntuitionBase *IntuitionBase; static struct IOStdReq *io; static char now[120], held[120];
static void title(char *b) { struct Screen *s = LockPubScreen("Workbench"); Forbid(); strncpy(b, s->Title ? (char *)s->Title : "", 119); Permit(); UnlockPubScreen(0, s); }
static void event(int class, int code, int qual, int x, int y) { static struct InputEvent e; memset(&e, 0, sizeof(e)); e.ie_Class = class; e.ie_Code = code; e.ie_Qualifier = qual; e.ie_X = x; e.ie_Y = y; io->io_Command = IND_WRITEEVENT; io->io_Data = &e; io->io_Length = sizeof(e); DoIO((struct IORequest *)io); Delay(4); }
static void to(int x, int y) { event(IECLASS_RAWMOUSE, IECODE_NOBUTTON, IEQUALIFIER_RELATIVEMOUSE, -2000, -2000); event(IECLASS_RAWMOUSE, IECODE_NOBUTTON, IEQUALIFIER_RELATIVEMOUSE, x, y); }
static void button(int b) { event(IECLASS_RAWMOUSE, b, IEQUALIFIER_RELATIVEMOUSE, 0, 0); event(IECLASS_RAWMOUSE, b | IECODE_UP_PREFIX, IEQUALIFIER_RELATIVEMOUSE, 0, 0); }
static void hold(void) { APTR m = AllocMem(1 << 20, MEMF_ANY); struct Window *w = OpenWindowTags(0, WA_Left, 300, WA_Top, 60, WA_Width, 100, WA_Height, 40, WA_Activate, TRUE, WA_CloseGadget, TRUE, TAG_DONE); Delay(25); CloseWindow(w); Delay(50); title(held); if (m) FreeMem(m, 1 << 20); else printf("no memory\n"); }
static void look(char *what) { Delay(25); title(now); printf("%-24s %s   (%s)\n", what, strcmp(now, held) ? "new" : "old", now); fflush(stdout); }
int main(int n, char **v)
{
    struct MsgPort *p = CreateMsgPort(); int x = n > 1 ? atoi(v[1]) : 400, y = n > 2 ? atoi(v[2]) : 180; struct Screen *s;
    IntuitionBase = (void *)OpenLibrary("intuition.library", 39); io = (void *)CreateIORequest(p, sizeof(*io)); if (OpenDevice("input.device", 0, (struct IORequest *)io, 0)) return 20;
    s = LockPubScreen("Workbench"); if (s->ViewPort.Modes & HIRES) x *= 1; UnlockPubScreen(0, s);
    to(x, y); button(IECODE_LBUTTON); Delay(25);
    hold(); look("at once"); Delay(300); look("after 6 s");
    hold(); to(x, y); look("mouse moved"); button(IECODE_LBUTTON); look("click on nothing"); button(IECODE_LBUTTON); look("again");
    hold(); to(x, y); button(IECODE_RBUTTON); look("menu button");
    hold(); event(IECLASS_RAWKEY, 0x45, 0, 0, 0); event(IECLASS_RAWKEY, 0xc5, 0, 0, 0); look("a key");
    hold(); event(IECLASS_DISKINSERTED, 0, 0, 0, 0); look("disk inserted");
    hold(); Execute("Run >NIL: C:Wait 1", 0, Output()); Delay(100); look("a command ran");
    hold(); to(30, 40); button(IECODE_LBUTTON); look("click on an icon"); to(x, y); button(IECODE_LBUTTON); look("and off it");
    { struct Window *w; hold(); w = OpenWindowTags(0, WA_Left, 300, WA_Top, 60, WA_Width, 100, WA_Height, 40, WA_Activate, TRUE, TAG_DONE); look("another window active"); to(x, y); button(IECODE_LBUTTON); look("click back"); CloseWindow(w); }
    printf("ended\n"); CloseDevice((struct IORequest *)io); return 0;
}
