/* SPDX-License-Identifier: MPL-2.0 */
/* resdump - what the running Kickstart consists of: checksum, versions, every
   resident module with its address. Output of the original and of a rebuilt
   ROM can be compared line by line. CLI, 68000, OS 2.0+. */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/resident.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>

extern struct ExecBase *SysBase;

static void clean(const char *s, char *out, int max)
{
    int i = 0;
    if (s)
        while (*s && i < max - 1) {
            if (*s >= 32)
                out[i++] = *s;
            s++;
        }
    out[i] = 0;
}

int main(void)
{
    ULONG size = *(ULONG *)(0x1000000 - 20), *p, sum = 0;
    ULONG *t = (ULONG *)SysBase->ResModules;
    char name[40], id[60];
    int n = 0;

    if (size != 0x80000 && size != 0x40000) {
        printf("no Kickstart footer\n");
        return 10;
    }
    for (p = (ULONG *)(0x1000000 - size); p != (ULONG *)0x1000000; p++) {
        ULONG v = *p;
        sum += v;
        if (sum < v)
            sum++;
    }
    printf("rom %ld KB, checksum field $%08lx, sum $%08lx %s\n", (long)(size >> 10),
           (unsigned long)*(ULONG *)(0x1000000 - 24), (unsigned long)sum, sum == 0xFFFFFFFF ? "OK" : "BAD");
    printf("exec %d.%d, attnflags $%04x\n", SysBase->LibNode.lib_Version,
           SysBase->LibNode.lib_Revision, SysBase->AttnFlags);
    while (*t) {
        struct Resident *r;
        if (*t & 0x80000000) {
            t = (ULONG *)(*t & 0x7FFFFFFF);
            continue;
        }
        r = (struct Resident *)*t++;
        clean(r->rt_Name, name, sizeof(name));
        clean(r->rt_IdString, id, sizeof(id));
        printf("$%08lx pri %4d v%-3d %-24s %s\n", (unsigned long)r, r->rt_Pri, r->rt_Version, name, id);
        n++;
    }
    printf("%d residents\n", n);
    return sum == 0xFFFFFFFF ? 0 : 5;
}
