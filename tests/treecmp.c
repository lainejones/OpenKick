/* SPDX-License-Identifier: MPL-2.0 */
/* treecmp A B - every file and drawer below A must be below B with the same contents, protection bits and comment. Links are left out. RC 0, or 20 when something differs. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
static ULONG files, dirs, links, bad, kb;
static UBYTE b1[32768], b2[32768];
static void drawer(const char *a, const char *b)
{
    struct FileInfoBlock *f = AllocDosObject(DOS_FIB, 0), *g = AllocDosObject(DOS_FIB, 0);
    char *p = AllocVec(1024, 0), *q = p + 512;
    BPTR l = Lock(a, ACCESS_READ), m;
    if (!l || !Examine(l, f)) { printf("%s: cannot be read, error %ld\n", a, (long)IoErr()); bad++; }
    else while (ExNext(l, f)) {
        strcpy(p, a); AddPart(p, f->fib_FileName, 512); strcpy(q, b); AddPart(q, f->fib_FileName, 512);
        if (f->fib_DirEntryType == ST_SOFTLINK || f->fib_DirEntryType == ST_LINKFILE || f->fib_DirEntryType == ST_LINKDIR) { links++; continue; }
        m = Lock(q, ACCESS_READ);
        if (!m || !Examine(m, g)) { printf("%s: missing, error %ld\n", q, (long)IoErr()); bad++; if (m) UnLock(m); continue; }
        UnLock(m);
        if (f->fib_Protection != g->fib_Protection || strcmp(f->fib_Comment, g->fib_Comment)) { printf("%s: protection or comment differs\n", q); bad++; }
        if (f->fib_DirEntryType > 0) { dirs++; drawer(p, q); continue; }
        files++;
        BPTR x = Open(p, MODE_OLDFILE), y = Open(q, MODE_OLDFILE);
        if (!x || !y) { printf("%s: cannot be opened, error %ld\n", x ? q : p, (long)IoErr()); bad++; }
        else for (;;) {
            LONG n = Read(x, b1, sizeof(b1)), k = Read(y, b2, sizeof(b2));
            if (n < 0 || n != k || memcmp(b1, b2, n)) { printf("%s: contents differ\n", q); bad++; break; }
            if (!n) break;
            kb += (ULONG)(n + 1023) >> 10;
        }
        if (x) Close(x);
        if (y) Close(y);
        if (SetSignal(0, 0) & SIGBREAKF_CTRL_C) { printf("break\n"); bad++; break; }
    }
    if (l) UnLock(l);
    FreeVec(p); FreeDosObject(DOS_FIB, f); FreeDosObject(DOS_FIB, g);
}
int main(int c, char **v)
{
    if (c != 3) { printf("treecmp A B\n"); return 20; }
    drawer(v[1], v[2]);
    printf("%u files, %u drawers, %u KB compared, %u links left out, %u wrong\n", files, dirs, kb, links, bad);
    return bad ? 20 : 0;
}
