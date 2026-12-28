/* SPDX-License-Identifier: MPL-2.0 */
#define DATES
#include "cmd.h"
#include <devices/timer.h>
COMMAND("date", "DAY,DATE,TIME,TO=VER/K")
static LONG setclock(struct Cmd *b, struct DateStamp *d)
{
    struct MsgPort *p = CreateMsgPort(); struct timerequest *t = (struct timerequest *)CreateIORequest(p, sizeof *t); LONG ok = 0;
    if (t && !OpenDevice("timer.device", UNIT_VBLANK, (struct IORequest *)t, 0)) {
        ULONG m = (UWORD)d->ds_Days * 1440UL + d->ds_Minute; UWORD tick = d->ds_Tick;        /* 16 bit factors: no 32 bit multiply on a 68000 */
        t->tr_node.io_Command = TR_SETSYSTIME; t->tr_time.tv_secs = (m << 6) - (m << 2) + tick / 50; t->tr_time.tv_micro = (UWORD)(tick % 50) * 20000UL;
        ok = !DoIO((struct IORequest *)t); CloseDevice((struct IORequest *)t);
    }
    DeleteIORequest((struct IORequest *)t); DeleteMsgPort(p);
    return ok;
}
static LONG start(struct Cmd *b)
{
    struct DateTime t; char day[LEN_DATSTRING], date[LEN_DATSTRING], time[LEN_DATSTRING]; BPTR to = Output();
    DateStamp(&t.dat_Stamp);
    if (b->a[0] || b->a[1] || b->a[2]) {
        LONG r = when(b, (char **)b->a, 3, &t.dat_Stamp);
        if (r < 2) { PutStr("***Bad args\n- use DD-MMM-YY or <dayname> or yesterday etc. to set date\n      HH:MM:SS OR HH:MM to set time\n"); return r ? 5 : FAIL; }
        if (!setclock(b, &t.dat_Stamp)) { PutStr("Can't set the time\n"); return FAIL; }
        if (!b->a[3]) return 0;
    }
    if (b->a[3] && !(to = Open(STR(3), MODE_NEWFILE))) return fault(b, STR(3));
    t.dat_Format = FORMAT_DOS; t.dat_Flags = 0; t.dat_StrDay = day; t.dat_StrDate = date; t.dat_StrTime = time;
    DateToStr(&t);
    { LONG a[3]; a[0] = (LONG)day; a[1] = (LONG)date; a[2] = (LONG)time; VFPrintf(to, "%s %s %s\n", a); }
    if (b->a[3]) Close(to);
    return 0;
}
