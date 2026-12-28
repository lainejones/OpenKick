// SPDX-License-Identifier: MPL-2.0
/* below - which input events come through Intuition to a handler below it (priority 10), and to one above it (60), by class: with nothing open, in an active window,
   in one with INTUITICKS, and in a window without IDCMP. Run it with 3.1 and ours. */
#include <exec/types.h>
#include <exec/interrupts.h>
#include <exec/memory.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>
static volatile UWORD seen[2][32];
static struct InputEvent *look(register struct InputEvent *l __asm("a0"), register volatile UWORD *n __asm("a1")) { struct InputEvent *e; for (e = l; e; e = e->ie_NextEvent) n[e->ie_Class & 31]++; return l; }
static void say(const char *t)
{
    int i, k; for (k = 0; k < 2; k++) for (i = 0; i < 32; i++) seen[k][i] = 0;
    Delay(100); printf("%s:", t);
    for (i = 0; i < 32; i++) if (seen[0][i] || seen[1][i]) { if (i == IECLASS_TIMER) printf(" timer above %s below %s", seen[0][i] > 10 ? "yes" : "no", seen[1][i] > 10 ? "yes" : seen[1][i] ? "some" : "no"); else printf(" class %d %d/%d", i, seen[0][i], seen[1][i]); }
    printf("\n");
}
/* the moves and the button come from outside (tests/below.py): one line for every quarter of a second with an event of the mouse */
static void mouse(int secs)
{
    int i, k, t; for (t = 0; t < secs * 4; t++) { for (k = 0; k < 2; k++) for (i = 0; i < 32; i++) seen[k][i] = 0; Delay(12); if (seen[0][2] || seen[0][4] || seen[0][18]) printf("mouse %d: raw %d/%d pos %d/%d timer %d/%d\n", t, seen[0][2], seen[1][2], seen[0][4], seen[1][4], seen[0][6], seen[1][6]); }
}
int main(int argc, char **argv)
{
    struct MsgPort *p = CreateMsgPort(); struct IOStdReq *r = (struct IOStdReq *)CreateIORequest(p, sizeof *r); static struct Interrupt h[2]; struct Window *w; int k;
    if (OpenDevice("input.device", 0, (struct IORequest *)r, 0)) return 20;
    for (k = 0; k < 2; k++) { h[k].is_Node.ln_Pri = k ? 10 : 60; h[k].is_Node.ln_Name = "below"; h[k].is_Code = (void (*)())look; h[k].is_Data = (APTR)seen[k]; r->io_Command = IND_ADDHANDLER; r->io_Data = &h[k]; DoIO((struct IORequest *)r); }
    say("start");
    w = OpenWindowTags(NULL, WA_Activate, TRUE, WA_Width, 200, WA_Height, 80, TAG_END); Delay(25); say("window without IDCMP"); if (w) CloseWindow(w);
    w = OpenWindowTags(NULL, WA_Activate, TRUE, WA_Width, 200, WA_Height, 80, WA_IDCMP, IDCMP_RAWKEY, TAG_END); Delay(25); say("window with RAWKEY"); if (w) CloseWindow(w);
    w = OpenWindowTags(NULL, WA_Activate, TRUE, WA_Width, 200, WA_Height, 80, WA_IDCMP, IDCMP_INTUITICKS, TAG_END); Delay(25); say("window with INTUITICKS"); if (w) CloseWindow(w);
    Delay(25); say("closed again");
    if (argc > 1) { w = OpenWindowTags(NULL, WA_Activate, TRUE, WA_Width, 600, WA_Height, 180, WA_IDCMP, IDCMP_RAWKEY, TAG_END); printf("mouse\n"); mouse(20); if (w) CloseWindow(w); }
    for (k = 0; k < 2; k++) { r->io_Command = IND_REMHANDLER; r->io_Data = &h[k]; DoIO((struct IORequest *)r); }
    CloseDevice((struct IORequest *)r); DeleteIORequest((struct IORequest *)r); DeleteMsgPort(p); printf("ended\n"); return 0;
}
