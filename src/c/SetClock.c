/* SPDX-License-Identifier: MPL-2.0 */
#include "cmd.h"
#include <devices/timer.h>
#define __NOLIBBASE__
#include <proto/battclock.h>
#define BattClockBase clock
COMMAND("setclock", "LOAD/S,SAVE/S,RESET/S")
static LONG start(struct Cmd *b)
{
    struct Node *clock = OpenResource("battclock.resource"); struct MsgPort *p; struct timerequest *t; LONG rc = FAIL;
    if (!b->a[0] && !b->a[1] && !b->a[2]) return 0;
    if (!clock) { PutStr("No clock\n"); return FAIL; }
    if (b->a[2]) { ResetBattClock(); return 0; }
    p = CreateMsgPort(); t = (struct timerequest *)CreateIORequest(p, sizeof *t);
    if (t && !OpenDevice("timer.device", UNIT_VBLANK, (struct IORequest *)t, 0)) {
        t->tr_node.io_Command = b->a[0] ? TR_SETSYSTIME : TR_GETSYSTIME; t->tr_time.tv_micro = 0;
        if (b->a[0]) t->tr_time.tv_secs = ReadBattClock();
        DoIO((struct IORequest *)t);
        if (b->a[1]) WriteBattClock(t->tr_time.tv_secs);
        CloseDevice((struct IORequest *)t); rc = 0;
    }
    DeleteIORequest((struct IORequest *)t); DeleteMsgPort(p);
    return rc;
}
