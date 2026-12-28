/* SPDX-License-Identifier: MPL-2.0 */
/* segdump - how dos.library knows the Shell: the ROMTag "shell", the resident list, each entry's segment list (data, no code), relative to the ROMTag.
 * Interface only: which names there are, their use counts, where the segments point. */
#include <exec/types.h>
#include <exec/resident.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
int main(void)
{
    struct Resident *r = FindResident("shell"); struct DosInfo *di; struct Segment *s; struct RootNode *rn = DOSBase->dl_Root; ULONG t = (ULONG)r; int i;
    if (r) printf("tag: flags %02x v%d type %d pri %d name '%s' id '%.40s' end +%lx init %+ld\n", r->rt_Flags, r->rt_Version, r->rt_Type, r->rt_Pri, r->rt_Name, r->rt_IdString, (ULONG)r->rt_EndSkip - t, (LONG)r->rt_Init - (LONG)t);
    printf("rn_ConsoleSegment tag%+ld  rn_ShellSegment tag%+ld\n", (LONG)BADDR(rn->rn_ConsoleSegment) - (LONG)t, (LONG)BADDR(rn->rn_ShellSegment) - (LONG)t);
    di = BADDR(rn->rn_Info);
    Forbid();
    for (s = BADDR(di->di_NetHand); s; s = BADDR(s->seg_Next)) {
        LONG a = (LONG)BADDR(s->seg_Seg); UBYTE *n = s->seg_Name;
        printf("%-12.*s uc %ld seg %08lx tag%+ld", n[0], n + 1, s->seg_UC, (ULONG)a, a - (LONG)t);
        if (s->seg_UC != CMD_INTERNAL) for (i = 0; i < 4 && a; i++) { ULONG *q = (ULONG *)a; printf(" | %p size %ld next %08lx", q, q[-1], q[0]); if (!q[0]) break; a = (LONG)BADDR(q[0]); }
        printf("\n");
    }
    Permit();
    return 0;
}
