/* SPDX-License-Identifier: MPL-2.0 */
/* oddstack DIR: calls of dos.library with the stack on a long word and 2 bytes beside one. Compiled C has it on a long word as a rule, programs in assembler do not */
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>
LONG by;
/* dos call at offset o with d1-d4, the stack moved by "by" */
LONG call(LONG o, LONG a, LONG b, LONG c, LONG d);
__asm(".text\n_call: link a5,#0\n movem.l d2-d4/a2/a6,-(sp)\n move.l _DOSBase,a6\n move.l a6,a0\n sub.l 8(a5),a0\n movem.l 12(a5),d1-d4\n move.l sp,a2\n sub.l _by,sp\n jsr (a0)\n move.l a2,sp\n movem.l (sp)+,d2-d4/a2/a6\n unlk a5\n rts\n");
static char *in(char *b, char *dir, char *n) { strcpy(b, dir); AddPart(b, n, 200); return b; }
int main(int c, char **v)
{
    static char a[200], b[200]; struct FileInfoBlock *f = AllocDosObject(DOS_FIB, NULL); struct InfoData *i = AllocVec(sizeof(*i), 0); LONG h, l; if (c < 2) return 20;
    for (by = 0; by < 4; by += 2) {
        in(a, v[1], "odd1"); in(b, v[1], "odd2"); printf("stack + %ld\n", by);
        h = call(30, (LONG)a, MODE_NEWFILE, 0, 0); printf("Open new %d %ld\n", h != 0, IoErr()); if (h) { printf("Write %ld\n", call(48, h, (LONG)"hello", 5, 0)); printf("Close %ld\n", call(36, h, 0, 0, 0)); }
        h = call(30, (LONG)a, MODE_OLDFILE, 0, 0); printf("Open old %d %ld\n", h != 0, IoErr()); if (h) { printf("Seek %ld\n", call(66, h, 0, 1, 0)); printf("Write %ld\n", call(48, h, (LONG)"END", 3, 0)); call(36, h, 0, 0, 0); }
        h = call(30, (LONG)a, MODE_READWRITE, 0, 0); printf("Open rw %d %ld\n", h != 0, IoErr()); if (h) call(36, h, 0, 0, 0);
        printf("SetComment %ld\n", call(180, (LONG)a, (LONG)"a note", 0, 0)); printf("SetProtection %ld\n", call(186, (LONG)a, 2, 0, 0)); printf("Rename %ld\n", call(78, (LONG)a, (LONG)b, 0, 0));
        l = call(84, (LONG)b, SHARED_LOCK, 0, 0); printf("Lock %d\n", l != 0); if (l) { printf("Examine %ld", call(102, l, (LONG)f, 0, 0)); printf(" %s %ld %lx %s\n", f->fib_FileName, f->fib_Size, f->fib_Protection, f->fib_Comment); printf("Info %ld\n", call(114, l, (LONG)i, 0, 0)); call(90, l, 0, 0, 0); }
        printf("DeleteFile %ld %ld\n", call(72, (LONG)b, 0, 0, 0), 0L); l = call(120, (LONG)a, 0, 0, 0); printf("CreateDir %d\n", l != 0); if (l) call(90, l, 0, 0, 0); printf("DeleteFile %ld\n", call(72, (LONG)a, 0, 0, 0));
        printf("Execute %ld\n", call(222, (LONG)"Echo from Execute", 0, Output(), 0));
        h = call(30, (LONG)"*", MODE_OLDFILE, 0, 0); printf("Open * %d\n", h != 0); if (h) call(36, h, 0, 0, 0);
    }
    printf("end\n"); FreeVec(i); FreeDosObject(DOS_FIB, f); return 0;
}
