/* SPDX-License-Identifier: MPL-2.0 */
/* uaekey EVENT [VALUE]...: input events for WinUAE from inside, for example SPC_FREEZEBUTTON 1 (a freezer cartridge's button) */
#include <exec/types.h>
#include <string.h>
#include <stdio.h>
int main(int c, char **v)
{
    static char s[200], out[200]; int i; if (!*(volatile ULONG *)0xf0ff60) { printf("no WinUAE\n"); return 20; }
    for (i = 1; i < c; i++) { if (i > 1) strcat(s, " "); strcat(s, v[i]); }
    printf("%s: %ld\n", s, ((LONG (*)(ULONG, ULONG, char *, ULONG, char *, ULONG))0xf0ff60)(82, 0xffffffffUL, s, strlen(s), out, sizeof(out))); fflush(stdout); return 0;
}
