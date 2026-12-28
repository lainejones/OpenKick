/* SPDX-License-Identifier: MPL-2.0 */
#include "cmd.h"
COMMAND("avail", "CHIP/S,FAST/S,TOTAL/S,FLUSH/S")
static LONG start(struct Cmd *b)
{
    static const ULONG kind[] = { MEMF_CHIP, MEMF_FAST, 0 }; static const char name[3][6] = { "chip", "fast", "total" }; WORD i, n = 0;
    for (i = 0; i < 3; i++) n += b->a[i] != 0;
    if (n > 1) { PutStr("only one of CHIP, FAST, or TOTAL allowed\n"); return 5; }
    if (b->a[3]) { APTR m = AllocVec(0x7ffffff0, MEMF_PUBLIC); FreeVec(m); }  /* nobody has that much: everything unused goes */
    if (!n) PutStr("Type  Available    In-Use   Maximum   Largest\n");
    for (i = 0; i < 3; i++) {
        ULONG has, all;
        if (n && !b->a[i]) continue;
        Forbid(); has = AvailMem(kind[i]); all = AvailMem(kind[i] | MEMF_TOTAL); Permit();
        if (n) say("%ld\n", has); else say("%-5s%10ld%10ld%10ld%10ld\n", name[i], has, all - has, all, AvailMem(kind[i] | MEMF_LARGEST));
    }
    return 0;
}
