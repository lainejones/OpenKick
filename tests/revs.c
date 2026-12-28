/* SPDX-License-Identifier: MPL-2.0 */
/* revs - libraries, devices and resources whose version and revision in the base are not those in their ID text */
#include <exec/execbase.h>
#include <proto/exec.h>
#include <stdio.h>
int main(void)
{
    struct List *l[3]; struct Library *b; int i, n = 0, bad = 0; static struct { struct Library *b; } t[150];
    l[0] = &SysBase->LibList; l[1] = &SysBase->DeviceList; l[2] = &SysBase->ResourceList;
    Forbid(); for (i = 0; i < 3; i++) for (b = (struct Library *)l[i]->lh_Head; b->lib_Node.ln_Succ && n < 150; b = (struct Library *)b->lib_Node.ln_Succ) if (i < 2 || b->lib_Node.ln_Type == NT_RESOURCE || b->lib_Node.ln_Type == NT_LIBRARY) t[n++].b = b;
    Permit();
    for (i = 0; i < n; i++) {
        char *s; unsigned v = 0, r = 0; b = t[i].b; s = (char *)b->lib_IdString;
        if (!s || b->lib_NegSize > 4000 || b->lib_Version > 99 || (ULONG)s < 0x1000 || ((ULONG)s >= 0x200000 && (ULONG)s < 0xE00000)) { printf("     %s: no ID text\n", b->lib_Node.ln_Name); continue; }
        while (*s && !(s[0] == ' ' && s[1] >= '0' && s[1] <= '9')) s++;
        if (sscanf(s, " %u.%u", &v, &r) == 2 && (v != b->lib_Version || r != b->lib_Revision)) { printf("DIFF %s: base %d.%d, text %u.%u\n", b->lib_Node.ln_Name, b->lib_Version, b->lib_Revision, v, r); bad++; }
    }
    printf("%d looked at, %d differ\n", n, bad); return bad ? 5 : 0;
}
