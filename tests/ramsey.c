/* SPDX-License-Identifier: MPL-2.0 */
/* ramsey: the control register of the A4000's memory controller (A3000: another version of it), its version, processor and motherboard memory. Reads only */
#include <exec/execbase.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
int main(void)
{
    struct ExecBase *S = *(struct ExecBase **)4; struct MemHeader *m; ULONG old; UBYTE c, v;
    if (OpenResource("card.resource")) { puts("no Ramsey in this machine"); return 5; }
    old = (ULONG)SuperState(); c = *(volatile UBYTE *)0xde0003; v = *(volatile UBYTE *)0xde0043; UserState((APTR)old);
    printf("control $%02x version $%02x attn $%04x cacr $%08x", c, v, S->AttnFlags, (unsigned)CacheControl(0, 0)); Forbid();
    for (m = (struct MemHeader *)S->MemList.lh_Head; m->mh_Node.ln_Succ; m = (struct MemHeader *)m->mh_Node.ln_Succ) printf(" %x-%x", (unsigned)m->mh_Lower, (unsigned)m->mh_Upper);
    Permit(); printf("\n"); return 0;
}
