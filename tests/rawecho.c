/* SPDX-License-Identifier: MPL-2.0 */
/* rawecho TEXT - to exec's debug output (RawPutChar; the TF4060's firmware sends it to its serial port), for marks in a boot list */
#include <proto/exec.h>
static void put(UBYTE c)
{
    register UBYTE d0 __asm("d0") = c;
    register struct ExecBase *a6 __asm("a6") = SysBase;
    __asm volatile("jsr -516(a6)" : "+r"(d0) : "r"(a6) : "d1", "a0", "a1", "cc", "memory");
}
int main(int argc, char **argv)
{
    int i;
    const char *s;
    put('\n'); put('#');
    for (i = 1; i < argc; i++) { put(' '); for (s = argv[i]; *s; s++) put(*s); }
    put('\n');
    return 0;
}
