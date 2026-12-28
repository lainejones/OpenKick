/* SPDX-License-Identifier: MPL-2.0 */
/* fsfrag DRIVE SEED FILES - fills a volume with files in many pieces, through its file system: several files grow in turns, others are deleted in between, drawers, notes, protection
 * bits, a rename. What is in a file follows from its number (tests/fsvol.py knows how), so that it can be compared without a copy. Test program of docs/diskrepair.md. */
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
unsigned long __stack = 20000;
static ULONG seed; static ULONG rnd(ULONG n) { seed = seed * 1103515245 + 12345; return (seed >> 16 & 0x7fff) % n; }
static void name(char *s, const char *d, int i) { static const char *t[] = { "f%d", "File number %d", "a rather long file name %d", "%d.info" }; int l; if (i % 10 < 7) sprintf(s, "%sd%d/", d, i % 7); else strcpy(s, d); l = strlen(s); sprintf(s + l, t[i % 4], i); }
#define OPEN 6
int main(int c, char **v)
{
    static UBYTE buf[8192]; char s[120], t[120]; int n, i, next = 0, k; BPTR f[OPEN], l; int num[OPEN]; ULONG left[OPEN], at[OPEN]; int bad = 0;
    if (c < 4) return 20;
    seed = atoi(v[2]); n = atoi(v[3]);
    for (i = 0; i < 7; i++) { sprintf(s, "%sd%d", v[1], i); if ((l = CreateDir(s))) UnLock(l); else bad++; }
    memset(f, 0, sizeof(f));
    for (;;) {
        BOOL any = FALSE;
        for (i = 0; i < OPEN; i++) {
            ULONG len, j;
            if (!f[i]) {
                if (next >= n) continue;
                num[i] = next++; name(s, v[1], num[i]); at[i] = 0; left[i] = num[i] % 13 == 5 ? 0 : num[i] % 5 == 0 ? 60000 + rnd(30000) * 4 : num[i] % 3 ? rnd(3000) : rnd(30000);
                if (!(f[i] = Open(s, MODE_NEWFILE))) { printf("%s: %ld\n", s, (long)IoErr()); bad++; continue; }
            }
            any = TRUE; len = 500 + rnd(7000); if (len > left[i]) len = left[i];
            for (j = 0; j < len; j++) buf[j] = (at[i] + j) * 7 + num[i] * 31 + (at[i] + j >> 8);
            if (len && Write(f[i], buf, len) != (LONG)len) { printf("write: %ld\n", (long)IoErr()); bad++; left[i] = len; }
            at[i] += len; left[i] -= len;
            if (!left[i]) {
                Close(f[i]); f[i] = 0;
                if (num[i] % 9 == 4) { name(s, v[1], num[i]); SetComment(s, "a note on this file"); SetProtection(s, 1 << 4 | 1 << 6); }
                if (num[i] % 4 == 3 && num[i] > 20) { k = num[i] - 13; name(s, v[1], k); DeleteFile(s); }
            }
        }
        if (!any) break;
    }
    for (i = 5; i < n; i += 37) { name(s, v[1], i); sprintf(t, "%sd%d/renamed %d", v[1], i % 5, i); Rename(s, t); }
    name(s, v[1], 0); sprintf(t, "%slink0", v[1]); if ((l = Lock(s, ACCESS_READ))) { if (!MakeLink(t, l, FALSE)) printf("hard link: %ld\n", (long)IoErr()); UnLock(l); }
    sprintf(t, "%ssoft1", v[1]); if (!MakeLink(t, (LONG)"d1/f1", TRUE)) printf("soft link: %ld\n", (long)IoErr());
    printf("%d files, %d errors\n", n, bad); return bad ? 10 : 0;
}
