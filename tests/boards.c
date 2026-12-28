/* SPDX-License-Identifier: MPL-2.0 */
/* boards - what expansion.library found: boards, memory, slot map, devices to boot from. To compare one Kickstart with another. */
#include <exec/execbase.h>
#include <exec/memory.h>
#include <libraries/configvars.h>
#include <libraries/expansionbase.h>
#include <proto/exec.h>
#include <stdio.h>

struct Library *ExpansionBase;

int main(void)
{
    struct ExecBase *sys = *(struct ExecBase **)4;
    UBYTE *b;
    struct ConfigDev *cd;
    struct MemHeader *m;
    int i, j;

    if (!(ExpansionBase = OpenLibrary("expansion.library", 0)))
        return 20;
    b = (UBYTE *)ExpansionBase;
    printf("%s", (char *)ExpansionBase->lib_IdString);
    printf("\nflags %02x next Z3 %08lx open %d\n", b[34], *(ULONG *)(b + 40), ExpansionBase->lib_OpenCnt);
    for (cd = (struct ConfigDev *)((struct List *)(b + 60))->lh_Head; cd->cd_Node.ln_Succ; cd = (struct ConfigDev *)cd->cd_Node.ln_Succ)
        printf("board %5u/%-3u type %02x flags %02x serial %08lx rom %04x at %08lx size %08lx slot %04x/%04x cd %02x driver %d copy %d\n",
               cd->cd_Rom.er_Manufacturer, cd->cd_Rom.er_Product, cd->cd_Rom.er_Type, cd->cd_Rom.er_Flags, cd->cd_Rom.er_SerialNumber,
               cd->cd_Rom.er_InitDiagVec, (ULONG)cd->cd_BoardAddr, cd->cd_BoardSize, cd->cd_SlotAddr, cd->cd_SlotSize, cd->cd_Flags,
               cd->cd_Driver != 0, *(ULONG *)&cd->cd_Rom.er_Reserved0c != 0);
    for (m = (struct MemHeader *)sys->MemList.lh_Head; m->mh_Node.ln_Succ; m = (struct MemHeader *)m->mh_Node.ln_Succ)
        printf("memory %08lx-%08lx attr %04x pri %d %s\n", (ULONG)m->mh_Lower & ~0xFFFF, (ULONG)m->mh_Upper, m->mh_Attributes,
               m->mh_Node.ln_Pri, m->mh_Node.ln_Name ? m->mh_Node.ln_Name : "");
    printf("free slots");
    for (i = 0; i < 256; i = j) {
        for (j = i; j < 256 && b[88 + j] == b[88 + i]; j++)
            ;
        if (b[88 + i])
            printf(" %02x-%02x", i, j - 1);
    }
    printf("\n");
    CloseLibrary(ExpansionBase);
    return 0;
}
