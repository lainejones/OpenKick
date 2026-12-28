/* SPDX-License-Identifier: MPL-2.0 */
#include "cmd.h"
#include <devices/timer.h>
COMMAND("wait", "/N,SEC=SECS/S,MIN=MINS/S,UNTIL/K")
static LONG start(struct Cmd *b)
{
    LONG n = b->a[0] ? NUM(0) : 1; struct DateStamp now;
    if (b->a[3]) {
        struct DateTime t; char *p; LONG colons = 0;
        for (p = STR(3); *p; p++) colons += *p == ':';
        t.dat_Format = FORMAT_DOS; t.dat_Flags = 0; t.dat_StrDay = t.dat_StrDate = NULL; t.dat_StrTime = STR(3);
        DateStamp(&now); t.dat_Stamp = now;
        if (colons != 1 || !StrToDate(&t)) { PutStr("Time should be HH:MM\n"); return FAIL; }
        n = (t.dat_Stamp.ds_Minute - now.ds_Minute) * 60 - (UWORD)now.ds_Tick / 50;
        if (n < 0) n += 86400;
    }
    else if (n < 0) { PutStr("Error in number\n"); return FAIL; }
    else if (b->a[2]) n *= 60;
    {
        struct MsgPort *p = CreateMsgPort(); struct timerequest *r = (struct timerequest *)CreateIORequest(p, sizeof *r); LONG rc = FAIL;
        if (r && !OpenDevice("timer.device", UNIT_VBLANK, (struct IORequest *)r, 0)) {
            r->tr_node.io_Command = TR_ADDREQUEST; r->tr_time.tv_secs = n; r->tr_time.tv_micro = 0; rc = 0;
            SendIO((struct IORequest *)r);
            if (Wait(1L << p->mp_SigBit | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) { AbortIO((struct IORequest *)r); SetIoErr(ERROR_BREAK); fault(b, NULL); rc = 10; }
            WaitIO((struct IORequest *)r); CloseDevice((struct IORequest *)r);
        }
        DeleteIORequest((struct IORequest *)r); DeleteMsgPort(p);
        return rc;
    }
}
