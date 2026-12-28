/* SPDX-License-Identifier: MPL-2.0 */
/* wbcycle [N [TICKS]]: closes and opens the Workbench screen N times, TICKS (25) between, as IPrefs does after a change of the screen mode */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <stdlib.h>
int main(int c, char **v)
{
    int n = c > 1 ? atoi(v[1]) : 1, w = c > 2 ? atoi(v[2]) : 25;
    while (n-- > 0) { LONG a = CloseWorkBench(), b; if (w) Delay(w); b = (LONG)OpenWorkBench(); printf("close %ld open %s\n", a, b ? "yes" : "no"); fflush(stdout); Delay(50); }
    return 0;
}
