/* SPDX-License-Identifier: MPL-2.0 */
/* kicktag SET | (nothing) - put a module in exec's KickTag list, as accelerators and boot tools do, and see after a software reset
 * whether it is still there. rc 0: it is there and was started; 5: it is not */
#include <string.h>
#include <stdio.h>
#include <stddef.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/resident.h>
#include <proto/exec.h>
#include <proto/dos.h>

#define NAME "oktest.kicktag"
struct Mod { struct MemList ml; struct Resident r; APTR tags[2]; char name[20]; UWORD code[8]; ULONG started; };

int main(int argc, char **argv)
{
    struct Mod *m;
    struct Resident *r;
    if (argc < 2) {
        if (!(r = FindResident((STRPTR)NAME))) {
            BPTR f = Open("Test:tagaddr", MODE_OLDFILE);        /* why? */
            printf("kick tag: gone\n");
            printf("exec: KickMemPtr $%lx KickTagPtr $%lx sum $%lx, now $%lx\n", (ULONG)SysBase->KickMemPtr, (ULONG)SysBase->KickTagPtr,
                (ULONG)SysBase->KickCheckSum, (ULONG)SumKickData());
            if (f) {
                ULONG was[2 + sizeof(struct Mod) / 4], i, *now;
                Read(f, was, sizeof was); Close(f);
                now = (ULONG *)was[0];
                for (i = 0; i < sizeof(struct Mod) / 4; i++)
                    if (now[i] != was[i + 1]) printf("  $%lx: was %08lx, is %08lx\n", (ULONG)&now[i], was[i + 1], now[i]);
            }
            return 5;
        }
        m = (struct Mod *)((UBYTE *)r - offsetof(struct Mod, r));
        printf("kick tag: kept, started %ld\n", m->started);
        return m->started ? 0 : 5;
    }
    if (!(m = AllocMem(sizeof *m, MEMF_PUBLIC | MEMF_CLEAR))) return 20;
    m->ml.ml_NumEntries = 1;
    m->ml.ml_ME[0].me_Addr = m; m->ml.ml_ME[0].me_Length = sizeof *m;
    m->ml.ml_Node.ln_Name = m->name;
    strcpy(m->name, NAME);
    m->code[0] = 0x52B9; m->code[1] = (ULONG)&m->started >> 16; m->code[2] = (ULONG)&m->started;    /* addq.l #1,started */
    m->code[3] = 0x7000; m->code[4] = 0x4E75;
    m->r.rt_MatchWord = RTC_MATCHWORD; m->r.rt_MatchTag = &m->r; m->r.rt_EndSkip = m + 1;
    m->r.rt_Flags = RTF_COLDSTART; m->r.rt_Version = 1; m->r.rt_Pri = 10;
    m->r.rt_Name = m->r.rt_IdString = m->name; m->r.rt_Init = m->code;
    m->tags[0] = &m->r;
    Forbid();
    m->ml.ml_Node.ln_Succ = SysBase->KickMemPtr; SysBase->KickMemPtr = &m->ml;
    if (SysBase->KickTagPtr) m->tags[1] = (APTR)((ULONG)SysBase->KickTagPtr | 0x80000000);
    SysBase->KickTagPtr = m->tags;
    SysBase->KickCheckSum = (APTR)SumKickData();
    CacheClearU();
    Permit();
    {
        BPTR f = Open("Test:tagaddr", MODE_NEWFILE);
        if (f) { ULONG a = (ULONG)m; Write(f, &a, 4); Write(f, m, sizeof *m); Close(f); }
    }
    printf("kick tag: set at $%08lx\n", (ULONG)&m->r);
    return 0;
}
