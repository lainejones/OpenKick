/* SPDX-License-Identifier: MPL-2.0 */
/* errform: the requester that ErrorReport() asks intuition for, for all errors and kinds: title, text, gadgets, and each argument by itself (AssignWedge and others read them) */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <dos/dosextens.h>
#include <stdio.h>
#include <string.h>
struct IntuitionBase *IntuitionBase; static char out[900]; APTR old;
static void add(const char *s) { strncat(out, s, sizeof(out) - strlen(out) - 1); }
static void show(const char *s) { char b[8]; if (!s) { add("(null)"); return; } add("\""); for (; *s; s++) { b[0] = *s; b[1] = 0; if (*s == '\n') strcpy(b, "\\n"); add(b); } add("\""); }
LONG look(struct Window *w, struct EasyStruct *e, ULONG *id, ULONG *a)
{
    const char *s; char b[60]; sprintf(b, "   size %ld flags %lx idcmp %lx title ", e->es_StructSize, e->es_Flags, id ? *id : 0xffffffff); add(b); show(e->es_Title); add(" text "); show(e->es_TextFormat); add(" gadgets "); show(e->es_GadgetFormat);
    for (s = e->es_TextFormat; *s; s++) if (*s == '%') { s++; while (*s >= '0' && *s <= '9' || *s == 'l' || *s == '-') s++; add(" | "); if (*s == 's') show((char *)*a++); else if (*s != '%') { sprintf(b, "%ld", *a++); add(b); } }
    for (s = e->es_GadgetFormat; *s; s++) if (*s == '%' && s[1] == 's') { add(" | gadget "); show((char *)*a++); }
    return 0;
}
extern void hook(void);
__asm(".text\n .even\n_hook: movem.l d1-d7/a0-a6,-(sp)\n move.l a3,-(sp)\n move.l a2,-(sp)\n move.l a1,-(sp)\n move.l a0,-(sp)\n jsr _look\n lea 16(sp),sp\n movem.l (sp)+,d1-d7/a0-a6\n rts\n");
int main(void)
{
    static const LONG codes[] = { ERROR_DISK_NOT_VALIDATED, ERROR_DISK_WRITE_PROTECTED, ERROR_DEVICE_NOT_MOUNTED, ERROR_DISK_FULL, ERROR_NOT_A_DOS_DISK, ERROR_NO_DISK, ABORT_BUSY, ABORT_DISK_ERROR, ERROR_DELETE_PROTECTED, ERROR_WRITE_PROTECTED, ERROR_READ_PROTECTED, 205 };
    static const char *n[] = { "stream", "task", "lock", "volume", "insert" }; int c, t; BPTR l, f; struct FileLock *fl; ULONG arg[5]; struct MsgPort *port;
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 37);
    l = Lock("SYS:", SHARED_LOCK); fl = BADDR(l); f = Open("SYS:C/Dir", MODE_OLDFILE); port = fl->fl_Task;
    ((struct Process *)FindTask(0))->pr_WindowPtr = 0; arg[0] = f; arg[1] = 0; arg[2] = l; arg[3] = fl->fl_Volume; arg[4] = (ULONG)"nowhere:x/y";
    for (c = 0; c < sizeof(codes) / 4; c++) for (t = 0; t < 5; t++) {
        LONG r; out[0] = 0; Forbid(); old = SetFunction((struct Library *)IntuitionBase, -588, (APTR)hook); Permit(); CacheClearU();
        r = ErrorReport(codes[c], t, arg[t], t == 1 ? port : 0);
        Forbid(); SetFunction((struct Library *)IntuitionBase, -588, old); Permit(); CacheClearU();
        printf("%ld %s -> %ld err %ld\n%s\n", codes[c], n[t], r, IoErr(), out);
    }
    Close(f); UnLock(l); return 0;
}
