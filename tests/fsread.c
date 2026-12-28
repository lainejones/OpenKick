/* SPDX-License-Identifier: MPL-2.0 */
/* fsread DRIVE: - reads everything on a volume through its file system, and compares it with what fsfrag.c wrote. Files whose name begins with "file-" only have to be readable. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
static ULONG files, dirs, bad, bytes; static UBYTE buf[8192];
static void drawer(BPTR l)
{
    struct FileInfoBlock *f = AllocDosObject(DOS_FIB, 0); BPTR old = CurrentDir(l);
    if (Examine(l, f)) while (ExNext(l, f)) {
        if (f->fib_DirEntryType == ST_SOFTLINK) continue;
        if (f->fib_DirEntryType > 0) { BPTR d = Lock(f->fib_FileName, ACCESS_READ); dirs++; if (!d) { printf("%s: lock error %ld\n", f->fib_FileName, (long)IoErr()); bad++; } else { drawer(d); UnLock(d); } }
        else {
            BPTR h = Open(f->fib_FileName, MODE_OLDFILE); LONG n, at = 0, i, no = 0; char *s = f->fib_FileName; BOOL known = strncmp(s, "file-", 5) != 0, wrong = FALSE; files++;
            for (i = strlen(s); i && (s[i - 1] < '0' || s[i - 1] > '9'); i--); { LONG m = 1; for (; i && s[i - 1] >= '0' && s[i - 1] <= '9'; i--) no += (s[i - 1] - '0') * m, m *= 10; }
            if (!h) { printf("%s: error %ld\n", s, (long)IoErr()); bad++; continue; }
            while ((n = Read(h, buf, sizeof(buf))) > 0) { for (i = 0; i < n && known; i++, at++) if (buf[i] != (UBYTE)(at * 7 + no * 31 + (at >> 8))) { wrong = TRUE; known = FALSE; } bytes += n; if (!known) at = -1; }
            if (n < 0 || wrong) { printf("%s: %s %ld\n", s, wrong ? "wrong contents" : "read error", (long)IoErr()); bad++; } Close(h);
        }
    }
    if (IoErr() != ERROR_NO_MORE_ENTRIES) { printf("ExNext: error %ld\n", (long)IoErr()); bad++; }
    CurrentDir(old); FreeDosObject(DOS_FIB, f);
}
int main(int c, char **v) { BPTR l = Lock(v[1], ACCESS_READ); if (!l) { printf("%s error %ld\n", v[1], (long)IoErr()); return 20; } drawer(l); UnLock(l); printf("%s %lu files, %lu drawers, %lu bytes, %lu wrong\n", v[1], files, dirs, bytes, bad); return bad ? 10 : 0; }
