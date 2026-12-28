/* SPDX-License-Identifier: MPL-2.0 */
/* wbtext [LAST]: what workbench.library gives for each text number (its call at -36, d0 = number) */
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <exec/execbase.h>
static ULONG ask(struct Library *l, LONG n)
{
    register ULONG d0 __asm("d0") = n; register struct Library *a6 __asm("a6") = l;
    __asm volatile("jsr -36(%%a6)" : "+r"(d0) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); return d0;
}
int main(int c, char **v)
{
    struct Library *l = OpenLibrary("workbench.library", 0); LONG n, last = c > 1 ? atoi(v[1]) : 190; if (!l) return 20;
    for (n = 0; n <= last; n++) { ULONG t = ask(l, n); if (t > 0x1000 && TypeOfMem((APTR)t) + (t >= 0xf80000 && t < 0x1000000)) { UBYTE *p = (UBYTE *)t; printf("%ld '", n); for (; *p; p++) if (*p == '\n') printf("\\n"); else putchar(*p); printf("'\n"); } else printf("%ld = %lx\n", n, t); }
    CloseLibrary(l); return 0;
}
