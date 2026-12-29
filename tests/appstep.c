/* SPDX-License-Identifier: MPL-2.0 */
/* appstep FILE: writes a file, waits as long as PFS3 takes to put it on the disk, and adds to it in several ways; every answer is printed */
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
static LONG size(const char *n) { BPTR l = Lock(n, ACCESS_READ); struct FileInfoBlock *f = AllocDosObject(DOS_FIB, NULL); LONG r = -1; if (l) { if (Examine(l, f)) r = f->fib_Size; UnLock(l); } FreeDosObject(DOS_FIB, f); return r; }
int main(int c, char **v)
{
    static const LONG mode[] = { MODE_OLDFILE, MODE_READWRITE }; int m, w, k; char b[8]; if (c < 2) return 20;
    for (k = 0; k < 4; k++) for (m = 0; m < 2; m++) for (w = 0; w < 2; w++) {
        BPTR f = Open(v[1], MODE_NEWFILE); LONG s, t, u, x, e; Write(f, "hello", 5); Close(f); if (w) Delay(150);
        f = Open(v[1], mode[m]); if (!f) { printf("no file %ld\n", IoErr()); continue; }
        if (k == 1) Read(f, b, 2); if (k == 2) { s = Seek(f, 0, OFFSET_END); t = Seek(f, 0, OFFSET_CURRENT); } else if (k == 3) { while ((s = Read(f, b, 8)) > 0) ; t = Seek(f, 0, OFFSET_CURRENT); } else { s = Seek(f, 0, OFFSET_END); t = -9; }
        SetIoErr(0); u = Write(f, "END", 3); e = IoErr(); x = Close(f);
        printf("%s %s %-8s: seek %ld %ld write %ld (%ld) close %ld -> size %ld\n", m ? "rw " : "old", w ? "after 3 s" : "at once  ", k == 0 ? "end" : k == 1 ? "read,end" : k == 2 ? "end,tell" : "readall", s, t, u, e, x, size(v[1])); DeleteFile(v[1]);
    }
    return 0;
}
