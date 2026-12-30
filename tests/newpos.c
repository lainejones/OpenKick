/* SPDX-License-Identifier: MPL-2.0 */
/* newpos - IECLASS_NEWPOINTERPOS: where is the pointer afterwards? */
#include <exec/types.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>
struct IntuitionBase *IntuitionBase; static struct IOStdReq *io;
static void event(struct InputEvent *e) { io->io_Command = IND_WRITEEVENT; io->io_Data = e; io->io_Length = sizeof(*e); DoIO((struct IORequest *)io); }
int main(void)
{
    static struct InputEvent e; static struct IEPointerPixel p; static struct IENewTablet t; int i; struct Screen *s; struct MsgPort *mp = CreateMsgPort();
    IntuitionBase = (void *)OpenLibrary("intuition.library", 39); io = (void *)CreateIORequest(mp, sizeof(*io)); if (OpenDevice("input.device", 0, (struct IORequest *)io, 0)) return 20;
    s = LockPubScreen(0);
    for (i = 0; i < 10; i++) {
        memset(&e, 0, sizeof(e)); p.iepp_Screen = i == 7 ? 0 : s; p.iepp_Position.X = 100 + i * 30; p.iepp_Position.Y = 50 + i * 7; e.ie_Class = IECLASS_NEWPOINTERPOS; e.ie_SubClass = IESUBCLASS_PIXEL; e.ie_EventAddress = &p;
        if (i & 1) e.ie_Qualifier = IEQUALIFIER_RELATIVEMOUSE; if (i & 2) e.ie_Code = IECODE_NOBUTTON; if (i & 4) CurrentTime(&e.ie_TimeStamp.tv_secs, &e.ie_TimeStamp.tv_micro);
        event(&e); printf("%d: wanted %d,%d", i, p.iepp_Position.X, p.iepp_Position.Y); printf(" at once %d,%d", s->MouseX, s->MouseY); Delay(10); printf(" later %d,%d\n", s->MouseX, s->MouseY);
    }
    memset(&e, 0, sizeof(e)); e.ie_Class = IECLASS_POINTERPOS; e.ie_Code = IECODE_NOBUTTON; e.ie_X = 200; e.ie_Y = 100; event(&e); Delay(10); printf("POINTERPOS 200,100: %d,%d\n", s->MouseX, s->MouseY);
    UnlockPubScreen(0, s); CloseDevice((struct IORequest *)io); return 0;
}
