/* SPDX-License-Identifier: MPL-2.0 */
/* ibpriv: where the bases of other libraries stand in IntuitionBase behind the public part, and the word at $b3a while the base is locked. Patches for 3.1 read both */
#include <exec/execbase.h>
#include <intuition/intuitionbase.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <stdio.h>
int main(void)
{
    UBYTE *b = (UBYTE *)IntuitionBase; struct Library *l = (struct Library *)b; WORD i; struct Node *n; ULONG k; WORD w[3]; printf("intuition %d.%d, %d bytes\n", l->lib_Version, l->lib_Revision, l->lib_PosSize);
    for (i = 80; i < (WORD)l->lib_PosSize - 3; i += 2) { ULONG v = *(ULONG *)(b + i); if (v == (ULONG)SysBase) printf(" $%x exec", i); Forbid(); for (n = SysBase->LibList.lh_Head; n->ln_Succ; n = n->ln_Succ) if ((ULONG)n == v) printf(" $%x %s", i, n->ln_Name); Permit(); }
    if (l->lib_PosSize > 0xb3a) { w[0] = *(WORD *)(b + 0xb3a); k = LockIBase(0); w[1] = *(WORD *)(b + 0xb3a); UnlockIBase(k); w[2] = *(WORD *)(b + 0xb3a); printf("\n$b3a: %d, locked %d, after %d\n", w[0], w[1], w[2]); } else printf("\nno $b3a\n");
    return 0;
}
