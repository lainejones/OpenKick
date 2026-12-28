/* SPDX-License-Identifier: MPL-2.0 */
/* inhloop COUNT SEED DRIVE:... - writes a file to every drive, inhibits one and lets it go at once, writes again, and so on, COUNT times (tests/inhtest.py). Every volume must go on answering.
 * Drives of the test only: it writes. */
#include <exec/types.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static ULONG seed; static ULONG R(ULONG n) { seed = seed * 1103515245UL + 12345; return (seed >> 12) % n; }
static int fails, waited;
/* a drive that was let go may need a moment until its volume is back */
static void put(const char *drive, int file, int round)
{
    char name[80], text[40]; BPTR f; int i, n; LONG err = 0;
    sprintf(name, "%sinh%d", drive, file); n = sprintf(text, "round %d\n", round);
    for (i = 0; i < 50; i++) {
        if ((f = Open(name, MODE_NEWFILE))) { int ok = Write(f, text, n) == n; if (!Close(f)) ok = 0; if (ok) { waited += i; return; } }
        err = IoErr(); Delay(5);
    }
    printf("round %d: %s not written, error %ld\n", round, name, err); fails++;
}
int main(int argc, char **argv)
{
    int n = atoi(argv[1]), i, k, vols = argc - 3; struct Process *me = (APTR)FindTask(0);
    seed = atoi(argv[2]); me->pr_WindowPtr = (APTR)-1; setvbuf(stdout, NULL, _IOLBF, 1024);
    for (i = 1; i <= n; i++) {
        char *v = argv[3 + R(vols)]; int twice = R(4) == 0;
        for (k = 0; k < vols; k++) put(argv[3 + k], R(3), i);
        if (R(2)) Delay(R(30));
        if (!Inhibit(v, DOSTRUE)) { printf("round %d: Inhibit %s: error %ld\n", i, v, IoErr()); fails++; continue; }
        if (twice) { Inhibit(v, DOSTRUE); Inhibit(v, DOSFALSE); }
        Inhibit(v, DOSFALSE);
        for (k = 0; k < vols; k++) put(argv[3 + k], R(3), i);
        if (i % 25 == 0) printf("%d rounds\n", i);
    }
    for (k = 0; k < vols; k++) put(argv[3 + k], 9, n);
    printf("%d rounds in all, %d failed, waited %d times for a volume\n", n, fails, waited);
    return 0;
}
